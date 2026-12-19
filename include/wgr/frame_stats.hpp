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

    void record_frame(Clock::duration read_time) {
        ++interval_frames_;
        ++total_frames_;
        read_time_ += read_time;
    }

    // Several polls may find no frame before the camera delivers one.
    void record_wait(Clock::duration elapsed) { wait_time_ += elapsed; }

    // Adaptive tracking can skip inference on some camera frames.
    void record_inference(Clock::duration elapsed) {
        ++interval_inferences_;
        ++total_inferences_;
        inference_time_ += elapsed;
    }

    void record_control(Clock::duration elapsed) { control_time_ += elapsed; }

    std::int64_t total_frames() const { return total_frames_; }

    void print_if_due(std::ostream& out, Clock::time_point now, std::size_t hands,
                      std::uint64_t conversion_drops, std::uint64_t skipped_frames,
                      bool window_control = false) {
        const double seconds = std::chrono::duration<double>(now - interval_start_).count();
        if (seconds < 1.0) {
            return;
        }

        out << std::fixed << std::setprecision(1) << "Camera FPS: " << interval_frames_ / seconds
            << " | Inference FPS: " << interval_inferences_ / seconds << " | Hands: " << hands
            << " | Conversion drops (total): " << conversion_drops
            << " | Skipped (total): " << skipped_frames
            << " | Wait/frame: " << mean_ms(wait_time_, interval_frames_) << " ms"
            << " | Read/frame: " << mean_ms(read_time_, interval_frames_) << " ms"
            << " | Mean detection: " << mean_ms(inference_time_, interval_inferences_) << " ms";
        if (window_control) {
            // Some frames produce multiple events, others none. Count their total cost per frame.
            out << " | Control/frame: " << mean_ms(control_time_, interval_frames_) << " ms";
        }
        out << '\n';

        interval_start_ = now;
        interval_frames_ = 0;
        interval_inferences_ = 0;
        read_time_ = {};
        wait_time_ = {};
        inference_time_ = {};
        control_time_ = {};
    }

    void print_summary(std::ostream& out, Clock::time_point now) const {
        const double seconds = std::chrono::duration<double>(now - start_).count();
        out << "Processed " << total_frames_ << " frames | Average FPS: " << std::fixed
            << std::setprecision(1) << total_frames_ / seconds
            << " | Inference FPS: " << total_inferences_ / seconds
            << " | Inferences: " << total_inferences_ << '\n';
    }

private:
    static double mean_ms(Clock::duration total, std::int64_t count) {
        const double milliseconds = std::chrono::duration<double, std::milli>(total).count();
        return count > 0 ? milliseconds / count : 0.0;
    }

    Clock::time_point start_;
    std::int64_t total_frames_ = 0;
    std::int64_t total_inferences_ = 0;

    Clock::time_point interval_start_;
    std::int64_t interval_frames_ = 0;
    std::int64_t interval_inferences_ = 0;
    Clock::duration read_time_{};
    Clock::duration wait_time_{};
    Clock::duration inference_time_{};
    Clock::duration control_time_{};
};
} // namespace wgr
