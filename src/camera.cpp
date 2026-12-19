#include <wgr/camera.hpp>
#include <cmath>
#include <iostream>
#include <limits>
#include <memory>
#include <stdexcept>
#include <string>

namespace wgr {

namespace {
using CameraList = std::unique_ptr<SDL_CameraID, decltype(&SDL_free)>;

CameraList devices(int& count) {
    CameraList list(SDL_GetCameras(&count), &SDL_free);
    if (!list) {
        throw std::runtime_error(std::string("List cameras: ") + SDL_GetError());
    }
    return list;
}

SDL_Camera* open_native(SDL_CameraID id, int fps) {
    int count = 0;
    std::unique_ptr<SDL_CameraSpec*, decltype(&SDL_free)> modes(
        SDL_GetCameraSupportedFormats(id, &count), &SDL_free);
    if (!modes) {
        throw std::runtime_error(std::string("List camera modes: ") + SDL_GetError());
    }

    const SDL_CameraSpec* selected_mode = nullptr;
    std::int64_t selected_pixel_count = 0;
    double best_fps_error = std::numeric_limits<double>::infinity();
    for (int i = 0; i < count; ++i) {
        const auto* mode = modes.get()[i];
        if (mode->width <= 0 || mode->height <= 0) {
            continue;
        }
        const auto pixel_count = static_cast<std::int64_t>(mode->width) * mode->height;
        // Prefer more pixels. At equal resolution, choose the closest known frame rate.
        double fps_error = std::numeric_limits<double>::infinity();
        if (mode->framerate_denominator > 0 && mode->framerate_numerator > 0) {
            const double mode_fps = double(mode->framerate_numerator) / mode->framerate_denominator;
            fps_error = std::abs(mode_fps - fps);
        }
        if (pixel_count > selected_pixel_count ||
            (pixel_count == selected_pixel_count && fps_error < best_fps_error)) {
            selected_mode = mode;
            selected_pixel_count = pixel_count;
            best_fps_error = fps_error;
        }
    }
    // Some devices expose no modes before permission is granted. A null
    // request lets SDL open the device in its own native format.
    return SDL_OpenCamera(id, selected_mode);
}

RgbFrame rgb_frame(const SDL_Surface& surface) {
    return {static_cast<const std::uint8_t*>(surface.pixels), surface.w, surface.h, surface.pitch};
}
} // namespace

void Camera::list_devices() {
    int count = 0;
    const auto list = devices(count);
    for (int i = 0; i < count; ++i) {
        const char* name = SDL_GetCameraName(list.get()[i]);
        std::cout << i << ": " << (name ? name : "Unknown camera") << '\n';
    }
    if (count == 0) {
        std::cout << "No cameras found\n";
    }
}

Camera::Camera(const CameraConfig& config) {
    int count = 0;
    const auto list = devices(count);
    if (config.index < 0 || config.index >= count) {
        throw std::runtime_error("Camera index unavailable. Run wgr --list-cameras.");
    }
    id_ = list.get()[config.index];
    if (!config.width && !config.height) {
        camera_ = open_native(id_, config.fps);
        if (camera_) {
            std::cout << "Native camera capture (1:1), target " << config.fps << " FPS\n";
        }
    } else {
        SDL_CameraSpec desired{};
        desired.format = SDL_PIXELFORMAT_RGB24;
        desired.colorspace = SDL_COLORSPACE_SRGB;
        desired.width = config.width ? config.width : 1280;
        desired.height = config.height ? config.height : 720;
        desired.framerate_numerator = config.fps;
        desired.framerate_denominator = 1;
        camera_ = SDL_OpenCamera(id_, &desired);
        if (camera_) {
            std::cout << "Requested camera: " << desired.width << 'x' << desired.height << " @ "
                      << config.fps << " FPS\n";
        }
    }
    if (!camera_) {
        throw std::runtime_error(std::string("Open camera: ") + SDL_GetError());
    }
}

void Camera::release_frame() {
    if (frame_) {
        SDL_ReleaseCameraFrame(camera_, frame_);
        frame_ = nullptr;
    }
}

Camera::~Camera() {
    release_frame();
    if (camera_) {
        SDL_CloseCamera(camera_);
    }
}

RgbFrame Camera::read() {
    if (!acquire_latest_frame()) {
        return {};
    }
    if (frame_->format == SDL_PIXELFORMAT_RGB24) {
        // The caller borrows these pixels until the next read.
        return rgb_frame(*frame_);
    }
    if (convert_to_rgb()) {
        // The RGB buffer now owns the pixels. SDL can reuse its camera buffer immediately.
        release_frame();
        return rgb_frame(*rgb_);
    }

    // A failed conversion can leave a partial image in the RGB buffer.
    // Drop this frame so tracking can time out normally while we wait for the next one.
    ++conversion_drops_;
    const auto now = SDL_GetTicks();
    if (now >= next_warning_ms_) {
        std::cerr << "WGR: skipping camera frame (" << SDL_GetPixelFormatName(frame_->format)
                  << "): " << SDL_GetError() << '\n';
        next_warning_ms_ = now + 5000;
    }
    release_frame();
    return {};
}

bool Camera::acquire_latest_frame() {
    release_frame();
    frame_ = SDL_AcquireCameraFrame(camera_, nullptr);
    if (!frame_) {
        return false;
    }
    // Limit the number of skipped frames so a busy camera cannot stall the main loop.
    for (int i = 0; i < 8; ++i) {
        SDL_Surface* newer = SDL_AcquireCameraFrame(camera_, nullptr);
        if (!newer) {
            break;
        }
        release_frame();
        ++skipped_frames_;
        frame_ = newer;
    }
    return true;
}

bool Camera::convert_to_rgb() {
    // Reuse the buffer while the frame dimensions stay the same.
    if (!rgb_ || rgb_->w != frame_->w || rgb_->h != frame_->h) {
        rgb_.reset(SDL_CreateSurface(frame_->w, frame_->h, SDL_PIXELFORMAT_RGB24));
        if (!rgb_) {
            throw std::runtime_error(std::string("Create RGB frame: ") + SDL_GetError());
        }
    }
    return SDL_ConvertPixelsAndColorspace(
        frame_->w, frame_->h, frame_->format, SDL_GetSurfaceColorspace(frame_), 0, frame_->pixels,
        frame_->pitch, rgb_->format, SDL_COLORSPACE_SRGB, 0, rgb_->pixels, rgb_->pitch);
}

bool Camera::permission_denied() const {
    return SDL_GetCameraPermissionState(camera_) < 0;
}

void Camera::print_format(const RgbFrame& frame) const {
    SDL_CameraSpec spec{};
    if (SDL_GetCameraFormat(camera_, &spec)) {
        std::cout << "Camera output: " << spec.width << 'x' << spec.height;
        if (spec.framerate_denominator > 0) {
            std::cout << " @ " << double(spec.framerate_numerator) / spec.framerate_denominator
                      << " FPS";
        }
        std::cout << " (negotiated)\n";
    }
    std::cout << "Actual RGB frame: " << frame.width << 'x' << frame.height << '\n';
}
} // namespace wgr
