#pragma once
#include <wgr/gestures.hpp>
#include <wgr/tracking.hpp>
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
    // Prepare the focused window under the pointer for dragging, floating it if needed.
    virtual std::optional<WindowTarget> focused_floating() = 0;
    // Undo any temporary change made while preparing the grab.
    virtual void finish_grab() noexcept = 0;
    virtual bool move(const WindowTarget&,int dx,int dy) = 0;
    virtual bool pointer(int dx,int dy) = 0;
};
std::unique_ptr<WindowBackend> make_hyprland_backend();

class WindowControl {
public:
    explicit WindowControl(WindowBackend& backend,float gain=1600,bool mirror=true, bool smooth=true,
                           float aspect=1.0f)
        : backend_(backend),gain_(gain),mirror_(mirror),smooth_(smooth), aspect_(aspect) {}
    void on_event(const GestureEvent& e) {
        if (e.gesture==Gesture::arm && e.phase==Phase::end) {
            armed_=true; reset_pointer(); return;
        }
        if (e.gesture==Gesture::disarm) {
            armed_=false; finish_grab(); return;
        }
        if (!armed_) return;
        if (e.gesture==Gesture::pointer && !grabbing_) {
            if (!std::isfinite(e.x)||!std::isfinite(e.y)) {reset_pointer();return;}
            if (!baseline_ || e.timestamp_ms-sample_ms_>200) {
                px_ = filtered_x_ = e.x;
                py_ = filtered_y_ = e.y / aspect_;
                baseline_ = true;
                last_move_ = sample_ms_ = e.timestamp_ms;
                return;
            }
            filter_motion(e.x, e.y / aspect_, e.timestamp_ms);
            if (e.timestamp_ms-last_move_<30) return;
            const int dx=delta((filtered_x_-px_)*horizontal_gain());
            const int dy=delta((filtered_y_-py_)*gain_);
            if (std::abs(dx)<2 && std::abs(dy)<2) return;
            last_move_=e.timestamp_ms;
            if (!backend_.pointer(dx,dy)) {reset_pointer();return;}
            px_+=dx/horizontal_gain(); py_+=dy/gain_;
            return;
        }
        if(e.gesture!=Gesture::grab) return;
        if(e.phase==Phase::end || e.phase==Phase::cancel) {
            finish_grab(); return;
        }
        if(e.phase==Phase::begin) {
            if (grabbing_) finish_grab();
            grabbing_=true; target_=backend_.focused_floating();
            applied_x_ = applied_y_ = 0;
            filtered_x_ = filtered_y_ = 0;
            last_move_ = sample_ms_ = e.timestamp_ms;
            reset_pointer(); return;
        }
        if(!grabbing_ || !target_ || !std::isfinite(e.dx)||!std::isfinite(e.dy)) return;
        filter_motion(e.dx, e.dy / aspect_, e.timestamp_ms);
        if(e.timestamp_ms-last_move_<30) return;
        const int x=static_cast<int>(std::lround(std::clamp(filtered_x_*horizontal_gain(),-2500.0f,2500.0f)));
        const int y=static_cast<int>(std::lround(std::clamp(filtered_y_*gain_,-2500.0f,2500.0f)));
        const int dx=std::clamp(x-applied_x_,-80,80),dy=std::clamp(y-applied_y_,-80,80);
        if(std::abs(dx)<3 && std::abs(dy)<3) return;
        last_move_=e.timestamp_ms;
        if (!backend_.move(*target_,dx,dy)) {
            finish_grab();
            return;
        }
        applied_x_+=dx;applied_y_+=dy;
    }
private:
    void finish_grab() noexcept {
        if (target_) backend_.finish_grab();
        target_.reset();
        grabbing_ = false;
        reset_pointer();
    }
    void filter_motion(float x, float y, std::int64_t ms) {
        const auto elapsed = ms - sample_ms_;
        if (elapsed <= 0) return;
        sample_ms_ = ms;
        const float distance = std::hypot(x - filtered_x_, y - filtered_y_);
        const float alpha = smooth_ ? motion_alpha(distance, elapsed / 1000.0f) : 1.0f;
        filtered_x_ += alpha * (x - filtered_x_);
        filtered_y_ += alpha * (y - filtered_y_);
    }
    static int delta(float v) {return static_cast<int>(std::lround(std::clamp(v,-80.0f,80.0f)));}
    float horizontal_gain() const {return mirror_?-gain_:gain_;}
    void reset_pointer() {baseline_=false;}
    WindowBackend& backend_;
    float gain_;
    float filtered_x_ = 0, filtered_y_ = 0;
    std::int64_t sample_ms_ = 0;
    bool mirror_,smooth_,armed_=false,grabbing_=false,baseline_=false;
    // Use frame widths for both axes, including the filter speed estimate.
    float aspect_;
    std::optional<WindowTarget> target_;
    float px_=0,py_=0;
    int applied_x_=0,applied_y_=0;
    std::int64_t last_move_=0;
};
}
