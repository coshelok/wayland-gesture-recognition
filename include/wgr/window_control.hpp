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

class WindowControl {
public:
    explicit WindowControl(WindowBackend& backend, float gain = 1600, bool mirror = true,
                           bool smooth = true, float frame_aspect = 1.0f)
        : backend_(backend), gain_(gain), mirror_(mirror), smooth_(smooth),
          frame_aspect_(frame_aspect) {}

    void on_event(const GestureEvent& event) {
        if (event.gesture == Gesture::arm && event.phase == Phase::end) {
            armed_ = true;
            reset_pointer();
            return;
        }
        if (event.gesture == Gesture::disarm) {
            armed_ = false;
            finish_grab();
            return;
        }
        if (!armed_) {
            return;
        }
        if (event.gesture == Gesture::pointer && !grabbing_) {
            if (!std::isfinite(event.x) || !std::isfinite(event.y)) {
                reset_pointer();
                return;
            }
            if (!has_pointer_reference_ || event.timestamp_ms - last_sample_ms_ > 200) {
                filtered_x_ = event.x;
                pointer_reference_x_ = filtered_x_;
                filtered_y_ = event.y / frame_aspect_;
                pointer_reference_y_ = filtered_y_;
                has_pointer_reference_ = true;
                last_sample_ms_ = event.timestamp_ms;
                last_move_ms_ = last_sample_ms_;
                return;
            }
            filter_motion(event.x, event.y / frame_aspect_, event.timestamp_ms);
            if (event.timestamp_ms - last_move_ms_ < 30) {
                return;
            }
            const int dx = clamp_step((filtered_x_ - pointer_reference_x_) * horizontal_gain());
            const int dy = clamp_step((filtered_y_ - pointer_reference_y_) * gain_);
            if (std::abs(dx) < 2 && std::abs(dy) < 2) {
                return;
            }
            last_move_ms_ = event.timestamp_ms;
            if (!backend_.pointer(dx, dy)) {
                reset_pointer();
                return;
            }
            pointer_reference_x_ += dx / horizontal_gain();
            pointer_reference_y_ += dy / gain_;
            return;
        }
        if (event.gesture != Gesture::grab) {
            return;
        }
        if (event.phase == Phase::end || event.phase == Phase::cancel) {
            finish_grab();
            return;
        }
        if (event.phase == Phase::begin) {
            if (grabbing_) {
                finish_grab();
            }
            grabbing_ = true;
            target_ = backend_.focused_floating();
            applied_drag_y_ = 0;
            applied_drag_x_ = 0;
            filtered_y_ = 0;
            filtered_x_ = 0;
            last_sample_ms_ = event.timestamp_ms;
            last_move_ms_ = last_sample_ms_;
            reset_pointer();
            return;
        }
        if (!grabbing_ || !target_ || !std::isfinite(event.dx) || !std::isfinite(event.dy)) {
            return;
        }
        // Grab offsets are measured from the start. Only send the part still to move.
        filter_motion(event.dx, event.dy / frame_aspect_, event.timestamp_ms);
        if (event.timestamp_ms - last_move_ms_ < 30) {
            return;
        }
        const int desired_drag_x = static_cast<int>(
            std::lround(std::clamp(filtered_x_ * horizontal_gain(), -2500.0f, 2500.0f)));
        const int desired_drag_y =
            static_cast<int>(std::lround(std::clamp(filtered_y_ * gain_, -2500.0f, 2500.0f)));
        const int dx = std::clamp(desired_drag_x - applied_drag_x_, -80, 80);
        const int dy = std::clamp(desired_drag_y - applied_drag_y_, -80, 80);
        if (std::abs(dx) < 3 && std::abs(dy) < 3) {
            return;
        }
        last_move_ms_ = event.timestamp_ms;
        if (!backend_.move(*target_, dx, dy)) {
            finish_grab();
            return;
        }
        applied_drag_x_ += dx;
        applied_drag_y_ += dy;
    }

private:
    void finish_grab() noexcept {
        if (target_) {
            backend_.finish_grab();
        }
        target_.reset();
        grabbing_ = false;
        reset_pointer();
    }

    void filter_motion(float x, float y, std::int64_t timestamp_ms) {
        const auto elapsed_ms = timestamp_ms - last_sample_ms_;
        if (elapsed_ms <= 0) {
            return;
        }
        last_sample_ms_ = timestamp_ms;
        const float distance = std::hypot(x - filtered_x_, y - filtered_y_);
        const float smoothing_factor = smooth_ ? motion_alpha(distance, elapsed_ms / 1000.0f) : 1.0f;
        filtered_x_ += smoothing_factor * (x - filtered_x_);
        filtered_y_ += smoothing_factor * (y - filtered_y_);
    }

    static int clamp_step(float pixels) {
        return static_cast<int>(std::lround(std::clamp(pixels, -80.0f, 80.0f)));
    }

    float horizontal_gain() const { return mirror_ ? -gain_ : gain_; }

    void reset_pointer() { has_pointer_reference_ = false; }

    WindowBackend& backend_;
    float gain_;
    float filtered_x_ = 0;
    float filtered_y_ = 0;
    std::int64_t last_sample_ms_ = 0;
    bool mirror_;
    bool smooth_;
    bool armed_ = false;
    bool grabbing_ = false;
    bool has_pointer_reference_ = false;
    // Use frame widths for both axes, including the filter speed estimate.
    float frame_aspect_;
    std::optional<WindowTarget> target_;
    float pointer_reference_x_ = 0;
    float pointer_reference_y_ = 0;
    int applied_drag_x_ = 0;
    int applied_drag_y_ = 0;
    std::int64_t last_move_ms_ = 0;
};
} // namespace wgr
