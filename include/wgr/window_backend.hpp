#pragma once

#include <memory>
#include <optional>
#include <string>

namespace wgr {

struct WindowTarget {
    std::string address;
    int pid = 0;
    bool operator==(const WindowTarget&) const = default;
};

class WindowBackend {
public:
    virtual ~WindowBackend() = default;
    // Prepare the focused window under the pointer for dragging, floating it if needed.
    virtual std::optional<WindowTarget> focused_floating() = 0;
    // Undo any temporary change made while preparing the grab.
    virtual void finish_grab() noexcept = 0;
    virtual bool move(const WindowTarget&, int dx, int dy) = 0;
    virtual bool pointer(int dx, int dy) = 0;
};

std::unique_ptr<WindowBackend> make_hyprland_backend();

// The Hyprland backend uses Wayland for relative cursor motion without button presses.
class VirtualPointer {
public:
    VirtualPointer();
    ~VirtualPointer();
    VirtualPointer(const VirtualPointer&) = delete;
    VirtualPointer& operator=(const VirtualPointer&) = delete;
    bool move(int dx, int dy);
    // Ensure earlier motion was processed before querying the active window.
    bool sync();

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
} // namespace wgr
