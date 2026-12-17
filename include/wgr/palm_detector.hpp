#pragma once

#include <opencv2/core.hpp>
#include <opencv2/dnn.hpp>
#include <array>
#include <string>
#include <vector>

namespace wgr {
struct Palm {
    cv::Rect2f box;
    std::array<cv::Point2f, 7> landmarks;
    float confidence;
};

class PalmDetector {
public:
    explicit PalmDetector(const std::string& model_path);
    std::vector<Palm> detect(const cv::Mat& frame);
private:
    cv::dnn::Net net_;
    std::vector<cv::Point2f> anchors_;
};
}
