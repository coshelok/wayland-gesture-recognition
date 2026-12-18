#pragma once

#include <cstdint>

namespace wgr {

// Borrowed RGB24 frame. Valid until the next camera read or camera destruction.
struct RgbFrame {
    const std::uint8_t* pixels = nullptr;
    int width = 0;
    int height = 0;
    int pitch = 0; // bytes per row, including possible padding
};

struct Point3 {
    float x = 0;
    float y = 0;
    float z = 0;
};
} // namespace wgr
