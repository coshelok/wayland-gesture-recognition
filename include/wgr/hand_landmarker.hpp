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

    // A single uncertain left/right label should not interrupt tracking.
    bool handedness_changed(const std::string& previous_label, float previous_score) const {
        constexpr float reliable_label_score = 0.8f;
        const bool previous_reliable = !previous_label.empty() && previous_score > reliable_label_score;
        const bool current_reliable = !handedness.empty() && handedness_score > reliable_label_score;
        return previous_reliable && current_reliable && previous_label != handedness;
    }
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
