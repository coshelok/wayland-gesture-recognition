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
            move_pointer(event);
            return;
        }
        if (event.gesture != Gesture::grab) {
            return;
        }

        switch (event.phase) {
        case Phase::begin: begin_grab(event.timestamp_ms); break;
        case Phase::update: move_window(event); break;
        case Phase::end:
        case Phase::cancel: finish_grab(); break;
        }
    }

private:
    static constexpr int pointer_reset_ms = 200;
    static constexpr int move_interval_ms = 30;
    static constexpr int early_tolerance_ms = 5;
    static constexpr int pointer_dead_zone_px = 2;
    static constexpr int drag_dead_zone_px = 3;
    static constexpr int max_step_px = 80;
    static constexpr float max_drag_offset_px = 2500.0f;

    bool accept_move(std::int64_t timestamp_ms, int dx, int dy, int dead_zone_px) {
        if (std::abs(dx) < dead_zone_px && std::abs(dy) < dead_zone_px) {
            return false;
        }
        // A slightly early camera frame would otherwise wait a whole extra frame.
        if (timestamp_ms < next_move_ms_ - early_tolerance_ms) {
            return false;
        }
        // Early moves keep the original schedule. Late moves start a new interval.
        next_move_ms_ = std::max(timestamp_ms, next_move_ms_) + move_interval_ms;
        return true;
    }

    void move_pointer(const GestureEvent& event) {
        if (!std::isfinite(event.x) || !std::isfinite(event.y)) {
            reset_pointer();
            return;
        }
        // Express both axes in frame widths so the same gain works in both directions.
        const float y_in_frame_widths = event.y / frame_aspect_;
        // After a gap, use the first sample as a new origin to avoid a cursor jump.
        if (!has_pointer_reference_ || event.timestamp_ms - last_sample_ms_ > pointer_reset_ms) {
            filtered_x_ = event.x;
            pointer_reference_x_ = filtered_x_;
            filtered_y_ = y_in_frame_widths;
            pointer_reference_y_ = filtered_y_;
            has_pointer_reference_ = true;
            last_sample_ms_ = event.timestamp_ms;
            next_move_ms_ = event.timestamp_ms + move_interval_ms;
            return;
        }
        filter_motion(event.x, y_in_frame_widths, event.timestamp_ms);
        const float pixels_x = (filtered_x_ - pointer_reference_x_) * horizontal_gain();
        const float pixels_y = (filtered_y_ - pointer_reference_y_) * gain_;
        const int dx = pointer_step(pixels_x);
        const int dy = pointer_step(pixels_y);
        if (!accept_move(event.timestamp_ms, dx, dy, pointer_dead_zone_px)) {
            return;
        }
        if (!backend_.pointer(dx, dy)) {
            reset_pointer();
            return;
        }
        // Advance only by the step we sent. The next frame can cover the remaining distance.
        pointer_reference_x_ += dx / horizontal_gain();
        pointer_reference_y_ += dy / gain_;
    }

    void begin_grab(std::int64_t timestamp_ms) {
        if (grabbing_) {
            finish_grab();
        }
        // Ignore free pointer events until release, even if no window can be grabbed.
        grabbing_ = true;
        target_ = backend_.focused_floating();
        applied_drag_x_ = 0;
        applied_drag_y_ = 0;
        filtered_x_ = 0;
        filtered_y_ = 0;
        last_sample_ms_ = timestamp_ms;
        next_move_ms_ = timestamp_ms + move_interval_ms;
        reset_pointer();
    }

    void move_window(const GestureEvent& event) {
        if (!grabbing_ || !target_ || !std::isfinite(event.dx) || !std::isfinite(event.dy)) {
            return;
        }
        // Grab offsets are measured from the start. Only send the part still to move.
        filter_motion(event.dx, event.dy / frame_aspect_, event.timestamp_ms);
        const int dx = drag_step(filtered_x_ * horizontal_gain(), applied_drag_x_);
        const int dy = drag_step(filtered_y_ * gain_, applied_drag_y_);
        if (!accept_move(event.timestamp_ms, dx, dy, drag_dead_zone_px)) {
            return;
        }
        if (!backend_.move(*target_, dx, dy)) {
            finish_grab();
            return;
        }
        applied_drag_x_ += dx;
        applied_drag_y_ += dy;
    }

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
        float weight = 1.0f;
        if (smooth_) {
            const float distance = std::hypot(x - filtered_x_, y - filtered_y_);
            const float elapsed_seconds = elapsed_ms / 1000.0f;
            weight = motion_alpha(distance, elapsed_seconds);
        }
        filtered_x_ = smooth_coordinate(filtered_x_, x, weight);
        filtered_y_ = smooth_coordinate(filtered_y_, y, weight);
    }

    static int drag_step(float offset_px, int applied_px) {
        const float bounded_offset = std::clamp(offset_px, -max_drag_offset_px, max_drag_offset_px);
        const int target_px = static_cast<int>(std::lround(bounded_offset));
        const int remaining_px = target_px - applied_px;
        return std::clamp(remaining_px, -max_step_px, max_step_px);
    }

    static int pointer_step(float pixels) {
        constexpr float limit = max_step_px;
        const float bounded_step = std::clamp(pixels, -limit, limit);
        return static_cast<int>(std::lround(bounded_step));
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
    std::int64_t next_move_ms_ = 0;
};
} // namespace wgr
