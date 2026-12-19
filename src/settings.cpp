#include <wgr/settings.hpp>
#include <charconv>
#include <iostream>
#include <stdexcept>
#include <string_view>
#include <system_error>

namespace wgr {
namespace {
int parse_int(std::string_view value, int minimum, int maximum) {
    int number{};
    const auto [end, error] = std::from_chars(value.data(), value.data() + value.size(), number);
    if (error != std::errc{} || end != value.data() + value.size() || number < minimum ||
        number > maximum) {
        throw std::invalid_argument("Invalid number: " + std::string(value));
    }
    return number;
}

// For "--fps 30", index starts at "--fps" and advances to "30".
// The loop then moves to the next option.
int next_number(int argc, char* argv[], int& index, int minimum, int maximum) {
    if (index + 1 >= argc) {
        throw std::invalid_argument("Missing value for " + std::string(argv[index]));
    }
    ++index;
    return parse_int(argv[index], minimum, maximum);
}

} // namespace

void print_usage() {
    std::cout << "WGR " << WGR_VERSION << " (SDL3 + MediaPipe)\n"
              << "Usage: wgr [--camera N] [--width N] [--height N] [--fps N] [--fixed-fps]\n"
              << "           [--hands 1|2] [--model PATH] [--headless] [--frames N]\n"
              << "           [--no-mirror] [--camera-only] [--stats]\n"
              << "           [--list-cameras] [--self-test] [--full-rate] [--raw]\n"
              << "           [--gestures] [--gesture-updates] [--window-control] [--gain N]\n"
              << "  --fixed-fps  Disable exposure-driven FPS changes during capture (V4L2).\n";
}

Settings parse_arguments(int argc, char** argv) {
    Settings settings;
    for (int i = 1; i < argc; ++i) {
        const std::string_view option = argv[i];

        if (option == "--help" || option == "-h") {
            settings.show_help = true;
            return settings;
        } else if (option == "--list-cameras") {
            settings.list_cameras = true;
        } else if (option == "--self-test") {
            settings.self_test = true;
        } else if (option == "--camera-only") {
            settings.camera_only = true;
        } else if (option == "--headless") {
            settings.headless = true;
        } else if (option == "--no-mirror") {
            settings.mirror = false;
        } else if (option == "--full-rate") {
            settings.adaptive = false;
        } else if (option == "--raw") {
            settings.smooth = false;
        } else if (option == "--window-control") {
            settings.window_control = true;
        } else if (option == "--gestures") {
            settings.gesture_log = true;
        } else if (option == "--gesture-updates") {
            settings.gesture_updates = true;
            settings.gesture_log = true;
        } else if (option == "--stats") {
            settings.stats = true;
        } else if (option == "--model" || option == "--hand-model") {
            ++i;
            if (i >= argc) {
                throw std::invalid_argument("Missing model path");
            }
            settings.model = argv[i];
        } else if (option == "--camera") {
            settings.camera.index = next_number(argc, argv, i, 0, 255);
        } else if (option == "--width") {
            settings.camera.width = next_number(argc, argv, i, 1, 8192);
        } else if (option == "--height") {
            settings.camera.height = next_number(argc, argv, i, 1, 8192);
        } else if (option == "--fps") {
            settings.camera.fps = next_number(argc, argv, i, 1, 240);
        } else if (option == "--fixed-fps") {
            settings.camera.fixed_fps = true;
        } else if (option == "--gain") {
            settings.gain = next_number(argc, argv, i, 100, 10000);
        } else if (option == "--frames") {
            settings.frame_limit = next_number(argc, argv, i, 1, 1000000);
        } else if (option == "--hands") {
            settings.max_hands = next_number(argc, argv, i, 1, 2);
        } else {
            throw std::invalid_argument("Unknown option: " + std::string(option));
        }
    }

    if (settings.window_control) {
        if (settings.camera_only || settings.self_test || settings.list_cameras ||
            settings.max_hands != 1) {
            throw std::invalid_argument("Window control needs one-hand live recognition");
        }
        // The preview would steal focus from the window being controlled.
        settings.headless = true;
        settings.gesture_log = true;
    }
    if (!settings.list_cameras && settings.camera_only && settings.self_test) {
        throw std::invalid_argument("Conflicting modes");
    }
    return settings;
}
} // namespace wgr
