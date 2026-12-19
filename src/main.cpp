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
#include <optional>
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
    std::cout << "Gesture: " << wgr::gesture_label(event) << " @ " << event.timestamp_ms << " ms";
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

// One loop owns the state shared between successive frames.
class CameraLoop {
public:
    CameraLoop(const wgr::Settings& settings, wgr::Camera& camera, wgr::HandLandmarker* detector,
               wgr::WindowBackend* backend)
        : settings_(settings), camera_(camera), detector_(detector), backend_(backend),
          tracking_rate_(settings.adaptive),
          gestures_([this](const wgr::GestureEvent& event) { handle_gesture(event); }) {}

    // The gesture handler refers to this loop, so its address must stay fixed.
    CameraLoop(const CameraLoop&) = delete;
    CameraLoop& operator=(const CameraLoop&) = delete;

    void run() {
        while (poll_events()) {
            const auto read_start = Clock::now();
            const auto frame = camera_.read();
            if (!frame.pixels) {
                gestures_.tick(elapsed_ms(start_));
                wait_for_frame();
                continue;
            }

            last_frame_ = Clock::now();
            const float aspect = static_cast<float>(frame.width) / frame.height;
            if (stats_.total_frames() == 0) {
                setup_first_frame(frame, aspect);
            }

            recognize_hands(frame, aspect);
#if WGR_PREVIEW
            draw_preview(frame);
#endif

            stats_.record_frame(last_frame_ - read_start);
            const auto now = Clock::now();
            if (settings_.stats) {
                stats_.print_if_due(std::cout, now, hands_.size(), camera_.conversion_drops(),
                                    camera_.skipped_frames(), settings_.window_control);
            }
            if (settings_.frame_limit > 0 && stats_.total_frames() >= settings_.frame_limit) {
                gestures_.cancel(elapsed_ms(start_));
                stats_.print_summary(std::cout, now);
                return;
            }
        }
    }

private:
    bool poll_events() {
        SDL_Event event;
        while (SDL_PollEvent(&event)) {
            if (quit_requested(event)) {
                gestures_.cancel(elapsed_ms(start_));
                return false;
            }
            if (event.type == SDL_EVENT_CAMERA_DEVICE_REMOVED && event.cdevice.which == camera_.id()) {
                gestures_.cancel(elapsed_ms(start_));
                throw std::runtime_error("Camera disconnected");
            }
        }
        if (camera_.permission() < 0) {
            gestures_.cancel(elapsed_ms(start_));
            throw std::runtime_error("Camera access denied");
        }
        return true;
    }

    void wait_for_frame() {
        if (Clock::now() - last_frame_ > std::chrono::seconds(10)) {
            throw std::runtime_error(
                "No usable camera frames for 10 seconds. Check camera access and format.");
        }
        const auto wait_start = Clock::now();
        SDL_Delay(3);
        stats_.record_wait(Clock::now() - wait_start);
    }

    void setup_first_frame(const wgr::RgbFrame& frame, float aspect) {
        print_camera_format(camera_, frame);
        if (backend_) {
            window_controller_.emplace(*backend_, settings_.gain, settings_.mirror, settings_.smooth,
                                       aspect);
        }
    }

    void recognize_hands(const wgr::RgbFrame& frame, float aspect) {
        // MediaPipe requires a strictly increasing timestamp, even within one millisecond.
        timestamp_ = std::max(timestamp_ + 1, elapsed_ms(start_, last_frame_));
        if (!detector_ || !tracking_rate_.due(timestamp_)) {
            return;
        }

        const auto inference_start = Clock::now();
        hands_ = detector_->detect(frame, timestamp_);
        stats_.record_inference(Clock::now() - inference_start);
        tracking_rate_.observed(timestamp_, !hands_.empty());

        // Classify raw landmarks before smoothing them for the preview.
        gestures_.observe(hands_, aspect, timestamp_);
        if (settings_.smooth && !settings_.headless) {
            preview_filter_.update(hands_, timestamp_);
        }
    }

    void handle_gesture(const wgr::GestureEvent& event) {
        if (window_controller_) {
            const auto control_start = Clock::now();
            window_controller_->on_event(event);
            stats_.record_control(Clock::now() - control_start);
        }
        log_gesture(event, settings_);
    }

#if WGR_PREVIEW
    void draw_preview(const wgr::RgbFrame& frame) {
        if (settings_.headless) {
            return;
        }
        if (!preview_) {
            preview_.emplace(frame.width, frame.height);
        }
        preview_->draw(frame, hands_, settings_.mirror);
    }
#endif

    const wgr::Settings& settings_;
    wgr::Camera& camera_;
    wgr::HandLandmarker* detector_; // Null in camera-only mode.
    wgr::WindowBackend* backend_;   // Null unless window control is enabled.
    // Both objects need the actual frame dimensions, which are unknown at startup.
    std::optional<wgr::WindowControl> window_controller_;
#if WGR_PREVIEW
    std::optional<wgr::Preview> preview_;
#endif
    const Clock::time_point start_ = Clock::now();
    Clock::time_point last_frame_ = start_;
    std::int64_t timestamp_ = -1;
    wgr::FrameStats stats_{start_};
    wgr::TrackingRate tracking_rate_;
    wgr::LandmarkFilter preview_filter_;
    wgr::GestureEngine gestures_;
    std::vector<wgr::Hand> hands_;
};

void run_camera(const wgr::Settings& settings, wgr::HandLandmarker* detector) {
    auto backend = settings.window_control ? wgr::make_hyprland_backend() : nullptr;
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

    CameraLoop loop(settings, camera, detector, backend.get());
    loop.run();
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
