#pragma once

#include <wgr/hand_landmarker.hpp>
#include <wgr/pose.hpp>
#include <cmath>
#include <cstdint>
#include <functional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace wgr {

enum class Gesture { arm, disarm, grab, pointer };
enum class Phase { begin, update, end, cancel };

struct GestureEvent {
    Gesture gesture;
    Phase phase;
    std::int64_t timestamp_ms;
    float x = 0;
    float y = 0;
    float dx = 0;
    float dy = 0;
    float facing = 0;
};

constexpr std::string_view gesture_label(const GestureEvent& event) {
    // Completing the open-palm gesture starts control. Log the resulting state.
    switch (event.gesture) {
    case Gesture::arm: return "ARMED";
    case Gesture::disarm: return event.phase == Phase::cancel ? "DISARMED (automatic)" : "DISARMED";
    case Gesture::pointer: return "POINTER UPDATE";
    case Gesture::grab:
        switch (event.phase) {
        case Phase::begin: return "GRAB BEGIN";
        case Phase::update: return "GRAB UPDATE";
        case Phase::end: return "GRAB END";
        case Phase::cancel: return "GRAB CANCEL";
        }
    }
    return "?";
}

// One control hand only. Multiple hands, invalid geometry and tracking loss
// disarm instead of accidentally transferring an ongoing gesture.
class GestureEngine {
    enum class State { disarmed, pointer, grabbing };

public:
    using EventHandler = std::function<void(const GestureEvent&)>;

    // Deliver each event immediately, in the order it occurs.
    explicit GestureEngine(EventHandler handler) : emit_(std::move(handler)) {}

    bool armed() const { return state_ != State::disarmed; }

    void observe(const std::vector<Hand>& hands, float aspect, std::int64_t timestamp_ms) {
        if (last_observation_ms_ >= 0 && (timestamp_ms <= last_observation_ms_ ||
                                          timestamp_ms - last_observation_ms_ > tracking_timeout_ms)) {
            cancel(timestamp_ms);
        }
        last_observation_ms_ = timestamp_ms;

        if (hands.size() != 1) {
            cancel(timestamp_ms);
            return;
        }
        const auto& hand = hands.front();
        const auto wrist = hand.landmarks[0];
        if (!std::isfinite(wrist.x) || !std::isfinite(wrist.y)) {
            cancel(timestamp_ms);
            return;
        }
        if (hand_changed(hand)) {
            cancel(timestamp_ms);
        }
        wrist_ = wrist;
        handedness_ = hand.handedness;
        handedness_score_ = hand.handedness_score;
        has_previous_hand_ = true;

        const auto pose = classify(hand, aspect);
        if (!pose.valid) {
            cancel(timestamp_ms);
            return;
        }

        // A turn takes priority over both free movement and dragging.
        if (armed() && handle_turn(pose, timestamp_ms)) {
            return;
        }

        switch (state_) {
        case State::disarmed: update_activation(pose, timestamp_ms); break;
        case State::pointer: update_pointer(pose, timestamp_ms); break;
        case State::grabbing: update_grab(pose, timestamp_ms); break;
        }
    }

    void tick(std::int64_t timestamp_ms) {
        if (last_observation_ms_ >= 0 && timestamp_ms - last_observation_ms_ > tracking_timeout_ms &&
            (has_previous_hand_ || armed())) {
            cancel(timestamp_ms);
        }
    }

    void cancel(std::int64_t timestamp_ms) {
        if (state_ == State::grabbing) {
            emit_(grab_event(Phase::cancel, timestamp_ms, last_pose_));
        }
        if (armed()) {
            emit_(GestureEvent{Gesture::disarm, Phase::cancel, timestamp_ms});
        }
        has_previous_hand_ = false;
        state_ = State::disarmed;
        release_started_ms_ = -1;
        grab_started_ms_ = -1;
        turn_started_ms_ = -1;
        activation_started_ms_ = -1;
        last_observation_ms_ = -1;
    }

private:
    // Hold durations and tracking timeout, in milliseconds.
    static constexpr int activation_hold_ms = 100;
    static constexpr int grab_hold_ms = 100;
    static constexpr int release_hold_ms = 60;
    static constexpr int turn_hold_ms = 100;
    static constexpr int tracking_timeout_ms = 200;

    // Wrist jump is measured in normalized image coordinates.
    static constexpr float max_wrist_jump = 0.25f;
    static constexpr float reliable_label_score = 0.8f;

    // Facing is the Z component of a unit palm normal, relative to activation.
    static constexpr float front_facing_threshold = 0.4f;
    static constexpr float back_facing_threshold = -0.4f;
    static constexpr float pause_facing_threshold = 0.25f;

    bool hand_changed(const Hand& hand) const {
        if (!has_previous_hand_) {
            return false;
        }
        const Point3 wrist = hand.landmarks[0];
        if (std::hypot(wrist.x - wrist_.x, wrist.y - wrist_.y) > max_wrist_jump) {
            return true;
        }

        // Ignore a left/right label change unless both readings are reliable.
        const bool previous_reliable = !handedness_.empty() && handedness_score_ > reliable_label_score;
        const bool current_reliable =
            !hand.handedness.empty() && hand.handedness_score > reliable_label_score;
        return previous_reliable && current_reliable && handedness_ != hand.handedness;
    }

    void update_activation(const Pose& pose, std::int64_t timestamp_ms) {
        const bool palm_visible = pose.open && std::abs(pose.normal_z) >= front_facing_threshold;
        if (!held(palm_visible, activation_started_ms_, timestamp_ms, activation_hold_ms)) {
            return;
        }

        // The open palm sets the reference direction for either hand.
        palm_sign_ = std::copysign(1.0f, pose.normal_z);
        state_ = State::pointer;
        activation_started_ms_ = -1;
        emit_(GestureEvent{Gesture::arm, Phase::end, timestamp_ms});
    }

    // Return true when the turn pauses motion or stops control entirely.
    bool handle_turn(const Pose& pose, std::int64_t timestamp_ms) {
        const float facing = pose.normal_z * palm_sign_;
        const bool continuing_turn = turn_started_ms_ >= 0 && pose.holding;
        const bool turned = facing <= back_facing_threshold && (pose.fist || continuing_turn);
        if (held(turned, turn_started_ms_, timestamp_ms, turn_hold_ms)) {
            if (state_ == State::grabbing) {
                emit_(grab_event(Phase::cancel, timestamp_ms, last_pose_));
            }
            state_ = State::disarmed;
            turn_started_ms_ = -1;
            release_started_ms_ = -1;
            grab_started_ms_ = -1;
            emit_(GestureEvent{Gesture::disarm, Phase::end, timestamp_ms});
            return true;
        }

        // Freeze movement as soon as the fist turns sideways.
        if (pose.holding && facing < pause_facing_threshold) {
            release_started_ms_ = -1;
            grab_started_ms_ = -1;
            return true;
        }
        return false;
    }

    void update_pointer(const Pose& pose, std::int64_t timestamp_ms) {
        if (held(pose.fist, grab_started_ms_, timestamp_ms, grab_hold_ms)) {
            state_ = State::grabbing;
            grab_started_ms_ = -1;
            origin_x_ = pose.x;
            origin_y_ = pose.y;
            last_pose_ = pose;
            emit_(grab_event(Phase::begin, timestamp_ms, pose));
        } else if (!pose.holding) {
            emit_(GestureEvent{Gesture::pointer, Phase::update, timestamp_ms, pose.x, pose.y});
        }
    }

    void update_grab(const Pose& pose, std::int64_t timestamp_ms) {
        if (held(!pose.holding, release_started_ms_, timestamp_ms, release_hold_ms)) {
            emit_(grab_event(Phase::end, timestamp_ms, pose));
            state_ = State::pointer;
            release_started_ms_ = -1;
        } else if (pose.holding) {
            last_pose_ = pose;
            emit_(grab_event(Phase::update, timestamp_ms, pose));
        }
    }

    static bool held(bool condition, std::int64_t& started_ms, std::int64_t timestamp_ms,
                     int duration_ms) {
        if (!condition) {
            started_ms = -1;
            return false;
        }
        if (started_ms < 0) {
            started_ms = timestamp_ms;
        }
        return timestamp_ms - started_ms >= duration_ms;
    }

    GestureEvent grab_event(Phase phase, std::int64_t timestamp_ms, const Pose& pose) const {
        return {Gesture::grab,
                phase,
                timestamp_ms,
                pose.x,
                pose.y,
                pose.x - origin_x_,
                pose.y - origin_y_,
                pose.normal_z * palm_sign_};
    }

    EventHandler emit_;
    State state_ = State::disarmed;
    bool has_previous_hand_ = false;
    std::int64_t last_observation_ms_ = -1;
    std::int64_t activation_started_ms_ = -1;
    std::int64_t turn_started_ms_ = -1;
    std::int64_t grab_started_ms_ = -1;
    std::int64_t release_started_ms_ = -1;
    Point3 wrist_{};
    std::string handedness_;
    float palm_sign_ = 1;
    float handedness_score_ = 0;
    float origin_x_ = 0;
    float origin_y_ = 0;
    Pose last_pose_{};
};
} // namespace wgr
