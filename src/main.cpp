#include <wgr/camera.hpp>
#include <wgr/palm_detector.hpp>
#include <wgr/hand_pose.hpp>
#include <filesystem>
#include <memory>

#include <opencv2/highgui.hpp>
#include <opencv2/imgproc.hpp>

#include <charconv>
#include <chrono>
#include <exception>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <system_error>

namespace {

int parse_int(std::string_view value, int minimum, int maximum) {
    int number{};
    const auto [end, error] = std::from_chars(
        value.data(), value.data() + value.size(), number);
    if (error != std::errc{} || end != value.data() + value.size()
        || number < minimum || number > maximum) {
        throw std::invalid_argument("Invalid numeric value: " + std::string(value));
    }
    return number;
}

void usage() {
    std::cout << "WGR 0.0.3\n"
              << "Usage: wgr [--camera N] [--width N] [--height N] [--fps N] [--no-mirror] [--headless] [--frames N] [--model PATH] [--camera-only] [--palm-only] [--hand-model PATH]\n"
              << "Press Q or Escape to exit.\n";
}

} // namespace

int main(int argc, char** argv) {
    try {
        wgr::CameraConfig config;
        bool mirror = true;
        bool headless = false;
        int frame_limit = 0;
        bool camera_only = false;
        bool palm_only = false;
        std::string hand_model = "models/handpose_estimation_mediapipe_2023feb.onnx";
        std::string model = "models/palm_detection_mediapipe_2023feb.onnx";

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

            if (option == "--camera-only") {
                camera_only = true;
                continue;
            }
            if (option == "--palm-only") { palm_only = true; continue; }
            if (option == "--hand-model") {
                if (++i >= argc) throw std::invalid_argument("Missing hand model path");
                hand_model = argv[i];
                continue;
            }
            if (option == "--model") {
                if (++i >= argc) throw std::invalid_argument("Missing model path");
                model = argv[i];
                continue;
            }
            if (option == "--headless") {
                headless = true;
                continue;
            }

            int* target = nullptr;
            int minimum = 1;
            int maximum = 8192;
            if (option == "--camera") {
                target = &config.index;
                minimum = 0;
                maximum = 255;
            } else if (option == "--width") {
                target = &config.width;
            } else if (option == "--height") {
                target = &config.height;
            } else if (option == "--frames") {
                target = &frame_limit;
                maximum = 1000000;
            } else if (option == "--fps") {
                target = &config.fps;
                maximum = 240;
            } else {
                throw std::invalid_argument("Unknown option: " + std::string(option));
            }
            if (++i >= argc) {
                throw std::invalid_argument("Missing value for " + std::string(option));
            }
            *target = parse_int(argv[i], minimum, maximum);
        }

        std::unique_ptr<wgr::PalmDetector> detector;
        std::unique_ptr<wgr::HandPoseEstimator> estimator;
        if (!camera_only) {
            if (!std::filesystem::is_regular_file(model))
                throw std::runtime_error("Missing palm model: " + model + ". See models/README.md");
            detector = std::make_unique<wgr::PalmDetector>(model);
            if (!palm_only) {
                if (!std::filesystem::is_regular_file(hand_model))
                    throw std::runtime_error("Missing hand model: " + hand_model + ". See models/README.md");
                estimator = std::make_unique<wgr::HandPoseEstimator>(hand_model);
            }
        }
        wgr::Camera camera(config);
        std::cout << "Camera reports " << camera.width() << 'x' << camera.height()
                  << " @ " << camera.fps() << " FPS\n";

        constexpr auto title = "WGR - Camera preview";
        if (!headless) {
            cv::namedWindow(title, cv::WINDOW_AUTOSIZE);
        }

        using Clock = std::chrono::steady_clock;
        auto interval_start = Clock::now();
        int frames = 0;
        int total_frames = 0;
        double measured_fps = 0.0;
        cv::Mat frame;

        bool check_visibility = true;
        while (camera.read(frame)) {
            if (mirror) cv::flip(frame, frame, 1);
            const auto inference_start = Clock::now();
            const auto palms = detector ? detector->detect(frame) : std::vector<wgr::Palm>{};
            std::vector<wgr::HandPose> hands;
            if (estimator) {
                for (const auto& palm : palms) {
                    if (auto hand = estimator->estimate(frame, palm))
                        hands.push_back(*hand);
                }
            }
            const double inference_ms = std::chrono::duration<double, std::milli>(Clock::now() - inference_start).count();
            ++frames;
            ++total_frames;
            const auto now = Clock::now();
            const auto elapsed = std::chrono::duration<double>(now - interval_start).count();
            if (elapsed >= 1.0) {
                measured_fps = frames / elapsed;
                frames = 0;
                interval_start = now;
                if (headless) {
                    std::cout << "Captured " << total_frames << " frames | "
                              << measured_fps << " FPS | palms: " << palms.size()
                              << " | hands: " << hands.size() << " | detection: " << inference_ms << " ms\n";
                }
            }

            if (frame_limit > 0 && total_frames >= frame_limit) {
                std::cout << "Successfully captured " << total_frames << " frames\n";
                if (!headless) cv::destroyAllWindows();
                return 0;
            }
            if (headless) continue;

            for (const auto& palm : palms) {
                if (estimator) break;
                const cv::Rect2f visible = palm.box & cv::Rect2f(0, 0, frame.cols, frame.rows);
                if (!visible.empty()) cv::rectangle(frame, cv::Rect(visible), {0, 255, 0}, 2);
                for (const auto& point : palm.landmarks)
                    cv::circle(frame, point, 3, {0, 255, 255}, -1);
                if (!visible.empty()) cv::putText(frame, std::to_string(cvRound(palm.confidence * 100)) + "%",
                    cv::Point(cvRound(visible.x), cvRound(visible.y) + 18), cv::FONT_HERSHEY_SIMPLEX, 0.5, {0, 255, 0}, 1);
            }

            for (const auto& hand : hands) wgr::draw_hand(frame, hand);
            std::ostringstream label;
            label << frame.cols << 'x' << frame.rows << " | FPS: "
                  << std::fixed << std::setprecision(1) << measured_fps << " | Palms: " << palms.size() << " | Hands: " << hands.size() << " | " << inference_ms << " ms";
            cv::putText(frame, label.str(), {12, 28}, cv::FONT_HERSHEY_SIMPLEX,
                        0.65, {0, 255, 0}, 2, cv::LINE_AA);
            cv::imshow(title, frame);

            const int key = cv::waitKey(1);
            if (key == 27 || key == 'q' || key == 'Q') {
                cv::destroyAllWindows();
                return 0;
            }
            // Some HighGUI backends do not support window visibility queries.
            if (check_visibility) try {
                const double visible = cv::getWindowProperty(title, cv::WND_PROP_VISIBLE);
                if (visible < 0.0) check_visibility = false;
                if (visible == 0.0) {
                    cv::destroyAllWindows();
                    return 0;
                }
            } catch (const cv::Exception&) {
                check_visibility = false; // Q and Escape remain available.
            }
        }

        std::cerr << "Camera stopped delivering frames.\n";
        if (!headless) cv::destroyAllWindows();
        return 1;
    } catch (const std::exception& error) {
        std::cerr << "WGR: " << error.what() << '\n';
        return 1;
    }
}
