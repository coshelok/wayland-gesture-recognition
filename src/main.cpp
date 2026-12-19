#include <wgr/camera.hpp>
#include <wgr/fixed_fps.hpp>
#include <wgr/frame_stats.hpp>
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
#include <cstdint>
#include <filesystem>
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

void run_self_test(wgr::HandLandmarker& detector) {
    // Exercise the packed and padded RGB paths without a camera or GUI.
    std::vector<std::uint8_t> blank(320 * 240 * 3, 0);
    std::vector<std::uint8_t> padded(964 * 240, 0);
    if (!detector.detect({blank.data(), 320, 240, 960}, 0).empty() ||
        !detector.detect({padded.data(), 320, 240, 964}, 33).empty()) {
        throw std::runtime_error("Unexpected hand in blank frame");
    }
    std::cout << "MediaPipe RGB smoke test passed\n";
}

void print_camera_format(const wgr::Camera& camera, const wgr::RgbFrame& frame) {
    SDL_CameraSpec spec{};
    if (camera.format(spec)) {
        std::cout << "Camera output: " << spec.width << 'x' << spec.height;
        if (spec.framerate_denominator > 0) {
            std::cout << " @ " << double(spec.framerate_numerator) / spec.framerate_denominator
                      << " FPS";
        }
        std::cout << " (negotiated)\n";
    }
    std::cout << "Actual RGB frame: " << frame.width << 'x' << frame.height << '\n';
}

void log_gesture(const wgr::GestureEvent& event, const wgr::Settings& settings) {
    if (!settings.gesture_log || (event.phase == wgr::Phase::update && !settings.gesture_updates)) {
        return;
    }
    std::cout << "Gesture: " << wgr::name(event.gesture) << ' ' << wgr::name(event.phase) << " @ "
              << event.timestamp_ms << " ms";
    if (event.gesture == wgr::Gesture::grab) {
        std::cout << " | x=" << event.x << " y=" << event.y << " dx=" << event.dx << " dy=" << event.dy
                  << " facing=" << event.facing;
    }
    std::cout << '\n';
}

bool quit_requested(const SDL_Event& event) {
    if (event.type == SDL_EVENT_KEY_DOWN) {
        return event.key.key == SDLK_ESCAPE || event.key.key == SDLK_Q;
    }
    return event.type == SDL_EVENT_QUIT || event.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED;
}

std::int64_t elapsed_ms(Clock::time_point start, Clock::time_point end = Clock::now()) {
    return std::chrono::duration_cast<std::chrono::milliseconds>(end - start).count();
}

// In camera-only mode the detector is null and frames skip hand recognition.
void run_camera(const wgr::Settings& settings, wgr::HandLandmarker* detector) {
    auto backend = settings.window_control ? wgr::make_hyprland_backend() : nullptr;
    std::unique_ptr<wgr::WindowControl> window_controller;
    if (backend) {
        std::cout
            << "Window control enabled (Hyprland). Show your palm to the camera to arm. "
            << "Close your fist over the focused window to float and drag it. "
            << "Open to release or turn the back of your fist toward the camera to stop. Ctrl+C to exit.\n";
    }
    SdlSession session(!settings.headless);
    wgr::Camera camera(settings.camera);
    // Restore the camera control before SDL closes the device.
    wgr::FixedFps fixed_fps;
    if (settings.fixed_fps) {
        fixed_fps.enable(camera.id());
    }
#if WGR_PREVIEW
    std::unique_ptr<wgr::Preview> preview;
#endif
    const auto start = Clock::now();
    wgr::FrameStats stats(start);
    auto last_frame = start;
    std::int64_t last_timestamp = -1;
    wgr::TrackingRate tracking_rate(settings.adaptive);
    wgr::LandmarkFilter preview_filter;
    wgr::GestureEngine gestures;
    std::vector<wgr::Hand> hands;
    bool frame_format_known = false;

    const auto emit_gesture = [&window_controller, &settings, &stats](const wgr::GestureEvent& event) {
        if (window_controller) {
            const auto control_start = Clock::now();
            window_controller->on_event(event);
            stats.record_control(Clock::now() - control_start);
        }
        log_gesture(event, settings);
    };

    for (;;) {
        SDL_Event event;
        while (SDL_PollEvent(&event)) {
            if (quit_requested(event)) {
                gestures.cancel(elapsed_ms(start), emit_gesture);
                return;
            }
            if (event.type == SDL_EVENT_CAMERA_DEVICE_REMOVED && event.cdevice.which == camera.id()) {
                gestures.cancel(elapsed_ms(start), emit_gesture);
                throw std::runtime_error("Camera disconnected");
            }
        }
        if (camera.permission() < 0) {
            gestures.cancel(elapsed_ms(start), emit_gesture);
            throw std::runtime_error("Camera access denied");
        }
        const auto read_start = Clock::now();
        const auto frame = camera.read();
        if (!frame.pixels) {
            gestures.tick(elapsed_ms(start), emit_gesture);
            if (Clock::now() - last_frame > std::chrono::seconds(10)) {
                throw std::runtime_error(
                    "No usable camera frames for 10 seconds. Check camera access and format.");
            }
            const auto wait_start = Clock::now();
            SDL_Delay(3);
            stats.record_wait(Clock::now() - wait_start);
            continue;
        }

        const auto frame_time = Clock::now();
        last_frame = frame_time;
        const float aspect = static_cast<float>(frame.width) / frame.height;
        if (!frame_format_known) {
            print_camera_format(camera, frame);
            if (backend) {
                window_controller = std::make_unique<wgr::WindowControl>(
                    *backend, settings.gain, settings.mirror, settings.smooth, aspect);
            }
            frame_format_known = true;
        }

        // MediaPipe requires a strictly increasing timestamp, even within one millisecond.
        const auto timestamp = std::max(last_timestamp + 1, elapsed_ms(start, frame_time));
        last_timestamp = timestamp;
        if (detector && tracking_rate.due(timestamp)) {
            const auto inference_start = Clock::now();
            hands = detector->detect(frame, timestamp);
            stats.record_inference(Clock::now() - inference_start);
            tracking_rate.observed(timestamp, !hands.empty());
            // Classify raw landmarks before smoothing them for the preview.
            gestures.observe(hands, aspect, timestamp, emit_gesture);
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
        stats.record_frame(frame_time - read_start);
        const auto now = Clock::now();
        if (settings.stats) {
            stats.print_if_due(std::cout, now, hands.size(), camera.conversion_drops(),
                               camera.skipped_frames(), settings.window_control);
        }
        if (settings.frame_limit > 0 && stats.total_frames() >= settings.frame_limit) {
            gestures.cancel(elapsed_ms(start), emit_gesture);
            stats.print_summary(std::cout, now);
            return;
        }
    }
}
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
        if (settings.camera_only) {
            run_camera(settings, nullptr);
            return 0;
        }

        if (!std::filesystem::is_regular_file(settings.model)) {
            throw std::runtime_error("Missing model: " + settings.model +
                                     ". Run bash scripts/setup_mediapipe.sh");
        }
        wgr::HandLandmarker detector(settings.model, settings.max_hands);
        if (settings.self_test) {
            run_self_test(detector);
        } else {
            run_camera(settings, &detector);
        }
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "WGR: " << error.what() << '\n';
        return 1;
    }
}
