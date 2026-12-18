#pragma once

#include <wgr/hand_landmarker.hpp>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string_view>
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

constexpr std::string_view name(Gesture gesture) {
    switch (gesture) {
    case Gesture::arm: return "ARM";
    case Gesture::disarm: return "DISARM";
    case Gesture::grab: return "GRAB";
    case Gesture::pointer: return "POINTER";
    }
    return "?";
}

constexpr std::string_view name(Phase phase) {
    switch (phase) {
    case Phase::begin: return "BEGIN";
    case Phase::update: return "UPDATE";
    case Phase::end: return "END";
    case Phase::cancel: return "CANCEL";
    }
    return "?";
}

struct Pose {
    bool valid = false;
    bool open = false;
    bool fist = false;
    bool holding = false;
    float x = 0;
    float y = 0;
    float normal_z = 0;
};

inline Pose classify(const Hand& hand, float aspect) {
    if (!std::isfinite(aspect) || aspect <= 0) {
        return {};
    }
    auto points = hand.has_world_landmarks ? hand.world_landmarks : hand.landmarks;
    for (auto& point : points) {
        if (!hand.has_world_landmarks) {
            point.x *= aspect;
            point.z *= aspect;
        }
        if (!std::isfinite(point.x) || !std::isfinite(point.y) || !std::isfinite(point.z)) {
            return {};
        }
    }
    const auto distance = [](Point3 a, Point3 b) {
        return std::hypot(a.x - b.x, a.y - b.y, a.z - b.z);
    };
    const float palm_width = distance(points[5], points[17]);
    if (palm_width < 1e-5f || !std::isfinite(palm_width)) {
        return {};
    }
    int extended_fingers = 0;
    int curled_fingers = 0;
    // Each non-thumb finger has four landmarks, starting with the index finger at 5.
    for (int base_index = 5; base_index <= 17; base_index += 4) {
        const auto finger_base = points[base_index];
        const auto middle_joint = points[base_index + 1];
        const auto fingertip = points[base_index + 3];
        const float base_to_joint = distance(finger_base, middle_joint);
        const float joint_to_tip = distance(fingertip, middle_joint);
        if (base_to_joint < 1e-5f || joint_to_tip < 1e-5f) {
            return {};
        }
        const float bend_cosine = ((finger_base.x - middle_joint.x) * (fingertip.x - middle_joint.x) +
                                   (finger_base.y - middle_joint.y) * (fingertip.y - middle_joint.y) +
                                   (finger_base.z - middle_joint.z) * (fingertip.z - middle_joint.z)) /
                                  (base_to_joint * joint_to_tip);
        const float reach_ratio =
            distance(fingertip, points[0]) / std::max(distance(finger_base, points[0]), 1e-5f);
        if (bend_cosine < -0.75f && reach_ratio > 1.15f) {
            ++extended_fingers;
        }
        if (bend_cosine > -0.35f || reach_ratio < 1.02f) {
            ++curled_fingers;
        }
    }

    // The palm plane stays measurable when the fingertips curl out of sight.
    // Its normal changes sign on a flip, but not on rotation in the image.
    const auto from_wrist = [&](int i) {
        return Point3{points[i].x - points[0].x, points[i].y - points[0].y, points[i].z - points[0].z};
    };
    const auto index_base = from_wrist(5);
    const auto little_base = from_wrist(17);
    const Point3 normal{index_base.y * little_base.z - index_base.z * little_base.y,
                        index_base.z * little_base.x - index_base.x * little_base.z,
                        index_base.x * little_base.y - index_base.y * little_base.x};
    const float normal_length = std::hypot(normal.x, normal.y, normal.z);
    if (!std::isfinite(normal_length) || normal_length < 1e-4f * palm_width * palm_width) {
        return {};
    }
    const float spread = std::max({distance(points[4], points[8]), distance(points[4], points[12]),
                                   distance(points[8], points[12])}) /
                         palm_width;
    const bool open = extended_fingers == 4 && spread > 0.45f;
    // The wrist and four knuckles define the pointer position in the camera image.
    float x = 0;
    float y = 0;
    for (int landmark_index : {0, 5, 9, 13, 17}) {
        x += hand.landmarks[landmark_index].x / 5;
        y += hand.landmarks[landmark_index].y / 5;
    }
    if (!std::isfinite(spread) || !std::isfinite(x) || !std::isfinite(y)) {
        return {};
    }
    return {
        .valid = true,
        .open = open,
        .fist = curled_fingers == 4,
        .holding = curled_fingers >= 3 && extended_fingers == 0,
        .x = x,
        .y = y,
        .normal_z = normal.z / normal_length,
    };
}

// One control hand only. Multiple hands, invalid geometry and tracking loss
// disarm instead of accidentally transferring an ongoing gesture.
class GestureEngine {
public:
    bool armed() const { return armed_; }

    template <class Emit>
    void observe(const std::vector<Hand>& hands, float aspect, std::int64_t timestamp_ms, Emit&& emit) {
        if (last_observation_ms_ >= 0 &&
            (timestamp_ms <= last_observation_ms_ || timestamp_ms - last_observation_ms_ > 200)) {
            cancel(timestamp_ms, emit);
        }
        last_observation_ms_ = timestamp_ms;
        if (hands.size() != 1) {
            cancel(timestamp_ms, emit);
            return;
        }
        const auto& hand = hands.front();
        const auto wrist = hand.landmarks[0];
        if (!std::isfinite(wrist.x) || !std::isfinite(wrist.y)) {
            cancel(timestamp_ms, emit);
            return;
        }
        if (has_previous_hand_ &&
            (std::hypot(wrist.x - wrist_.x, wrist.y - wrist_.y) > 0.25f ||
             (!handedness_.empty() && !hand.handedness.empty() && handedness_score_ > 0.8f &&
              hand.handedness_score > 0.8f && handedness_ != hand.handedness))) {
            cancel(timestamp_ms, emit);
        }
        wrist_ = wrist;
        handedness_ = hand.handedness;
        handedness_score_ = hand.handedness_score;
        has_previous_hand_ = true;
        const auto pose = classify(hand, aspect);
        if (!pose.valid) {
            cancel(timestamp_ms, emit);
            return;
        }

        if (!armed_) {
            // Calibrate with the open palm facing the camera. This also works
            // when the model does not provide a reliable handedness label.
            if (held(pose.open && std::abs(pose.normal_z) >= 0.4f, activation_started_ms_, timestamp_ms,
                     350)) {
                palm_sign_ = std::copysign(1.0f, pose.normal_z);
                armed_ = true;
                activation_started_ms_ = -1;
                emit(GestureEvent{Gesture::arm, Phase::end, timestamp_ms});
            }
            return;
        }

        const float facing = pose.normal_z * palm_sign_;
        const bool turned = facing <= -0.4f && (pose.fist || (turn_started_ms_ >= 0 && pose.holding));
        if (held(turned, turn_started_ms_, timestamp_ms, 150)) {
            if (grabbing_) {
                emit(event(Phase::cancel, timestamp_ms, last_pose_));
            }
            armed_ = false;
            grabbing_ = false;
            turn_started_ms_ = -1;
            release_started_ms_ = -1;
            grab_started_ms_ = -1;
            emit(GestureEvent{Gesture::disarm, Phase::end, timestamp_ms});
            return;
        }

        // Freeze during the turn, including the edge-on transition.
        if (pose.holding && facing < 0.25f) {
            release_started_ms_ = -1;
            grab_started_ms_ = -1;
            return;
        }
        if (!grabbing_) {
            if (held(pose.fist, grab_started_ms_, timestamp_ms, 100)) {
                grabbing_ = true;
                grab_started_ms_ = -1;
                origin_x_ = pose.x;
                origin_y_ = pose.y;
                last_pose_ = pose;
                emit(event(Phase::begin, timestamp_ms, pose));
            } else if (!pose.holding) {
                emit(GestureEvent{Gesture::pointer, Phase::update, timestamp_ms, pose.x, pose.y});
            }
            return;
        }
        if (held(!pose.holding, release_started_ms_, timestamp_ms, 60)) {
            emit(event(Phase::end, timestamp_ms, pose));
            grabbing_ = false;
            release_started_ms_ = -1;
        } else if (pose.holding) {
            last_pose_ = pose;
            emit(event(Phase::update, timestamp_ms, pose));
        }
    }

    template <class Emit> void tick(std::int64_t timestamp_ms, Emit&& emit) {
        if (last_observation_ms_ >= 0 && timestamp_ms - last_observation_ms_ > 200 &&
            (has_previous_hand_ || armed_)) {
            cancel(timestamp_ms, emit);
        }
    }

    template <class Emit> void cancel(std::int64_t timestamp_ms, Emit&& emit) {
        if (grabbing_) {
            emit(event(Phase::cancel, timestamp_ms, last_pose_));
        }
        if (armed_) {
            emit(GestureEvent{Gesture::disarm, Phase::cancel, timestamp_ms});
        }
        has_previous_hand_ = false;
        grabbing_ = false;
        armed_ = false;
        release_started_ms_ = -1;
        grab_started_ms_ = -1;
        turn_started_ms_ = -1;
        activation_started_ms_ = -1;
        last_observation_ms_ = -1;
    }

private:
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

    GestureEvent event(Phase phase, std::int64_t timestamp_ms, const Pose& pose) const {
        return {Gesture::grab,
                phase,
                timestamp_ms,
                pose.x,
                pose.y,
                pose.x - origin_x_,
                pose.y - origin_y_,
                pose.normal_z * palm_sign_};
    }

    bool armed_ = false;
    bool grabbing_ = false;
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
