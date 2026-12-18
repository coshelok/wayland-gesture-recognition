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
