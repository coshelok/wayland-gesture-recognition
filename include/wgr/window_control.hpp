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
    // Capture only a focused floating window with the pointer inside it.
    virtual std::optional<WindowTarget> focused_floating() = 0;
    virtual bool move(const WindowTarget&,int dx,int dy) = 0;
    virtual bool pointer(int dx,int dy) = 0;
};
std::unique_ptr<WindowBackend> make_hyprland_backend();

class WindowControl {
public:
    explicit WindowControl(WindowBackend& backend,float gain=1600,bool mirror=true)
        : backend_(backend),gain_(gain),mirror_(mirror) {}
    void on_event(const GestureEvent& e) {
        if (e.gesture==Gesture::arm && e.phase==Phase::end) {
            armed_=true; reset_pointer(); return;
        }
        if (e.gesture==Gesture::disarm) {
            armed_=false; target_.reset(); grabbing_=false; reset_pointer(); return;
        }
        if (!armed_) return;
        if (e.gesture==Gesture::pointer && !grabbing_) {
            if (!std::isfinite(e.x)||!std::isfinite(e.y)) {reset_pointer();return;}
            if (!baseline_ || e.timestamp_ms-last_move_>200) {
                px_=e.x; py_=e.y; baseline_=true; last_move_=e.timestamp_ms; return;
            }
            if (e.timestamp_ms-last_move_<30) return;
            const int dx=delta((e.x-px_)*horizontal_gain());
            const int dy=delta((e.y-py_)*gain_);
            if (std::abs(dx)<2 && std::abs(dy)<2) return;
            last_move_=e.timestamp_ms;
            if (!backend_.pointer(dx,dy)) {reset_pointer();return;}
            px_+=dx/horizontal_gain(); py_+=dy/gain_;
            return;
        }
        if(e.gesture!=Gesture::grab) return;
        if(e.phase==Phase::end || e.phase==Phase::cancel) {
            target_.reset(); grabbing_=false; reset_pointer(); return;
        }
        if(e.phase==Phase::begin) {
            grabbing_=true; target_=backend_.focused_floating();
            applied_x_=applied_y_=0; last_move_=e.timestamp_ms;
            reset_pointer(); return;
        }
        if(!grabbing_ || !target_ || !std::isfinite(e.dx)||!std::isfinite(e.dy)) return;
        if(e.timestamp_ms-last_move_<30) return;
        const int x=static_cast<int>(std::lround(std::clamp(e.dx*horizontal_gain(),-2500.0f,2500.0f)));
        const int y=static_cast<int>(std::lround(std::clamp(e.dy*gain_,-2500.0f,2500.0f)));
        const int dx=std::clamp(x-applied_x_,-80,80),dy=std::clamp(y-applied_y_,-80,80);
        if(std::abs(dx)<3 && std::abs(dy)<3) return;
        last_move_=e.timestamp_ms;
        if(!backend_.move(*target_,dx,dy)) {target_.reset();return;}
        applied_x_+=dx;applied_y_+=dy;
    }
private:
    static int delta(float v) {return static_cast<int>(std::lround(std::clamp(v,-80.0f,80.0f)));}
    float horizontal_gain() const {return mirror_?-gain_:gain_;}
    void reset_pointer() {baseline_=false;}
    WindowBackend& backend_;
    float gain_;
    bool mirror_,armed_=false,grabbing_=false,baseline_=false;
    std::optional<WindowTarget> target_;
    float px_=0,py_=0;
    int applied_x_=0,applied_y_=0;
    std::int64_t last_move_=0;
};
}
