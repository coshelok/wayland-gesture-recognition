#pragma once

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <iomanip>
#include <ostream>

namespace wgr {

class FrameStats {
    using Clock = std::chrono::steady_clock;

public:
    explicit FrameStats(Clock::time_point start) : start_(start), interval_start_(start) {}

    void record_frame() {
        ++interval_frames_;
        ++total_frames_;
    }

    // Adaptive tracking can skip inference on some camera frames.
    void record_inference(Clock::duration elapsed) {
        ++interval_inferences_;
        ++total_inferences_;
        inference_time_ms_ += std::chrono::duration<double, std::milli>(elapsed).count();
    }

    void record_control(Clock::duration elapsed) {
        control_time_ms_ += std::chrono::duration<double, std::milli>(elapsed).count();
    }

    std::int64_t total_frames() const { return total_frames_; }

    void print_if_due(std::ostream& out, Clock::time_point now, std::size_t hands,
                      std::uint64_t conversion_drops, bool window_control = false) {
        const double seconds = std::chrono::duration<double>(now - interval_start_).count();
        if (seconds < 1.0) {
            return;
        }

        double mean_ms = 0.0;
        if (interval_inferences_ > 0) {
            mean_ms = inference_time_ms_ / interval_inferences_;
        }
        out << std::fixed << std::setprecision(1) << "Camera FPS: " << interval_frames_ / seconds
            << " | Inference FPS: " << interval_inferences_ / seconds << " | Hands: " << hands
            << " | Conversion drops (total): " << conversion_drops << " | Mean detection: " << mean_ms
            << " ms";
        if (window_control) {
            // Some frames produce multiple events, others none. Count their total cost per frame.
            const double per_frame = interval_frames_ > 0 ? control_time_ms_ / interval_frames_ : 0.0;
            out << " | Control/frame: " << per_frame << " ms";
        }
        out << '\n';

        interval_start_ = now;
        interval_frames_ = 0;
        interval_inferences_ = 0;
        inference_time_ms_ = 0.0;
        control_time_ms_ = 0.0;
    }

    void print_summary(std::ostream& out, Clock::time_point now) const {
        const double seconds = std::chrono::duration<double>(now - start_).count();
        out << "Processed " << total_frames_ << " frames | Average FPS: " << std::fixed
            << std::setprecision(1) << total_frames_ / seconds
            << " | Inference FPS: " << total_inferences_ / seconds
            << " | Inferences: " << total_inferences_ << '\n';
    }

private:
    Clock::time_point start_;
    std::int64_t total_frames_ = 0;
    std::int64_t total_inferences_ = 0;

    Clock::time_point interval_start_;
    std::int64_t interval_frames_ = 0;
    std::int64_t interval_inferences_ = 0;
    double inference_time_ms_ = 0.0;
    double control_time_ms_ = 0.0;
};
} // namespace wgr
