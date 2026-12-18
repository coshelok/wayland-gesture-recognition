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
    const auto [end, error] = std::from_chars(value.data(), value.data()+value.size(), number);
    if (error != std::errc{} || end != value.data()+value.size()
        || number < minimum || number > maximum)
        throw std::invalid_argument("Invalid number: " + std::string(value));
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
}

int main(int argc, char** argv) {
    try {
        wgr::CameraConfig config;
        bool mirror = true, headless = !WGR_PREVIEW, camera_only = false;
        bool self_test = false, stats = false, list = false;
        bool adaptive = true, smooth = true;
        bool gesture_log = false, gesture_updates = false, window_control = false;
        int frame_limit = 0, max_hands = 1, gain = 1600;
        std::string model = WGR_DEFAULT_MODEL;
        for (int i=1; i<argc; ++i) {
            const std::string_view option = argv[i];
            if (option == "--help" || option == "-h") { usage(); return 0; }
            if (option == "--no-mirror") { mirror = false; continue; }
            if (option == "--headless") { headless = true; continue; }
            if (option == "--camera-only") { camera_only = true; continue; }
            if (option == "--self-test") { self_test = true; continue; }
            if (option == "--full-rate") { adaptive = false; continue; }
            if (option == "--raw") { smooth = false; continue; }
            if (option == "--window-control") { window_control = true; continue; }
            if (option == "--gestures") { gesture_log = true; continue; }
            if (option == "--gesture-updates") { gesture_log = gesture_updates = true; continue; }
            if (option == "--stats") { stats = true; continue; }
            if (option == "--list-cameras") { list = true; continue; }
            if (option == "--model" || option == "--hand-model") {
                if (++i >= argc) throw std::invalid_argument("Missing model path");
                model = argv[i]; continue;
            }
            int* target = nullptr;
            int minimum = 1, maximum = 8192;
            if (option == "--camera") { target = &config.index; minimum = 0; maximum = 255; }
            else if (option == "--width") target = &config.width;
            else if (option == "--height") target = &config.height;
            else if (option == "--fps") { target = &config.fps; maximum = 240; }
            else if (option == "--gain") { target = &gain; minimum = 100; maximum = 10000; }
            else if (option == "--frames") { target = &frame_limit; maximum = 1000000; }
            else if (option == "--hands") { target = &max_hands; maximum = 2; }
            else throw std::invalid_argument("Unknown option: " + std::string(option));
            if (++i >= argc) throw std::invalid_argument("Missing value for " + std::string(option));
            *target = parse_int(argv[i], minimum, maximum);
        }

        if (window_control && (camera_only || self_test || list || max_hands!=1))
            throw std::invalid_argument("Window control needs one-hand live recognition");
        if (window_control) headless = true;
        if (list) {
            SdlSession session(false);
            wgr::Camera::list_devices();
            return 0;
        }
        if (camera_only && self_test) throw std::invalid_argument("Conflicting modes");
        std::unique_ptr<wgr::HandLandmarker> detector;
        if (!camera_only) {
            if (!std::filesystem::is_regular_file(model))
                throw std::runtime_error("Missing model: " + model + ". Run bash scripts/setup_mediapipe.sh");
            detector = std::make_unique<wgr::HandLandmarker>(model, max_hands);
        }
        if (self_test) {
            // Exercise the packed and padded RGB paths without a camera or GUI.
            std::vector<std::uint8_t> blank(320*240*3, 0);
            std::vector<std::uint8_t> padded(964*240, 0);
            if (!detector->detect({blank.data(),320,240,960},0).empty() ||
                !detector->detect({padded.data(),320,240,964},33).empty())
                throw std::runtime_error("Unexpected hand in blank frame");
            std::cout << "MediaPipe RGB smoke test passed\n";
            return 0;
        }

        auto backend = window_control ? wgr::make_hyprland_backend() : nullptr;
        std::unique_ptr<wgr::WindowControl> control;
        if (backend) {
            gesture_log = true;
            std::cout << "Window control enabled (Hyprland, floating windows only). Show your palm to the camera to arm. Close your fist to move a focused floating window, open to release, or turn the back of your fist toward the camera to stop. Ctrl+C to exit.\n";
        }
        SdlSession session(!headless);
        wgr::Camera camera(config);
        std::cout << "Requested camera: " << config.width << 'x' << config.height
                  << " @ " << config.fps << " FPS\n";
#if WGR_PREVIEW
        std::unique_ptr<wgr::Preview> preview;
#endif
        const auto start = Clock::now();
        auto interval = start, last_frame = start;
        std::int64_t last_timestamp = -1;
        int frames = 0, total = 0, detections = 0, total_detections = 0;
        wgr::TrackingRate rate(adaptive);
        wgr::LandmarkFilter filter;
        wgr::GestureEngine gestures;
        const auto now_ms = [&] { return static_cast<std::int64_t>(std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now()-start).count()); };
        const auto emit = [&](const wgr::GestureEvent& e) {
            if (control) control->on_event(e);
            if (!gesture_log || (e.phase == wgr::Phase::update && !gesture_updates)) return;
            std::cout << "Gesture: " << wgr::name(e.gesture) << ' ' << wgr::name(e.phase)
                      << " @ " << e.timestamp_ms << " ms";
            if (e.gesture == wgr::Gesture::grab)
                std::cout << " | x=" << e.x << " y=" << e.y << " dx=" << e.dx << " dy=" << e.dy << " facing=" << e.facing;
            std::cout << '\n';
        };
        std::vector<wgr::Hand> hands;
        double sum_ms = 0.0;
        bool reported_format = false;

        for (;;) {
            SDL_Event event;
            while (SDL_PollEvent(&event)) {
                if (event.type == SDL_EVENT_QUIT || event.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED ||
                    (event.type == SDL_EVENT_KEY_DOWN &&
                     (event.key.key == SDLK_ESCAPE || event.key.key == SDLK_Q)))
                    { gestures.cancel(now_ms(),emit); return 0; }
                if (event.type == SDL_EVENT_CAMERA_DEVICE_REMOVED && event.cdevice.which == camera.id()) {
                    gestures.cancel(now_ms(),emit);
                    throw std::runtime_error("Camera disconnected");
                }
            }
            if (camera.permission() < 0) {
                gestures.cancel(now_ms(),emit);
                throw std::runtime_error("Camera access denied");
            }
            if (!camera.read()) {
                gestures.tick(now_ms(),emit);
                if (Clock::now()-last_frame > std::chrono::seconds(10))
                    throw std::runtime_error("No camera frames for 10 seconds. Check permissions/device.");
                SDL_Delay(3);
                continue;
            }
            const auto before = Clock::now();
            last_frame = before;
            const auto frame = camera.frame();
            if (!reported_format) {
                SDL_CameraSpec spec{};
                if (camera.format(spec)) {
                    std::cout << "Camera output: " << spec.width << 'x' << spec.height;
                    if (spec.framerate_denominator > 0)
                        std::cout << " @ " << double(spec.framerate_numerator)/spec.framerate_denominator << " FPS";
                    std::cout << " (negotiated)\n";
                }
                std::cout << "Actual RGB frame: " << frame.width << 'x' << frame.height << '\n';
                if (backend) {
                    const float aspect = static_cast<float>(frame.width) / frame.height;
                    control = std::make_unique<wgr::WindowControl>(*backend, gain, mirror, smooth, aspect);
                }
                reported_format = true;
            }
            const auto timestamp = std::max(last_timestamp + 1,
                static_cast<std::int64_t>(std::chrono::duration_cast<std::chrono::milliseconds>(before-start).count()));
            last_timestamp = timestamp;
            if (detector && rate.due(timestamp)) {
                const auto inference_start = Clock::now();
                hands = detector->detect(frame, timestamp);
                sum_ms += std::chrono::duration<double,std::milli>(Clock::now()-inference_start).count();
                ++detections; ++total_detections;
                rate.observed(timestamp, !hands.empty());
                // Gesture classification uses fresh, unsmoothed geometry. Preview smoothing is independent.
                gestures.observe(hands,static_cast<float>(frame.width)/frame.height,timestamp,emit);
                if (smooth && !headless) filter.update(hands, timestamp);
            }

#if WGR_PREVIEW
            if (!headless) {
                if (!preview) preview = std::make_unique<wgr::Preview>(frame.width, frame.height);
                preview->draw(frame, hands, mirror);
            }
#endif
            ++frames; ++total;
            const auto now = Clock::now();
            const auto elapsed = std::chrono::duration<double>(now-interval).count();
            if (elapsed >= 1.0) {
                if (stats) std::cout << std::fixed << std::setprecision(1)
                    << "Camera FPS: " << frames/elapsed << " | Inference FPS: " << detections/elapsed
                    << " | Hands: " << hands.size()
                    << " | Mean detection: " << (detections ? sum_ms/detections : 0.0) << " ms\n";
                interval = now;
                frames = 0; detections = 0; sum_ms = 0;
            }
            if (frame_limit > 0 && total >= frame_limit) {
                gestures.cancel(now_ms(),emit);
                const double seconds = std::chrono::duration<double>(now-start).count();
                std::cout << "Processed " << total << " frames | Average FPS: "
                          << std::fixed << std::setprecision(1) << total/seconds
                          << " | Inference FPS: " << total_detections/seconds
                          << " | Inferences: " << total_detections << '\n';
                return 0;
            }
        }
    } catch (const std::exception& error) {
        std::cerr << "WGR: " << error.what() << '\n';
        return 1;
    }
}
