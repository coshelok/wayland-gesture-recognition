#include <wgr/camera.hpp>
#include <iostream>
#include <memory>
#include <stdexcept>
#include <string>

namespace wgr {
namespace {
using CameraList = std::unique_ptr<SDL_CameraID, decltype(&SDL_free)>;

CameraList devices(int& count) {
    CameraList list(SDL_GetCameras(&count), &SDL_free);
    if (!list) throw std::runtime_error(std::string("List cameras: ") + SDL_GetError());
    return list;
}
}

void Camera::list_devices() {
    int count = 0;
    const auto list = devices(count);
    for (int i = 0; i < count; ++i) {
        const char* name = SDL_GetCameraName(list.get()[i]);
        std::cout << i << ": " << (name ? name : "Unknown camera") << '\n';
    }
    if (count == 0) std::cout << "No cameras found\n";
}

Camera::Camera(const CameraConfig& config) {
    int count = 0;
    const auto list = devices(count);
    if (config.index < 0 || config.index >= count)
        throw std::runtime_error("Camera index unavailable. Run wgr --list-cameras.");
    id_ = list.get()[config.index];
    SDL_CameraSpec desired{};
    desired.format = SDL_PIXELFORMAT_RGB24;
    desired.colorspace = SDL_COLORSPACE_SRGB;
    desired.width = config.width;
    desired.height = config.height;
    desired.framerate_numerator = config.fps;
    desired.framerate_denominator = 1;
    camera_ = SDL_OpenCamera(id_, &desired);
    if (!camera_)
        throw std::runtime_error(std::string("Open camera: ") + SDL_GetError());
}

void Camera::release_frame() {
    if (frame_) {
        SDL_ReleaseCameraFrame(camera_, frame_);
        frame_ = nullptr;
    }
}

Camera::~Camera() {
    release_frame();
    if (camera_) SDL_CloseCamera(camera_);
}

bool Camera::read() {
    release_frame();
    frame_ = SDL_AcquireCameraFrame(camera_, nullptr);
    if (!frame_) return false;
    // SDL owns the queue. Keep only the newest available frame; bound the drain.
    for (int i = 0; i < 8; ++i) {
        SDL_Surface* newer = SDL_AcquireCameraFrame(camera_, nullptr);
        if (!newer) break;
        release_frame();
        frame_ = newer;
    }
    if (frame_->format != SDL_PIXELFORMAT_RGB24)
        throw std::runtime_error("Camera did not provide the requested RGB24 format");
    return true;
}

RgbFrame Camera::frame() const {
    if (!frame_) return {};
    return {static_cast<const std::uint8_t*>(frame_->pixels),
            frame_->w, frame_->h, frame_->pitch};
}

SDL_CameraPermissionState Camera::permission() const {
    return SDL_GetCameraPermissionState(camera_);
}
bool Camera::format(SDL_CameraSpec& spec) const {
    return SDL_GetCameraFormat(camera_, &spec);
}
}
