#pragma once

#include <wgr/camera.hpp>
#include <string>

namespace wgr {

struct Settings {
    CameraConfig camera;
    bool fixed_fps = false;
    int frame_limit = 0;
    bool camera_only = false;
    bool headless = !WGR_PREVIEW;
    bool mirror = true;

    std::string model = WGR_DEFAULT_MODEL;
    int max_hands = 1;
    bool adaptive = true;
    bool smooth = true;

    bool window_control = false;
    int gain = 1600;

    bool show_help = false;
    bool list_cameras = false;
    bool self_test = false;
    bool stats = false;
    bool gesture_log = false;
    bool gesture_updates = false;
};

Settings parse_arguments(int argc, char** argv);
void print_usage();

} // namespace wgr
