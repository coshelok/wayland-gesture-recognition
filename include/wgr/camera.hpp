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
};

// SDL must be initialized with SDL_INIT_CAMERA before constructing this class.
class Camera {
public:
    explicit Camera(const CameraConfig& config);
    ~Camera();
    Camera(const Camera&) = delete;
    Camera& operator=(const Camera&) = delete;

    // Nonblocking. Discards queued stale frames instead of accumulating latency.
    bool read();
    RgbFrame frame() const;
    SDL_CameraID id() const { return id_; }
    int permission() const;
    bool format(SDL_CameraSpec& spec) const;
    static void list_devices();

private:
    SDL_CameraID id_{};
    SDL_Camera* camera_ = nullptr;
    SDL_Surface* frame_ = nullptr;
    std::unique_ptr<SDL_Surface, decltype(&SDL_DestroySurface)> rgb_{nullptr, &SDL_DestroySurface};
    void release_frame();
};
}
