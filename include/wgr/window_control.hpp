#pragma once
#include <wgr/gestures.hpp>
#include <algorithm>
#include <cmath>
#include <optional>
#include <string>
#include <memory>

namespace wgr {
struct WindowTarget {
    std::string address;
    int pid=0;
    bool operator==(const WindowTarget&) const = default;
};
class WindowBackend {
public:
    virtual ~WindowBackend() = default;
    virtual std::optional<WindowTarget> focused_floating() = 0;
    virtual bool move(const WindowTarget&,int dx,int dy) = 0;
};
std::unique_ptr<WindowBackend> make_hyprland_backend();

// No buttons are held by this backend. Cancellation stops further movement;
// it never rewinds the already completed movement.
class WindowControl {
public:
    explicit WindowControl(WindowBackend& backend,float gain=1200,bool mirror=true)
        : backend_(backend),gain_(gain),mirror_(mirror) {}
    void on_event(const GestureEvent& e) {
        if (e.gesture==Gesture::arm && e.phase==Phase::end) { armed_=true; return; }
        if (e.gesture==Gesture::disarm) { armed_=false; target_.reset(); return; }
        if (e.gesture!=Gesture::pinch) return;
        if (e.phase==Phase::end || e.phase==Phase::cancel) { target_.reset(); return; }
        if (!armed_) return;
        if (e.phase==Phase::begin) {
            target_=backend_.focused_floating();
            applied_x_=applied_y_=0;
            last_move_=e.timestamp_ms;
            return;
        }
        if (!target_ || !std::isfinite(e.dx) || !std::isfinite(e.dy)) return;
        if (e.timestamp_ms-last_move_<30) return;
        // Bound each update and total travel; preserve subpixel residuals.
        const int x=static_cast<int>(std::lround(std::clamp(e.dx*(mirror_?-gain_:gain_),-2500.0f,2500.0f)));
        const int y=static_cast<int>(std::lround(std::clamp(e.dy*gain_,-2500.0f,2500.0f)));
        const int dx=std::clamp(x-applied_x_,-80,80);
        const int dy=std::clamp(y-applied_y_,-80,80);
        if (std::abs(dx)<3 && std::abs(dy)<3) return;
        last_move_=e.timestamp_ms;
        if (!backend_.move(*target_,dx,dy)) { target_.reset(); return; }
        applied_x_+=dx; applied_y_+=dy;
    }
private:
    WindowBackend& backend_;
    float gain_;
    bool mirror_,armed_=false;
    std::optional<WindowTarget> target_;
    int applied_x_=0,applied_y_=0;
    std::int64_t last_move_=0;
};
}
