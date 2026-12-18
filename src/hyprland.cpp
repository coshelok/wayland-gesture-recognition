#include <wgr/window_control.hpp>
#include <wgr/hyprland_ipc.hpp>
#include <wgr/hyprland_reply.hpp>
#include <wgr/virtual_pointer.hpp>
#include <cstdlib>
#include <iostream>
#include <stdexcept>
#include <string_view>
#include <utility>

namespace wgr {

namespace {
using hyprland_reply::XY;
using hyprland_reply::WindowInfo;
using hyprland_reply::parse_xy;
using hyprland_reply::parse_window;
using hyprland_reply::trim;

class Hyprland final : public WindowBackend {
public:
    explicit Hyprland(std::string path) : path_(std::move(path)) {}

    ~Hyprland() override { finish_grab(); }

    std::optional<WindowTarget> focused_floating() override {
        if (!pointer_.sync()) {
            std::cerr << "WGR: virtual pointer sync failed\n";
            return {};
        }
        XY cursor;
        const auto info = active_with_cursor(cursor);
        if (!info) {
            std::cerr << "WGR: need a focused, non-fullscreen window and a valid cursor position.\n";
            return {};
        }
        if (cursor.x < info->at.x || cursor.y < info->at.y ||
            static_cast<long long>(cursor.x) >= static_cast<long long>(info->at.x) + info->size.x ||
            static_cast<long long>(cursor.y) >= static_cast<long long>(info->at.y) + info->size.y) {
            std::cerr << "WGR: place the cursor inside the focused window before grabbing.\n";
            return {};
        }
        if (!info->floating) {
            // The compositor may apply the request even if its reply times out.
            temporary_float_ = info->target;
            if (!set_floating(info->target, true)) {
                finish_grab();
                return {};
            }

            // Floating can change the layout and transfer focus to a different window.
            const auto updated = active();
            if (!updated || updated->target != info->target || !updated->floating) {
                finish_grab();
                std::cerr << "WGR: could not confirm the same focused window in floating mode.\n";
                return {};
            }
        }
        return info->target;
    }

    void finish_grab() noexcept override {
        auto target = std::exchange(temporary_float_, std::nullopt);
        if (!target) {
            return;
        }
        try {
            if (still_floating(*target) && !set_floating(*target, false)) {
                std::cerr << "WGR: could not restore tiling for " << target->address << '\n';
            }
        } catch (const std::exception& error) {
            std::cerr << "WGR: restoring tiling failed: " << error.what() << '\n';
        }
    }

    bool pointer(int dx, int dy) override { return pointer_.move(dx, dy); }

    bool move(const WindowTarget& target, int dx, int dy) override {
        XY cursor;
        const auto info = active_with_cursor(cursor);
        if (!info || !info->floating || info->target != target) {
            return false;
        }
        const auto legacy = "/dispatch movewindowpixel " + std::to_string(dx) + " " +
                            std::to_string(dy) + ",address:" + target.address;
        const auto lua = "/dispatch hl.dsp.window.move({window=\"address:" + target.address +
                         "\",x=" + std::to_string(dx) + ",y=" + std::to_string(dy) + ",relative=true})";
        if (!dispatch(legacy, lua)) {
            return false;
        }
        // Move the real pointer by the same displacement as the window.
        return warp(cursor, dx, dy);
    }

private:
    enum class Mode { unknown, lua, legacy };
    Mode mode_ = Mode::unknown;
    bool batch_queries_ = true;
    std::string path_;
    VirtualPointer pointer_;
    std::optional<WindowTarget> temporary_float_;

    bool set_floating(const WindowTarget& target, bool enable) {
        const auto selector = "address:" + target.address;
        const auto legacy = (enable ? "/dispatch setfloating " : "/dispatch settiled ") + selector;
        const auto lua = "/dispatch hl.dsp.window.float({window=\"" + selector + "\",action=\"" +
                         (enable ? "enable" : "disable") + "\"})";
        return dispatch(legacy, lua);
    }

    bool still_floating(const WindowTarget& target) {
        const auto focused = active();
        if (focused && focused->target == target) {
            return focused->floating;
        }

        // Focus may have moved. Only restore the original address and PID.
        const auto reply = hyprland_request(path_, "/clients");
        if (!reply) {
            std::cerr << "WGR: could not verify the grabbed window before restoring tiling.\n";
            return false;
        }
        std::string_view windows = *reply;
        while (!windows.empty()) {
            const auto next = windows.find("\nWindow ");
            const auto info = parse_window(windows.substr(0, next));
            if (info && info->target == target) {
                return info->floating;
            }
            if (next == windows.npos) {
                break;
            }
            windows.remove_prefix(next + 1);
        }
        return false;
    }

    std::optional<WindowInfo> active() {
        const auto reply = hyprland_request(path_, "/activewindow");
        return reply ? parse_window(*reply) : std::nullopt;
    }

    std::optional<WindowInfo> active_with_cursor(XY& cursor) {
        // Read both values in one round trip. Put the fixed-format coordinates
        // first so text in a window title cannot be mistaken for the cursor.
        if (batch_queries_) {
            const auto reply = hyprland_request(path_, "[[BATCH]]/cursorpos;/activewindow");
            if (!reply) {
                return {};
            }
            if (trim(*reply) != "unknown request") {
                return hyprland_reply::parse_cursor_and_window(*reply, cursor);
            }
            batch_queries_ = false;
        }

        const auto info = active();
        const auto reply = hyprland_request(path_, "/cursorpos");
        const auto position = reply ? parse_xy(trim(*reply)) : std::nullopt;
        if (!position) {
            return {};
        }
        cursor = *position;
        return info;
    }

    bool warp(XY cursor, int dx, int dy) {
        const auto x = std::to_string(static_cast<long long>(cursor.x) + dx);
        const auto y = std::to_string(static_cast<long long>(cursor.y) + dy);
        return dispatch("/dispatch movecursor " + x + " " + y,
                        "/dispatch hl.dsp.cursor.move({x=" + x + ",y=" + y + "})");
    }

    bool dispatch(const std::string& legacy, const std::string& lua) {
        const auto reply = hyprland_request(path_, mode_ == Mode::legacy ? legacy : lua);
        if (!reply) {
            std::cerr << "WGR: IPC timed out or disconnected\n";
            return false;
        }
        if (reply->find("Permission denied") != std::string::npos ||
            reply->find("permission denied") != std::string::npos) {
            throw std::runtime_error("Hyprland refused IPC dispatch: " + *reply);
        }
        if (trim(*reply) == "ok") {
            if (mode_ == Mode::unknown) {
                mode_ = Mode::lua;
            }
            return true;
        }
        if (mode_ == Mode::unknown && (reply->find("Invalid dispatcher") != std::string::npos ||
                                       reply->find("invalid dispatcher") != std::string::npos ||
                                       reply->find("Unknown dispatcher") != std::string::npos ||
                                       reply->find("unknown dispatcher") != std::string::npos ||
                                       reply->find("Invalid dispatch") != std::string::npos)) {
            const auto legacy_reply = hyprland_request(path_, legacy);
            if (legacy_reply && trim(*legacy_reply) == "ok") {
                mode_ = Mode::legacy;
                return true;
            }
            if (legacy_reply) {
                std::cerr << "WGR: Hyprland rejected legacy dispatch: " << *legacy_reply << '\n';
            }
            return false;
        }
        std::cerr << "WGR: Hyprland rejected dispatch: " << *reply << '\n';
        return false;
    }
};
} // namespace

std::unique_ptr<WindowBackend> make_hyprland_backend() {
    const char* runtime = std::getenv("XDG_RUNTIME_DIR");
    const char* instance = std::getenv("HYPRLAND_INSTANCE_SIGNATURE");
    if (!runtime || !*runtime || !instance || !*instance) {
        throw std::runtime_error("Window control currently requires a Hyprland session");
    }
    std::string path = std::string(runtime) + "/hypr/" + instance + "/.socket.sock";
    const auto version = hyprland_request(path, "/version");
    if (!version || version->empty()) {
        throw std::runtime_error("Cannot contact Hyprland IPC: " + path);
    }
    const auto cursor = hyprland_request(path, "/cursorpos");
    if (!cursor || !parse_xy(trim(*cursor))) {
        throw std::runtime_error(
            "Hyprland cursorpos unavailable: " + (cursor ? *cursor : std::string("IPC timeout")) +
            ". Check hyprctl cursorpos as the logged-in user.");
    }
    return std::make_unique<Hyprland>(std::move(path));
}
} // namespace wgr
