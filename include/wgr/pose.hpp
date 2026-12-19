#pragma once

#include <wgr/hand_landmarker.hpp>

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

Pose classify(const Hand& hand, float aspect);
} // namespace wgr
