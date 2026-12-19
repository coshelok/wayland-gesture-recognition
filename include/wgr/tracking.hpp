#pragma once

#include <wgr/hand_landmarker.hpp>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <limits>
#include <vector>

namespace wgr {

// No-hand search at about 10 Hz; full camera rate while tracking.
class TrackingRate {
public:
    explicit TrackingRate(bool adaptive = true) : adaptive_(adaptive) {}

    bool due(std::int64_t timestamp_ms) const {
        return !adaptive_ || !started_ || timestamp_ms <= active_until_ || timestamp_ms >= next_search_;
    }

    void observed(std::int64_t timestamp_ms, bool present) {
        started_ = true;
        if (present) {
            active_until_ = timestamp_ms + active_grace_ms;
        }
        next_search_ = timestamp_ms + idle_interval_ms;
    }

private:
    // Keep full-rate detection briefly after the last visible hand.
    static constexpr int active_grace_ms = 400;
    static constexpr int idle_interval_ms = 100;

    bool adaptive_;
    bool started_ = false;
    std::int64_t active_until_ = -1;
    std::int64_t next_search_ = 0;
};

inline float motion_alpha(float distance, float elapsed_seconds) {
    constexpr float base_cutoff_hz = 2.0f;
    constexpr float speed_gain = 12.0f;
    constexpr float two_pi = 6.2831853f;
    // Faster motion increases the cutoff, reducing smoothing and lag.
    const float cutoff = base_cutoff_hz + speed_gain * distance / elapsed_seconds;
    return 1.0f - std::exp(-two_pi * cutoff * elapsed_seconds);
}

// Smooth image landmarks for the preview. Keep world coordinates unchanged.
class LandmarkFilter {
public:
    void update(std::vector<Hand>& hands, std::int64_t timestamp_ms) {
        const auto elapsed_ms = timestamp_ms - last_sample_ms_;
        if (elapsed_ms <= 0 || elapsed_ms > history_timeout_ms) {
            previous_count_ = 0;
        }

        const auto hand_count = std::min(hands.size(), previous_.size());
        const auto matches = match_hands(hands);
        const float elapsed_seconds = std::max(min_elapsed_seconds, elapsed_ms / 1000.0f);
        for (std::size_t i = 0; i < hand_count; ++i) {
            const int previous_index = matches[i];
            if (previous_index != new_hand) {
                smooth_hand(hands[i], previous_[previous_index], elapsed_seconds);
            }
        }

        // Hands can swap order. Keep both previous hands until smoothing is complete.
        for (std::size_t i = 0; i < hand_count; ++i) {
            previous_[i] = hands[i];
        }
        previous_count_ = static_cast<int>(hand_count);
        last_sample_ms_ = timestamp_ms;
    }

private:
    static constexpr int history_timeout_ms = 200;
    static constexpr float min_elapsed_seconds = 0.001f;
    static constexpr float max_wrist_distance = 0.25f;
    static constexpr float reliable_label_score = 0.8f;
    static constexpr int new_hand = -1;
    static constexpr float new_hand_cost = 0.30f;

    int closest_wrist(const Hand& hand) const {
        int best_index = new_hand;
        float best_cost = new_hand_cost;
        for (int i = 0; i < previous_count_; ++i) {
            const float cost = match_cost(hand, i);
            if (cost < best_cost) {
                best_cost = cost;
                best_index = i;
            }
        }
        return best_index;
    }

    // Each current hand can be new or match either wrist from the previous frame.
    std::array<int, 2> match_hands(const std::vector<Hand>& hands) const {
        if (hands.empty() || previous_count_ == 0) {
            return {new_hand, new_hand};
        }
        if (hands.size() == 1) {
            return {closest_wrist(hands[0]), new_hand};
        }

        // Choose both matches together. On ties, keep the first pair we tried.
        std::array<int, 2> best_matches{new_hand, new_hand};
        float best_cost = std::numeric_limits<float>::infinity();
        for (int first = new_hand; first < previous_count_; ++first) {
            const float first_cost = match_cost(hands[0], first);
            for (int second = new_hand; second < previous_count_; ++second) {
                // Two hands cannot inherit the same wrist.
                if (first != new_hand && first == second) {
                    continue;
                }
                const float cost = first_cost + match_cost(hands[1], second);
                if (cost < best_cost) {
                    best_cost = cost;
                    best_matches = {first, second};
                }
            }
        }
        return best_matches;
    }

    float match_cost(const Hand& current, int previous_index) const {
        if (previous_index == new_hand) {
            // A new hand costs slightly more than the largest allowed wrist movement.
            return new_hand_cost;
        }
        const Hand& previous = previous_[previous_index];
        const float wrist_distance = distance(previous.landmarks[0], current.landmarks[0]);
        const bool previous_reliable = !previous.handedness.empty() && previous.handedness_score > reliable_label_score;
        const bool current_reliable = !current.handedness.empty() && current.handedness_score > reliable_label_score;
        if (wrist_distance > max_wrist_distance ||
            (previous_reliable && current_reliable && previous.handedness != current.handedness)) {
            return std::numeric_limits<float>::infinity();
        }
        return wrist_distance;
    }

    static void smooth_hand(Hand& current, const Hand& previous, float elapsed_seconds) {
        for (std::size_t i = 0; i < current.landmarks.size(); ++i) {
            auto& point = current.landmarks[i];
            const auto& previous_point = previous.landmarks[i];
            const float smoothing_factor =
                motion_alpha(distance(point, previous_point), elapsed_seconds);
            point = {previous_point.x + smoothing_factor * (point.x - previous_point.x),
                     previous_point.y + smoothing_factor * (point.y - previous_point.y),
                     previous_point.z + smoothing_factor * (point.z - previous_point.z)};
        }
    }

    static float distance(const Point3& a, const Point3& b) { return std::hypot(a.x - b.x, a.y - b.y); }

    std::array<Hand, 2> previous_{};
    int previous_count_ = 0;
    std::int64_t last_sample_ms_ = 0;
};
} // namespace wgr
