#pragma once

#include <memory>

namespace wgr {

// Real Wayland relative motion, not a cursor warp. No buttons are injected.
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
