#pragma once

#include <wgr/frame.hpp>
#include <SDL3/SDL.h>

namespace wgr {
struct CameraConfig {
    int index = 0;
    int width = 640;
    int height = 480;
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
    SDL_CameraPermissionState permission() const;
    bool format(SDL_CameraSpec& spec) const;
    static void list_devices();

private:
    SDL_CameraID id_{};
    SDL_Camera* camera_ = nullptr;
    SDL_Surface* frame_ = nullptr;
    void release_frame();
};
}
