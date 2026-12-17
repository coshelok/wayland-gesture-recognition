#pragma once

#include <opencv2/core.hpp>
#include <array>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace wgr {
struct Hand {
    // Image-normalized coordinates, with relative depth in z.
    std::array<cv::Point3f, 21> landmarks{};
    std::array<cv::Point3f, 21> world_landmarks{};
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

    // Input is BGR. Timestamps must be strictly increasing in milliseconds.
    std::vector<Hand> detect(const cv::Mat& frame, std::int64_t timestamp_ms);

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
}
