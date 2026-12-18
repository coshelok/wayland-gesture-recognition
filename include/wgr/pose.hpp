#pragma once

#include <wgr/hand_landmarker.hpp>
#include <algorithm>
#include <cmath>

namespace wgr {

// One detected hand in one frame. Gesture timing is handled by GestureEngine.
struct Pose {
    bool valid = false;
    bool open = false;
    bool fist = false;
    bool holding = false;
    float x = 0;
    float y = 0;
    float normal_z = 0;
};

enum class FingerState { invalid, extended, curled, uncertain };

inline float distance_3d(Point3 a, Point3 b) {
    return std::hypot(a.x - b.x, a.y - b.y, a.z - b.z);
}

inline Point3 vector_from_to(Point3 from, Point3 to) {
    return {to.x - from.x, to.y - from.y, to.z - from.z};
}

inline FingerState classify_finger(Point3 wrist, Point3 base, Point3 joint, Point3 tip) {
    constexpr float min_segment_length = 1e-5f;
    constexpr float extended_bend_cosine = -0.75f;
    constexpr float extended_reach_ratio = 1.15f;
    constexpr float curled_bend_cosine = -0.35f;
    constexpr float curled_reach_ratio = 1.02f;

    const float base_to_joint = distance_3d(base, joint);
    const float joint_to_tip = distance_3d(tip, joint);
    if (base_to_joint < min_segment_length || joint_to_tip < min_segment_length) {
        return FingerState::invalid;
    }

    // On a straight finger the two vectors point in opposite directions (cosine near -1).
    const Point3 to_base = vector_from_to(joint, base);
    const Point3 to_tip = vector_from_to(joint, tip);
    const float dot = to_base.x * to_tip.x + to_base.y * to_tip.y + to_base.z * to_tip.z;
    const float bend_cosine = dot / (base_to_joint * joint_to_tip);
    const float reach_ratio = distance_3d(tip, wrist) / std::max(distance_3d(base, wrist), min_segment_length);
    if (bend_cosine < extended_bend_cosine && reach_ratio > extended_reach_ratio) {
        return FingerState::extended;
    }
    if (bend_cosine > curled_bend_cosine || reach_ratio < curled_reach_ratio) {
        return FingerState::curled;
    }
    return FingerState::uncertain;
}

// The cross product points perpendicular to the palm. Its Z component changes
// sign when the hand flips over, even when curled fingertips are hidden.
inline Point3 palm_normal(Point3 wrist, Point3 index_base, Point3 little_base) {
    const Point3 index = vector_from_to(wrist, index_base);
    const Point3 little = vector_from_to(wrist, little_base);
    Point3 normal;
    normal.x = index.y * little.z - index.z * little.y;
    normal.y = index.z * little.x - index.x * little.z;
    normal.z = index.x * little.y - index.y * little.x;
    return normal;
}

inline Pose classify(const Hand& hand, float aspect) {
    constexpr float min_palm_width = 1e-5f;
    constexpr float min_relative_normal_length = 1e-4f;
    constexpr float open_palm_spread = 0.45f; // relative to palm width

    if (!std::isfinite(aspect) || aspect <= 0) {
        return {};
    }
    // World landmarks share a single unit. Image X and Z use the frame width,
    // so convert them to the same scale as Y before measuring distances.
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

    const Point3 wrist = points[0];
    const Point3 index_base = points[5];
    const Point3 little_base = points[17];
    const float palm_width = distance_3d(index_base, little_base);
    if (palm_width < min_palm_width || !std::isfinite(palm_width)) {
        return {};
    }

    int extended_fingers = 0;
    int curled_fingers = 0;
    // Each non-thumb finger has four landmarks, starting with the index finger at 5.
    for (int base_index = 5; base_index <= 17; base_index += 4) {
        const auto state =
            classify_finger(wrist, points[base_index], points[base_index + 1], points[base_index + 3]);
        if (state == FingerState::invalid) {
            return {};
        }
        if (state == FingerState::extended) {
            ++extended_fingers;
        } else if (state == FingerState::curled) {
            ++curled_fingers;
        }
    }

    const Point3 normal = palm_normal(wrist, index_base, little_base);
    const float normal_length = std::hypot(normal.x, normal.y, normal.z);
    if (!std::isfinite(normal_length) || normal_length < min_relative_normal_length * palm_width * palm_width) {
        return {};
    }

    const Point3 thumb_tip = points[4];
    const Point3 index_tip = points[8];
    const Point3 middle_tip = points[12];
    const float thumb_to_index = distance_3d(thumb_tip, index_tip);
    const float thumb_to_middle = distance_3d(thumb_tip, middle_tip);
    const float index_to_middle = distance_3d(index_tip, middle_tip);
    const float spread = std::max({thumb_to_index, thumb_to_middle, index_to_middle}) / palm_width;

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

    // Starting a grab requires all four fingers. One uncertain finger is
    // acceptable while holding, so a noisy landmark won't release the window.
    return {
        .valid = true,
        .open = extended_fingers == 4 && spread > open_palm_spread,
        .fist = curled_fingers == 4,
        .holding = curled_fingers >= 3 && extended_fingers == 0,
        .x = x,
        .y = y,
        .normal_z = normal.z / normal_length,
    };
}
} // namespace wgr
