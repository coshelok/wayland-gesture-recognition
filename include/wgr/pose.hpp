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
    const float dot_product = to_base.x * to_tip.x + to_base.y * to_tip.y + to_base.z * to_tip.z;
    const float length_product = base_to_joint * joint_to_tip;
    const float bend_cosine = dot_product / length_product;

    // Compare both distances from the wrist. Protect the division if the base
    // overlaps the wrist in the detected hand.
    const float wrist_to_base = distance_3d(base, wrist);
    const float wrist_to_tip = distance_3d(tip, wrist);
    const float reach_ratio = wrist_to_tip / std::max(wrist_to_base, min_segment_length);

    // An extended finger must be both straight and far enough from the wrist.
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

Pose classify(const Hand& hand, float aspect);
} // namespace wgr
