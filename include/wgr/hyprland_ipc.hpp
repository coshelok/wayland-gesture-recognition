#pragma once

#include <wgr/window_backend.hpp>
#include <optional>
#include <string>
#include <string_view>

namespace wgr {

// Send one command and read its reply until the compositor closes the socket.
// Return no reply on timeout or connection failure; permission errors may throw.
std::optional<std::string> hyprland_request(const std::string& path, const std::string& command);

} // namespace wgr

namespace wgr::hyprland_reply {

struct XY {
    int x = 0, y = 0;
};

struct WindowInfo {
    WindowTarget target;
    XY at, size;
    bool floating;
};

enum class DispatchReply { success, permission_denied, unknown_dispatcher, rejected };

std::string_view trim(std::string_view text);
DispatchReply parse_dispatch_reply(std::string_view reply);
std::optional<XY> parse_xy(std::string_view text);
std::optional<WindowInfo> parse_window(std::string_view text);
std::optional<WindowInfo> parse_cursor_and_window(std::string_view reply, XY& cursor);

} // namespace wgr::hyprland_reply
