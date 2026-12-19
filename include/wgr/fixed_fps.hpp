#pragma once

#include <SDL3/SDL_camera.h>

namespace wgr {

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
