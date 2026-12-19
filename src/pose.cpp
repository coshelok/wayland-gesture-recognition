#include <wgr/pose.hpp>
#include <algorithm>
#include <cmath>

namespace wgr {

namespace {
enum class FingerState { invalid, extended, curled, uncertain };

float distance_3d(Point3 a, Point3 b) {
    return std::hypot(a.x - b.x, a.y - b.y, a.z - b.z);
}

Point3 vector_from_to(Point3 from, Point3 to) {
    return {to.x - from.x, to.y - from.y, to.z - from.z};
}

FingerState classify_finger(Point3 wrist, Point3 base, Point3 joint, Point3 tip) {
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
Point3 palm_normal(Point3 wrist, Point3 index_base, Point3 little_base) {
    const Point3 index = vector_from_to(wrist, index_base);
    const Point3 little = vector_from_to(wrist, little_base);
    Point3 normal;
    normal.x = index.y * little.z - index.z * little.y;
    normal.y = index.z * little.x - index.x * little.z;
    normal.z = index.x * little.y - index.y * little.x;
    return normal;
}
} // namespace

Pose classify(const Hand& hand, float aspect) {
    constexpr float min_palm_width = 1e-5f;
    constexpr float min_relative_normal_length = 1e-4f;
    constexpr float open_palm_spread = 0.45f; // relative to palm width

    if (!std::isfinite(aspect) || aspect <= 0) {
        return {};
    }
    // World landmarks share a single unit. Image X and Z use the frame width,
    // so convert them to the same scale as Y before measuring distances.
    auto points = hand.has_world_landmarks ? hand.world_landmarks : hand.landmarks;
    for (Point3& point : points) {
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
    // Finger bases in order from the index finger to the little finger.
    for (int base_index : {5, 9, 13, 17}) {
        const Point3 base = points[base_index];
        const Point3 middle_joint = points[base_index + 1];
        const Point3 tip = points[base_index + 3];
        const FingerState state = classify_finger(wrist, base, middle_joint, tip);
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
    // The cross product scales with area. Use the same scale for the minimum length.
    const float min_normal_length = min_relative_normal_length * palm_width * palm_width;
    if (!std::isfinite(normal_length) || normal_length < min_normal_length) {
        return {};
    }

    const Point3 thumb_tip = points[4];
    const Point3 index_tip = points[8];
    const Point3 middle_tip = points[12];
    const float thumb_to_index = distance_3d(thumb_tip, index_tip);
    const float thumb_to_middle = distance_3d(thumb_tip, middle_tip);
    const float index_to_middle = distance_3d(index_tip, middle_tip);
    const float widest_gap = std::max({thumb_to_index, thumb_to_middle, index_to_middle});
    const float spread = widest_gap / palm_width;
    if (!std::isfinite(spread)) {
        return {};
    }

    // Average the wrist and four knuckles using the original image coordinates.
    Pose pose{};
    for (int landmark_index : {0, 5, 9, 13, 17}) {
        const Point3 point = hand.landmarks[landmark_index];
        pose.x += point.x / 5;
        pose.y += point.y / 5;
    }
    if (!std::isfinite(pose.x) || !std::isfinite(pose.y)) {
        return {};
    }

    pose.valid = true;
    pose.normal_z = normal.z / normal_length;
    pose.open = extended_fingers == 4 && spread > open_palm_spread;
    // All four fingers must curl to start a grab. One uncertain finger can keep it going.
    pose.fist = curled_fingers == 4;
    pose.holding = curled_fingers >= 3 && extended_fingers == 0;
    return pose;
}
} // namespace wgr
