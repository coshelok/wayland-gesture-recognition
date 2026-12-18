#include <wgr/frame_stats.hpp>
#include <chrono>
#include <iostream>
#include <sstream>

int main() {
    using namespace std::chrono_literals;
    const std::chrono::steady_clock::time_point start{};
    wgr::FrameStats stats(start);
    std::ostringstream output;

    stats.record_inference(2ms);
    stats.record_frame();
    stats.print_if_due(output, start + 999ms, 1, 0);
    if (!output.str().empty()) {
        std::cerr << "Reported statistics before one second elapsed\n";
        return 1;
    }

    stats.record_frame();
    stats.record_inference(5ms);
    stats.record_control(10ms);
    stats.record_control(8ms);
    stats.record_frame();
    stats.print_if_due(output, start + 1s, 1, 2, true);

    // The next interval has no inference. The summary still covers both intervals.
    stats.record_frame();
    stats.print_if_due(output, start + 3s, 0, 3, true);
    stats.print_summary(output, start + 3s);

    const char* expected =
        "Camera FPS: 3.0 | Inference FPS: 2.0 | Hands: 1 | Conversion drops (total): 2"
        " | Mean detection: 3.5 ms | Control/frame: 6.0 ms\n"
        "Camera FPS: 0.5 | Inference FPS: 0.0 | Hands: 0 | Conversion drops (total): 3"
        " | Mean detection: 0.0 ms | Control/frame: 0.0 ms\n"
        "Processed 4 frames | Average FPS: 1.3 | Inference FPS: 0.7 | Inferences: 2\n";
    if (stats.total_frames() != 4 || output.str() != expected) {
        std::cerr << "Unexpected frame statistics\n" << output.str();
        return 1;
    }
}
