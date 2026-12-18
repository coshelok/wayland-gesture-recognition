#pragma once

#include <optional>
#include <string>

namespace wgr {

// Send one command and read its reply until the compositor closes the socket.
// Return no reply on timeout or connection failure; permission errors may throw.
std::optional<std::string> hyprland_request(const std::string& path, const std::string& command);

} // namespace wgr
