#include <wgr/hyprland_reply.hpp>
#include <unistd.h>
#include <charconv>
#include <sstream>

namespace wgr::hyprland_reply {
std::string_view trim(std::string_view s) {
    auto start = s.find_first_not_of(" \t\r\n");
    if (start == s.npos) {
        return {};
    }
    return s.substr(start, s.find_last_not_of(" \t\r\n") - start + 1);
}

DispatchReply parse_dispatch_reply(std::string_view reply) {
    if (reply.contains("Permission denied") || reply.contains("permission denied")) {
        return DispatchReply::permission_denied;
    }
    if (trim(reply) == "ok") {
        return DispatchReply::success;
    }
    // "Invalid dispatch" also matches "Invalid dispatcher".
    if (reply.contains("Invalid dispatch") || reply.contains("invalid dispatcher") ||
        reply.contains("Unknown dispatcher") || reply.contains("unknown dispatcher")) {
        return DispatchReply::unknown_dispatcher;
    }
    return DispatchReply::rejected;
}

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

namespace {
// Only accept nonzero hexadecimal window addresses before using them in commands.
std::optional<std::string_view> parse_address(std::string_view first) {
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
    return address;
}
} // namespace

std::optional<WindowInfo> parse_window(std::string_view text) {
    const auto address = parse_address(trim(text.substr(0, text.find('\n'))));
    if (!address) {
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
    // Never select WGR itself, fullscreen windows or incomplete window records.
    if (!floating.has_value() || !not_fullscreen || pid <= 0 || pid == getpid()) {
        return {};
    }
    if (!at || !size || size->x <= 0 || size->y <= 0) {
        return {};
    }
    return WindowInfo{WindowTarget{"0x" + std::string(*address), pid}, *at, *size, *floating};
}

std::optional<WindowInfo> parse_cursor_and_window(std::string_view reply, XY& cursor) {
    constexpr std::string_view separator = "\n\n\n";
    const auto split = reply.find(separator);
    if (split == reply.npos) {
        return {};
    }
    const auto position = parse_xy(trim(reply.substr(0, split)));
    if (!position) {
        return {};
    }
    cursor = *position;
    return parse_window(reply.substr(split + separator.size()));
}
} // namespace wgr::hyprland_reply
