#pragma once

#include <wgr/frame.hpp>
#include <array>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace wgr {

struct Hand {
    // Normalized image coordinates; world coordinates are in meters.
    std::array<Point3, 21> landmarks{};
    std::array<Point3, 21> world_landmarks{};
    bool has_world_landmarks = false;
    std::string handedness;
    float handedness_score = 0.0f;
};

class HandLandmarker {
public:
    explicit HandLandmarker(const std::string& model, int max_hands = 1);
    ~HandLandmarker();
    HandLandmarker(const HandLandmarker&) = delete;
    HandLandmarker& operator=(const HandLandmarker&) = delete;
    // RGB24 input. Timestamps must be strictly increasing in milliseconds.
    std::vector<Hand> detect(const RgbFrame& frame, std::int64_t timestamp_ms);

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
} // namespace wgr
