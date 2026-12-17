#include <wgr/camera.hpp>

#include <stdexcept>
#include <string>

namespace wgr {

Camera::Camera(const CameraConfig& config)
    : capture_(config.index, cv::CAP_V4L2) {
    if (!capture_.isOpened()) {
        throw std::runtime_error("Cannot open camera " + std::to_string(config.index));
    }

    // Camera drivers may negotiate different values.
    capture_.set(cv::CAP_PROP_FRAME_WIDTH, config.width);
    capture_.set(cv::CAP_PROP_FRAME_HEIGHT, config.height);
    capture_.set(cv::CAP_PROP_FPS, config.fps);
}

bool Camera::read(cv::Mat& frame) {
    return capture_.read(frame) && !frame.empty();
}

double Camera::width() const { return capture_.get(cv::CAP_PROP_FRAME_WIDTH); }
double Camera::height() const { return capture_.get(cv::CAP_PROP_FRAME_HEIGHT); }
double Camera::fps() const { return capture_.get(cv::CAP_PROP_FPS); }

} // namespace wgr
