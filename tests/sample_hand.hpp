#pragma once

#include <wgr/hand_landmarker.hpp>

enum class HandShape { open_palm, fist, three_finger_pinch };

inline wgr::Hand sample(HandShape shape) {
    wgr::Hand hand;
    hand.landmarks[0] = {0.5f, 0.8f, 0};
    // A curled fingertip sits close to its base at y = 0.5.
    const float tip_y = shape == HandShape::fist ? 0.48f : 0.2f;
    for (int index = 5; index <= 17; index += 4) {
        const float x = 0.35f + (index - 5) / 40.0f;
        hand.landmarks[index] = {x, 0.5f, 0};
        hand.landmarks[index + 1] = {x, 0.4f, 0};
        hand.landmarks[index + 2] = {x, 0.3f, 0};
        hand.landmarks[index + 3] = {x, tip_y, 0};
    }
    hand.landmarks[4] = wgr::Point3{0.12f, 0.45f, 0};
    if (shape == HandShape::three_finger_pinch) {
        for (int index : {4, 8, 12}) {
            hand.landmarks[index] = {0.5f, 0.2f, 0};
        }
    }
    return hand;
}

inline wgr::Hand flipped(wgr::Hand hand) {
    for (auto& point : hand.landmarks) {
        point.x = 1 - point.x;
    }
    return hand;
}
