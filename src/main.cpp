#include <wgr/camera.hpp>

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
    std::cout << "WGR 0.0.1\n"
              << "Usage: wgr [--camera N] [--width N] [--height N] [--fps N] [--no-mirror]\n"
              << "Press Q or Escape to exit.\n";
}

} // namespace

int main(int argc, char** argv) {
    try {
        wgr::CameraConfig config;
        bool mirror = true;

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

        wgr::Camera camera(config);
        std::cout << "Camera reports " << camera.width() << 'x' << camera.height()
                  << " @ " << camera.fps() << " FPS\n";

        constexpr auto title = "WGR - Camera preview";
        cv::namedWindow(title, cv::WINDOW_AUTOSIZE);

        using Clock = std::chrono::steady_clock;
        auto interval_start = Clock::now();
        int frames = 0;
        double measured_fps = 0.0;
        cv::Mat frame;

        while (camera.read(frame)) {
            ++frames;
            const auto now = Clock::now();
            const auto elapsed = std::chrono::duration<double>(now - interval_start).count();
            if (elapsed >= 1.0) {
                measured_fps = frames / elapsed;
                frames = 0;
                interval_start = now;
            }

            if (mirror) {
                cv::flip(frame, frame, 1);
            }

            std::ostringstream label;
            label << frame.cols << 'x' << frame.rows << " | FPS: "
                  << std::fixed << std::setprecision(1) << measured_fps;
            cv::putText(frame, label.str(), {12, 28}, cv::FONT_HERSHEY_SIMPLEX,
                        0.65, {0, 255, 0}, 2, cv::LINE_AA);
            cv::imshow(title, frame);

            const int key = cv::waitKey(1);
            if (key == 27 || key == 'q' || key == 'Q') {
                cv::destroyAllWindows();
                return 0;
            }
            // Some HighGUI backends do not support window visibility queries.
            try {
                if (cv::getWindowProperty(title, cv::WND_PROP_VISIBLE) == 0.0) {
                    cv::destroyAllWindows();
                    return 0;
                }
            } catch (const cv::Exception&) {
                // Q and Escape remain available.
            }
        }

        std::cerr << "Camera stopped delivering frames.\n";
        cv::destroyAllWindows();
        return 1;
    } catch (const std::exception& error) {
        std::cerr << "WGR: " << error.what() << '\n';
        return 1;
    }
}
