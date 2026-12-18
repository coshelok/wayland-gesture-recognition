#include <wgr/window_control.hpp>
#include <wgr/hyprland_ipc.hpp>
#include <wgr/virtual_pointer.hpp>
#include <unistd.h>
#include <charconv>
#include <cstdlib>
#include <iostream>
#include <stdexcept>
#include <string_view>
#include <sstream>
#include <utility>

namespace wgr {

namespace {
std::string_view trim(std::string_view s) {
    auto start = s.find_first_not_of(" \t\r\n");
    if (start == s.npos) {
        return {};
    }
    return s.substr(start, s.find_last_not_of(" \t\r\n") - start + 1);
}

struct XY {
    int x = 0, y = 0;
};

std::optional<XY> parse_xy(std::string_view text) {
    std::istringstream input{std::string(text)};
    XY coordinates;
    char comma = 0;
    if (!(input >> coordinates.x >> comma >> coordinates.y) || comma != ',') {
        return {};
    }
    input >> std::ws;
    if (!input.eof()) {
        return {};
    }
    return coordinates;
}

struct WindowInfo {
    WindowTarget target;
    XY at, size;
    bool floating;
};

std::optional<WindowInfo> parse_window(std::string_view text) {
    const auto first = trim(text.substr(0, text.find('\n')));
    if (!first.starts_with("Window ")) {
        return {};
    }
    auto address = first.substr(7);
    address = address.substr(0, address.find_first_of(" \t"));
    if (address.starts_with("0x")) {
        address.remove_prefix(2);
    }
    if (address.empty() || address.size() > 16 ||
        address.find_first_not_of("0123456789abcdefABCDEF") != address.npos ||
        address.find_first_not_of('0') == address.npos) {
        return {};
    }
    std::optional<bool> floating;
    bool not_fullscreen = false;
    int pid = 0;
    std::optional<XY> at, size;
    while (!text.empty()) {
        const auto line_end = text.find('\n');
        const auto line = trim(text.substr(0, line_end));
        if (line.starts_with("floating:")) {
            const auto value = trim(line.substr(9));
            if (floating.has_value() || (value != "0" && value != "1")) {
                return {};
            }
            floating = value == "1";
        }
        if (line == "fullscreen: 0") {
            not_fullscreen = true;
        }
        if (line.starts_with("at:")) {
            at = parse_xy(trim(line.substr(3)));
        }
        if (line.starts_with("size:")) {
            size = parse_xy(trim(line.substr(5)));
        }
        if (line.starts_with("pid:")) {
            auto value = trim(line.substr(4));
            const auto [end, error] = std::from_chars(value.data(), value.data() + value.size(), pid);
            if (error != std::errc{} || end != value.data() + value.size()) {
                return {};
            }
        }
        if (line_end == text.npos) {
            break;
        }
        text.remove_prefix(line_end + 1);
    }
    if (!floating.has_value() || !not_fullscreen || pid <= 0 || pid == getpid()) {
        return {};
    }
    if (!at || !size || size->x <= 0 || size->y <= 0) {
        return {};
    }
    return WindowInfo{WindowTarget{"0x" + std::string(address), pid}, *at, *size, *floating};
}

class Hyprland final : public WindowBackend {
public:
    explicit Hyprland(std::string path) : path_(std::move(path)) {}

    ~Hyprland() override { finish_grab(); }

    std::optional<WindowTarget> focused_floating() override {
        if (!pointer_.sync()) {
            std::cerr << "WGR: virtual pointer sync failed\n";
            return {};
        }
        const auto info = active();
        const auto cursor = position();
        if (!info || !cursor) {
            std::cerr << "WGR: need a focused, non-fullscreen window and a valid cursor position.\n";
            return {};
        }
        if (cursor->x < info->at.x || cursor->y < info->at.y ||
            static_cast<long long>(cursor->x) >= static_cast<long long>(info->at.x) + info->size.x ||
            static_cast<long long>(cursor->y) >= static_cast<long long>(info->at.y) + info->size.y) {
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
        const auto info = active();
        const auto cursor = position();
        if (!info || !info->floating || info->target != target || !cursor) {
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
        return warp(*cursor, dx, dy);
    }

private:
    enum class Mode { unknown, lua, legacy };
    Mode mode_ = Mode::unknown;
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

    std::optional<XY> position() {
        const auto reply = hyprland_request(path_, "/cursorpos");
        return reply ? parse_xy(trim(*reply)) : std::nullopt;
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
