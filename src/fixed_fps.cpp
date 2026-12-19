#include <wgr/fixed_fps.hpp>
#include <fcntl.h>
#include <linux/videodev2.h>
#include <sys/ioctl.h>
#include <unistd.h>
#include <cerrno>
#include <filesystem>
#include <iostream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <system_error>

namespace wgr {
namespace {
int camera_fd() {
    const char* driver = SDL_GetCurrentCameraDriver();
    if (!driver || std::string_view(driver) != "v4l2") {
        throw std::runtime_error("--fixed-fps needs V4L2. Try SDL_CAMERA_DRIVER=v4l2.");
    }

    // SDL camera indices do not correspond to /dev/video numbers. WGR opens one
    // camera, so look for its open descriptor and reject ambiguous matches.
    int found = -1;
    for (const auto& entry : std::filesystem::directory_iterator("/proc/self/fd")) {
        std::error_code error;
        const auto path = std::filesystem::read_symlink(entry.path(), error);
        if (error || !path.string().starts_with("/dev/video")) {
            continue;
        }
        if (found >= 0) {
            throw std::runtime_error("--fixed-fps found multiple open video devices.");
        }
        found = std::stoi(entry.path().filename().string());
    }
    if (found < 0) {
        throw std::runtime_error("--fixed-fps could not find the open V4L2 camera.");
    }
    return found;
}

bool exposure_control(int fd, unsigned long request, v4l2_ext_control& control) {
    control.id = V4L2_CID_EXPOSURE_AUTO_PRIORITY;
    v4l2_ext_controls controls{};
    controls.which = V4L2_CTRL_WHICH_CUR_VAL;
    controls.count = 1;
    controls.controls = &control;
    int result;
    do {
        result = ioctl(fd, request, &controls);
    } while (result < 0 && errno == EINTR);
    return result == 0;
}
} // namespace

void FixedFps::enable(SDL_CameraID camera) {
    if (fd_ >= 0) {
        return;
    }
    // Keep our own reference so a disconnect cannot redirect restoration to another camera.
    fd_ = fcntl(camera_fd(), F_DUPFD_CLOEXEC, 3);
    if (fd_ < 0) {
        throw std::system_error(errno, std::generic_category(), "--fixed-fps duplicate camera fd");
    }
    const char* name = SDL_GetCameraName(camera);
    v4l2_capability info{};
    if (!name || ioctl(fd_, VIDIOC_QUERYCAP, &info) < 0 ||
        !(info.device_caps & V4L2_CAP_VIDEO_CAPTURE) ||
        std::string_view(name) != reinterpret_cast<const char*>(info.card)) {
        throw std::runtime_error("--fixed-fps could not verify the selected camera.");
    }

    v4l2_ext_control control{};
    if (!exposure_control(fd_, VIDIOC_G_EXT_CTRLS, control)) {
        if (errno == EINVAL) {
            throw std::runtime_error("--fixed-fps requires a camera with exposure_dynamic_framerate.");
        }
        throw std::system_error(errno, std::generic_category(),
                                "--fixed-fps read exposure_dynamic_framerate");
    }
    // This control is boolean. Leave an existing 0 untouched, including on exit.
    if (control.value != 0) {
        control.value = 0;
        if (!exposure_control(fd_, VIDIOC_S_EXT_CTRLS, control)) {
            throw std::system_error(errno, std::generic_category(),
                                    "--fixed-fps disable exposure_dynamic_framerate");
        }
        restore_ = true;
        if (!exposure_control(fd_, VIDIOC_G_EXT_CTRLS, control) || control.value != 0) {
            throw std::runtime_error("--fixed-fps could not confirm exposure_dynamic_framerate=0.");
        }
    }
    std::cout << "Fixed FPS mode: exposure_dynamic_framerate=0\n";
}

FixedFps::~FixedFps() {
    if (fd_ < 0) {
        return;
    }
    if (restore_) {
        v4l2_ext_control control{};
        control.value = 1;
        if (!exposure_control(fd_, VIDIOC_S_EXT_CTRLS, control)) {
            std::cerr << "WGR: could not restore exposure_dynamic_framerate=1\n";
        }
    }
    close(fd_);
}
} // namespace wgr
