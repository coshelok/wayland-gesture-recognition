#pragma once
#include <wgr/palm_detector.hpp>
#include <array>
#include <optional>

namespace wgr {
struct HandPose {
    std::array<cv::Point3f, 21> landmarks;
    float confidence;
};
class HandPoseEstimator {
public:
    explicit HandPoseEstimator(const std::string& path);
    std::optional<HandPose> estimate(const cv::Mat& frame, const Palm& palm);
private:
    cv::dnn::Net net_;
};
void draw_hand(cv::Mat& frame, const HandPose& hand);
}
