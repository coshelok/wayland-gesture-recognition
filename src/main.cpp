#include <wgr/camera.hpp>
#include <wgr/settings.hpp>
#include <wgr/hand_landmarker.hpp>
#include <wgr/tracking.hpp>
#include <wgr/gestures.hpp>
#include <wgr/window_control.hpp>
#if WGR_PREVIEW
#include <wgr/preview.hpp>
#endif
#include <algorithm>
#include <chrono>
#include <filesystem>
#include <iomanip>
#include <iostream>
#include <memory>
#include <stdexcept>
#include <string>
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
} // namespace

int main(int argc, char** argv) {
    try {
        const auto settings = wgr::parse_arguments(argc, argv);
        if (settings.show_help) {
            wgr::print_usage();
            return 0;
        }
        if (settings.list_cameras) {
            SdlSession session(false);
            wgr::Camera::list_devices();
            return 0;
        }
        std::unique_ptr<wgr::HandLandmarker> detector;
        if (!settings.camera_only) {
            if (!std::filesystem::is_regular_file(settings.model)) {
                throw std::runtime_error("Missing model: " + settings.model +
                                         ". Run bash scripts/setup_mediapipe.sh");
            }
            detector = std::make_unique<wgr::HandLandmarker>(settings.model, settings.max_hands);
        }
        if (settings.self_test) {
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

        auto backend = settings.window_control ? wgr::make_hyprland_backend() : nullptr;
        std::unique_ptr<wgr::WindowControl> window_controller;
        if (backend) {
            std::cout
                << "Window control enabled (Hyprland). Show your palm to the camera to arm. Close your fist over the focused window to float and drag it. Open to release or turn the back of your fist toward the camera to stop. Ctrl+C to exit.\n";
        }
        SdlSession session(!settings.headless);
        wgr::Camera camera(settings.camera);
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
        wgr::TrackingRate tracking_rate(settings.adaptive);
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
            if (!settings.gesture_log ||
                (event.phase == wgr::Phase::update && !settings.gesture_updates)) {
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
                    window_controller = std::make_unique<wgr::WindowControl>(
                        *backend, settings.gain, settings.mirror, settings.smooth, aspect);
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
                if (settings.smooth && !settings.headless) {
                    preview_filter.update(hands, timestamp);
                }
            }

#if WGR_PREVIEW
            if (!settings.headless) {
                if (!preview) {
                    preview = std::make_unique<wgr::Preview>(frame.width, frame.height);
                }
                preview->draw(frame, hands, settings.mirror);
            }
#endif
            ++frames;
            ++total_frames;
            const auto now = Clock::now();
            const auto elapsed = std::chrono::duration<double>(now - interval_start).count();
            if (elapsed >= 1.0) {
                if (settings.stats) {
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
            if (settings.frame_limit > 0 && total_frames >= settings.frame_limit) {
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
