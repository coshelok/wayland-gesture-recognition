#include <wgr/camera.hpp>
#include <wgr/hand_landmarker.hpp>
#include <opencv2/imgproc.hpp>
#if WGR_PREVIEW
#include <opencv2/highgui.hpp>
#endif

#include <algorithm>
#include <charconv>
#include <chrono>
#include <filesystem>
#include <iomanip>
#include <iostream>
#include <memory>
#include <sstream>
#include <stdexcept>
#include <string_view>
#include <system_error>

namespace {
int parse_int(std::string_view value, int minimum, int maximum) {
    int number{};
    const auto [end, error] = std::from_chars(value.data(), value.data()+value.size(), number);
    if (error != std::errc{} || end != value.data()+value.size()
        || number < minimum || number > maximum)
        throw std::invalid_argument("Invalid number: " + std::string(value));
    return number;
}

void usage() {
    std::cout << "WGR 0.0.4 (MediaPipe)\n"
              << "Usage: wgr [--camera N] [--width N] [--height N] [--fps N]\n"
              << "           [--hands 1|2] [--model PATH] [--headless] [--frames N]\n"
              << "           [--no-mirror] [--camera-only] [--self-test]\n";
}

#if WGR_PREVIEW
void draw_hand(cv::Mat& frame, const wgr::Hand& hand, bool mirror) {
    constexpr int edges[][2] = {
        {0,1},{1,2},{2,3},{3,4},{0,5},{5,6},{6,7},{7,8},
        {5,9},{9,10},{10,11},{11,12},{9,13},{13,14},{14,15},{15,16},
        {13,17},{17,18},{18,19},{19,20},{0,17}
    };
    const auto point = [&](int i) {
        const auto& p = hand.landmarks[i];
        const float x = mirror ? 1.0f - p.x : p.x;
        return cv::Point(cvRound(x * (frame.cols-1)), cvRound(p.y * (frame.rows-1)));
    };
    for (const auto& edge : edges)
        cv::line(frame, point(edge[0]), point(edge[1]), {0,220,0}, 2, cv::LINE_AA);
    for (int i=0; i<21; ++i)
        cv::circle(frame, point(i), 3, {0,255,255}, -1, cv::LINE_AA);
    if (!hand.handedness.empty())
        cv::putText(frame, hand.handedness, point(0), cv::FONT_HERSHEY_SIMPLEX,
                    0.5, {0,220,0}, 1);
}
#endif
}

int main(int argc, char** argv) {
    try {
        wgr::CameraConfig config;
        bool mirror = true, headless = !WGR_PREVIEW, camera_only = false, self_test = false;
        int frame_limit = 0, max_hands = 1;
        std::string model = WGR_DEFAULT_MODEL;
        for (int i=1; i<argc; ++i) {
            const std::string_view option = argv[i];
            if (option == "--help" || option == "-h") { usage(); return 0; }
            if (option == "--no-mirror") { mirror = false; continue; }
            if (option == "--headless") { headless = true; continue; }
            if (option == "--camera-only") { camera_only = true; continue; }
            if (option == "--self-test") { self_test = true; continue; }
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
            else if (option == "--frames") { target = &frame_limit; maximum = 1000000; }
            else if (option == "--hands") { target = &max_hands; maximum = 2; }
            else throw std::invalid_argument("Unknown option: " + std::string(option));
            if (++i >= argc) throw std::invalid_argument("Missing value for " + std::string(option));
            *target = parse_int(argv[i], minimum, maximum);
        }
        if (camera_only && self_test) throw std::invalid_argument("Conflicting modes");
        std::unique_ptr<wgr::HandLandmarker> detector;
        if (!camera_only) {
            if (!std::filesystem::is_regular_file(model))
                throw std::runtime_error("Missing model: " + model + ". Run bash scripts/setup_mediapipe.sh");
            detector = std::make_unique<wgr::HandLandmarker>(model, max_hands);
        }
        if (self_test) {
            cv::Mat blank(240,320,CV_8UC3,cv::Scalar(0,0,0));
            const auto a = detector->detect(blank,0);
            const auto b = detector->detect(blank,33);
            if (!a.empty() || !b.empty()) throw std::runtime_error("Unexpected hand in blank frame");
            std::cout << "MediaPipe smoke test passed (two blank frames)\n";
            return 0;
        }

        wgr::Camera camera(config);
        std::cout << "Camera reports " << camera.width() << 'x' << camera.height()
                  << " @ " << camera.fps() << " FPS\n";
#if WGR_PREVIEW
        constexpr auto title = "WGR - MediaPipe";
        if (!headless) cv::namedWindow(title, cv::WINDOW_AUTOSIZE);
        bool check_visibility = true;
#endif
        using Clock = std::chrono::steady_clock;
        const auto start = Clock::now();
        auto interval = start;
        std::int64_t last_timestamp = -1;
        int frames = 0, total = 0;
        double fps = 0.0, sum_ms = 0.0, mean_ms = 0.0;
        cv::Mat frame;
        while (camera.read(frame)) {
            const auto before = Clock::now();
            const auto timestamp = std::max(last_timestamp + 1,
                static_cast<std::int64_t>(std::chrono::duration_cast<std::chrono::milliseconds>(before-start).count()));
            last_timestamp = timestamp;
            const auto hands = detector ? detector->detect(frame, timestamp) : std::vector<wgr::Hand>{};
            sum_ms += std::chrono::duration<double,std::milli>(Clock::now()-before).count();
            ++frames; ++total;
            const auto now = Clock::now();
            const double elapsed = std::chrono::duration<double>(now-interval).count();
            if (elapsed >= 1.0) {
                fps = frames / elapsed;
                mean_ms = sum_ms / frames;
                if (headless) std::cout << "Frames: " << total << " | Hands: " << hands.size()
                    << " | FPS: " << fps << " | mean detection: " << mean_ms << " ms\n";
                frames = 0; sum_ms = 0; interval = now;
            }
            if (frame_limit > 0 && total >= frame_limit) {
                std::cout << "Processed " << total << " frames\n";
                break;
            }
#if WGR_PREVIEW
            if (!headless) {
                if (mirror) cv::flip(frame, frame, 1);
                for (const auto& hand : hands) draw_hand(frame, hand, mirror);
                std::ostringstream label;
                label << std::fixed << std::setprecision(1) << fps << " FPS | Hands: "
                      << hands.size() << " | " << mean_ms << " ms";
                cv::putText(frame, label.str(), {12,28}, cv::FONT_HERSHEY_SIMPLEX, 0.65,
                            {0,255,0}, 2, cv::LINE_AA);
                cv::imshow(title, frame);
                const int key = cv::waitKey(1);
                if (key == 27 || key == 'q' || key == 'Q') break;
                if (check_visibility) {
                    try {
                        const double visible = cv::getWindowProperty(title, cv::WND_PROP_VISIBLE);
                        if (visible < 0.0) check_visibility = false;
                        else if (visible == 0.0) break;
                    } catch (const cv::Exception&) { check_visibility = false; }
                }
            }
#endif
            continue;
        }
#if WGR_PREVIEW
        if (!headless) cv::destroyAllWindows();
#endif
        if (frame.empty() || total == 0) {
            std::cerr << "Camera stopped delivering frames\n";
            return 1;
        }
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "WGR: " << error.what() << '\n';
        return 1;
    }
}
