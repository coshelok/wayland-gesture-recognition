#pragma once

#include <opencv2/core.hpp>
#include <opencv2/videoio.hpp>

namespace wgr {

struct CameraConfig {
    int index = 0;
    int width = 640;
    int height = 480;
    int fps = 30;
};

class Camera {
public:
    explicit Camera(const CameraConfig& config);
    bool read(cv::Mat& frame);
    double width() const;
    double height() const;
    double fps() const;

private:
    cv::VideoCapture capture_;
};

} // namespace wgr
