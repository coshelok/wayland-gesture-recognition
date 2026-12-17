#include <wgr/camera.hpp>

#include <stdexcept>
#include <iostream>
#include <string>

namespace wgr {

Camera::Camera(const CameraConfig& config)
    {
    if (!capture_.open(config.index, cv::CAP_V4L2)) {
        capture_.release();
        capture_.open(config.index, cv::CAP_ANY);
    }
    if (!capture_.isOpened()) {
        throw std::runtime_error("Cannot open camera " + std::to_string(config.index) +
                                 ". Check /dev/video* and device permissions.");
    }

    // Camera drivers may negotiate different values.
    std::cerr << "Camera backend: " << capture_.getBackendName() << '\n';
    if (!capture_.set(cv::CAP_PROP_FRAME_WIDTH, config.width))
        std::cerr << "Warning: requested width not accepted\n";
    if (!capture_.set(cv::CAP_PROP_FRAME_HEIGHT, config.height))
        std::cerr << "Warning: requested height not accepted\n";
    if (!capture_.set(cv::CAP_PROP_FPS, config.fps))
        std::cerr << "Warning: requested FPS not accepted\n";
}

bool Camera::read(cv::Mat& frame) {
    return capture_.read(frame) && !frame.empty();
}

double Camera::width() const { return capture_.get(cv::CAP_PROP_FRAME_WIDTH); }
double Camera::height() const { return capture_.get(cv::CAP_PROP_FRAME_HEIGHT); }
double Camera::fps() const { return capture_.get(cv::CAP_PROP_FPS); }

} // namespace wgr
