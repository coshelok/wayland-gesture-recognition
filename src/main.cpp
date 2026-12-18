#include <wgr/camera.hpp>
#include <wgr/hand_landmarker.hpp>
#include <wgr/tracking.hpp>
#include <wgr/gestures.hpp>
#include <wgr/window_control.hpp>
#if WGR_PREVIEW
#include <wgr/preview.hpp>
#endif
#include <algorithm>
#include <charconv>
#include <chrono>
#include <filesystem>
#include <iomanip>
#include <iostream>
#include <memory>
#include <stdexcept>
#include <string_view>
#include <system_error>
#include <vector>

namespace {
using Clock = std::chrono::steady_clock;

struct SdlSession {
    explicit SdlSession(bool preview) {
        const auto flags = SDL_INIT_CAMERA | SDL_INIT_EVENTS | (preview ? SDL_INIT_VIDEO : 0u);
        if (!SDL_Init(flags)) {
            const std::string error = SDL_GetError();
            SDL_Quit();
            throw std::runtime_error("SDL initialization: " + error);
        }
    }

    ~SdlSession() { SDL_Quit(); }
};

int parse_int(std::string_view value, int minimum, int maximum) {
    int number{};
    const auto [end, error] = std::from_chars(value.data(), value.data() + value.size(), number);
    if (error != std::errc{} || end != value.data() + value.size() || number < minimum ||
        number > maximum) {
        throw std::invalid_argument("Invalid number: " + std::string(value));
    }
    return number;
}

void usage() {
    std::cout << "WGR 0.0.12 (SDL3 + MediaPipe)\n"
              << "Usage: wgr [--camera N] [--width N] [--height N] [--fps N]\n"
              << "           [--hands 1|2] [--model PATH] [--headless] [--frames N]\n"
              << "           [--no-mirror] [--camera-only] [--stats]\n"
              << "           [--list-cameras] [--self-test] [--full-rate] [--raw]\n"
              << "           [--gestures] [--gesture-updates] [--window-control] [--gain N]\n";
}
} // namespace

int main(int argc, char** argv) {
    try {
        wgr::CameraConfig camera_config;
        bool mirror = true;
        bool headless = !WGR_PREVIEW;
        bool camera_only = false;
        bool self_test = false;
        bool stats = false;
        bool list_cameras = false;
        bool adaptive = true;
        bool smooth = true;
        bool gesture_log = false;
        bool gesture_updates = false;
        bool window_control = false;
        int frame_limit = 0;
        int max_hands = 1;
        int gain = 1600;
        std::string model = WGR_DEFAULT_MODEL;
        for (int i = 1; i < argc; ++i) {
            const std::string_view option = argv[i];
            if (option == "--help" || option == "-h") {
                usage();
                return 0;
            }
            if (option == "--no-mirror") {
                mirror = false;
                continue;
            }
            if (option == "--headless") {
                headless = true;
                continue;
            }
            if (option == "--camera-only") {
                camera_only = true;
                continue;
            }
            if (option == "--self-test") {
                self_test = true;
                continue;
            }
            if (option == "--full-rate") {
                adaptive = false;
                continue;
            }
            if (option == "--raw") {
                smooth = false;
                continue;
            }
            if (option == "--window-control") {
                window_control = true;
                continue;
            }
            if (option == "--gestures") {
                gesture_log = true;
                continue;
            }
            if (option == "--gesture-updates") {
                gesture_updates = true;
                gesture_log = true;
                continue;
            }
            if (option == "--stats") {
                stats = true;
                continue;
            }
            if (option == "--list-cameras") {
                list_cameras = true;
                continue;
            }
            if (option == "--model" || option == "--hand-model") {
                if (++i >= argc) {
                    throw std::invalid_argument("Missing model path");
                }
                model = argv[i];
                continue;
            }
            int* option_value = nullptr;
            int minimum = 1;
            int maximum = 8192;
            if (option == "--camera") {
                option_value = &camera_config.index;
                minimum = 0;
                maximum = 255;
            } else if (option == "--width") {
                option_value = &camera_config.width;
            } else if (option == "--height") {
                option_value = &camera_config.height;
            } else if (option == "--fps") {
                option_value = &camera_config.fps;
                maximum = 240;
            } else if (option == "--gain") {
                option_value = &gain;
                minimum = 100;
                maximum = 10000;
            } else if (option == "--frames") {
                option_value = &frame_limit;
                maximum = 1000000;
            } else if (option == "--hands") {
                option_value = &max_hands;
                maximum = 2;
            } else {
                throw std::invalid_argument("Unknown option: " + std::string(option));
            }
            if (++i >= argc) {
                throw std::invalid_argument("Missing value for " + std::string(option));
            }
            *option_value = parse_int(argv[i], minimum, maximum);
        }

        if (window_control && (camera_only || self_test || list_cameras || max_hands != 1)) {
            throw std::invalid_argument("Window control needs one-hand live recognition");
        }
        if (window_control) {
            headless = true;
        }
        if (list_cameras) {
            SdlSession session(false);
            wgr::Camera::list_devices();
            return 0;
        }
        if (camera_only && self_test) {
            throw std::invalid_argument("Conflicting modes");
        }
        std::unique_ptr<wgr::HandLandmarker> detector;
        if (!camera_only) {
            if (!std::filesystem::is_regular_file(model)) {
                throw std::runtime_error("Missing model: " + model +
                                         ". Run bash scripts/setup_mediapipe.sh");
            }
            detector = std::make_unique<wgr::HandLandmarker>(model, max_hands);
        }
        if (self_test) {
            // Exercise the packed and padded RGB paths without a camera or GUI.
            std::vector<std::uint8_t> blank(320 * 240 * 3, 0);
            std::vector<std::uint8_t> padded(964 * 240, 0);
            if (!detector->detect({blank.data(), 320, 240, 960}, 0).empty() ||
                !detector->detect({padded.data(), 320, 240, 964}, 33).empty()) {
                throw std::runtime_error("Unexpected hand in blank frame");
            }
            std::cout << "MediaPipe RGB smoke test passed\n";
            return 0;
        }

        auto backend = window_control ? wgr::make_hyprland_backend() : nullptr;
        std::unique_ptr<wgr::WindowControl> window_controller;
        if (backend) {
            gesture_log = true;
            std::cout
                << "Window control enabled (Hyprland). Show your palm to the camera to arm. Close your fist over the focused window to float and drag it. Open to release or turn the back of your fist toward the camera to stop. Ctrl+C to exit.\n";
        }
        SdlSession session(!headless);
        wgr::Camera camera(camera_config);
#if WGR_PREVIEW
        std::unique_ptr<wgr::Preview> preview;
#endif
        const auto start = Clock::now();
        auto interval_start = start;
        auto last_frame = start;
        std::int64_t last_timestamp = -1;
        int frames = 0;
        int total_frames = 0;
        int detections = 0;
        int total_detections = 0;
        wgr::TrackingRate tracking_rate(adaptive);
        wgr::LandmarkFilter preview_filter;
        wgr::GestureEngine gestures;
        const auto now_ms = [&] {
            return static_cast<std::int64_t>(
                std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now() - start).count());
        };
        const auto emit_gesture = [&](const wgr::GestureEvent& event) {
            if (window_controller) {
                window_controller->on_event(event);
            }
            if (!gesture_log || (event.phase == wgr::Phase::update && !gesture_updates)) {
                return;
            }
            std::cout << "Gesture: " << wgr::name(event.gesture) << ' ' << wgr::name(event.phase)
                      << " @ " << event.timestamp_ms << " ms";
            if (event.gesture == wgr::Gesture::grab) {
                std::cout << " | x=" << event.x << " y=" << event.y << " dx=" << event.dx
                          << " dy=" << event.dy << " facing=" << event.facing;
            }
            std::cout << '\n';
        };
        std::vector<wgr::Hand> hands;
        double inference_time_ms = 0.0;
        bool frame_format_known = false;

        for (;;) {
            SDL_Event event;
            while (SDL_PollEvent(&event)) {
                if (event.type == SDL_EVENT_QUIT || event.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED ||
                    (event.type == SDL_EVENT_KEY_DOWN &&
                     (event.key.key == SDLK_ESCAPE || event.key.key == SDLK_Q))) {
                    gestures.cancel(now_ms(), emit_gesture);
                    return 0;
                }
                if (event.type == SDL_EVENT_CAMERA_DEVICE_REMOVED &&
                    event.cdevice.which == camera.id()) {
                    gestures.cancel(now_ms(), emit_gesture);
                    throw std::runtime_error("Camera disconnected");
                }
            }
            if (camera.permission() < 0) {
                gestures.cancel(now_ms(), emit_gesture);
                throw std::runtime_error("Camera access denied");
            }
            if (!camera.read()) {
                gestures.tick(now_ms(), emit_gesture);
                if (Clock::now() - last_frame > std::chrono::seconds(10)) {
                    throw std::runtime_error(
                        "No usable camera frames for 10 seconds. Check camera access and format.");
                }
                SDL_Delay(3);
                continue;
            }
            const auto frame_time = Clock::now();
            last_frame = frame_time;
            const auto frame = camera.frame();
            if (!frame_format_known) {
                SDL_CameraSpec spec{};
                if (camera.format(spec)) {
                    std::cout << "Camera output: " << spec.width << 'x' << spec.height;
                    if (spec.framerate_denominator > 0) {
                        std::cout << " @ "
                                  << double(spec.framerate_numerator) / spec.framerate_denominator
                                  << " FPS";
                    }
                    std::cout << " (negotiated)\n";
                }
                std::cout << "Actual RGB frame: " << frame.width << 'x' << frame.height << '\n';
                if (backend) {
                    const float aspect = static_cast<float>(frame.width) / frame.height;
                    window_controller =
                        std::make_unique<wgr::WindowControl>(*backend, gain, mirror, smooth, aspect);
                }
                frame_format_known = true;
            }
            const auto timestamp = std::max(
                last_timestamp + 1,
                static_cast<std::int64_t>(
                    std::chrono::duration_cast<std::chrono::milliseconds>(frame_time - start).count()));
            last_timestamp = timestamp;
            if (detector && tracking_rate.due(timestamp)) {
                const auto inference_start = Clock::now();
                hands = detector->detect(frame, timestamp);
                inference_time_ms +=
                    std::chrono::duration<double, std::milli>(Clock::now() - inference_start).count();
                ++detections;
                ++total_detections;
                tracking_rate.observed(timestamp, !hands.empty());
                // Gesture classification uses fresh, unsmoothed geometry. Preview smoothing is
                // independent.
                gestures.observe(hands, static_cast<float>(frame.width) / frame.height, timestamp,
                                 emit_gesture);
                if (smooth && !headless) {
                    preview_filter.update(hands, timestamp);
                }
            }

#if WGR_PREVIEW
            if (!headless) {
                if (!preview) {
                    preview = std::make_unique<wgr::Preview>(frame.width, frame.height);
                }
                preview->draw(frame, hands, mirror);
            }
#endif
            ++frames;
            ++total_frames;
            const auto now = Clock::now();
            const auto elapsed = std::chrono::duration<double>(now - interval_start).count();
            if (elapsed >= 1.0) {
                if (stats) {
                    std::cout << std::fixed << std::setprecision(1)
                              << "Camera FPS: " << frames / elapsed
                              << " | Inference FPS: " << detections / elapsed
                              << " | Hands: " << hands.size()
                              << " | Conversion drops (total): " << camera.conversion_drops()
                              << " | Mean detection: "
                              << (detections ? inference_time_ms / detections : 0.0) << " ms\n";
                }
                interval_start = now;
                frames = 0;
                detections = 0;
                inference_time_ms = 0;
            }
            if (frame_limit > 0 && total_frames >= frame_limit) {
                gestures.cancel(now_ms(), emit_gesture);
                const double seconds = std::chrono::duration<double>(now - start).count();
                std::cout << "Processed " << total_frames << " frames | Average FPS: " << std::fixed
                          << std::setprecision(1) << total_frames / seconds
                          << " | Inference FPS: " << total_detections / seconds
                          << " | Inferences: " << total_detections << '\n';
                return 0;
            }
        }
    } catch (const std::exception& error) {
        std::cerr << "WGR: " << error.what() << '\n';
        return 1;
    }
}
