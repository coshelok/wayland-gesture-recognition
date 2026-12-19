#include <wgr/pose.hpp>

namespace wgr {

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
