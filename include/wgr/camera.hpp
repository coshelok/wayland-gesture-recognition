#pragma once

#include <wgr/frame.hpp>
#include <SDL3/SDL.h>
#include <memory>

namespace wgr {

struct CameraConfig {
    int index = 0;
    // With both dimensions omitted, select a native capture mode.
    int width = 0;
    int height = 0;
    int fps = 30;
    bool fixed_fps = false;
};

// SDL must be initialized with SDL_INIT_CAMERA before constructing this class.
class Camera {
public:
    explicit Camera(const CameraConfig& config);
    ~Camera();
    Camera(const Camera&) = delete;
    Camera& operator=(const Camera&) = delete;

    // Nonblocking. An empty frame means no usable image is available yet.
    RgbFrame read();

    std::uint64_t conversion_drops() const { return conversion_drops_; }
    std::uint64_t skipped_frames() const { return skipped_frames_; }

    SDL_CameraID id() const { return id_; }

    bool permission_denied() const;
    void print_format(const RgbFrame& frame) const;
    static void list_devices();

private:
    bool acquire_latest_frame();
    bool convert_to_rgb();
    void release_frame();

    SDL_CameraID id_{};
    SDL_Camera* camera_ = nullptr;
    SDL_Surface* frame_ = nullptr;
    std::uint64_t conversion_drops_ = 0;
    std::uint64_t skipped_frames_ = 0;
    Uint64 next_warning_ms_ = 0;
    std::unique_ptr<SDL_Surface, decltype(&SDL_DestroySurface)> rgb_{nullptr, &SDL_DestroySurface};
};

// Keep the camera's original dynamic frame rate setting for this capture session.
class FixedFps {
public:
    FixedFps() = default;
    ~FixedFps();
    FixedFps(const FixedFps&) = delete;
    FixedFps& operator=(const FixedFps&) = delete;

    void enable(SDL_CameraID camera);

private:
    int fd_ = -1;
    bool restore_ = false;
};
} // namespace wgr
