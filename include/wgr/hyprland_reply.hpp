#pragma once

#include <wgr/window_control.hpp>
#include <optional>
#include <string_view>

namespace wgr::hyprland_reply {

struct XY {
    int x = 0, y = 0;
};

struct WindowInfo {
    WindowTarget target;
    XY at, size;
    bool floating;
};

std::string_view trim(std::string_view text);
std::optional<XY> parse_xy(std::string_view text);
std::optional<WindowInfo> parse_window(std::string_view text);
std::optional<WindowInfo> parse_cursor_and_window(std::string_view reply, XY& cursor);

} // namespace wgr::hyprland_reply
