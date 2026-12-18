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
            active_until_ = timestamp_ms + 400;
        }
        next_search_ = timestamp_ms + 100;
    }

private:
    bool adaptive_;
    bool started_ = false;
    std::int64_t active_until_ = -1;
    std::int64_t next_search_ = 0;
};

inline float motion_alpha(float distance, float elapsed_seconds) {
    const float cutoff = 2.0f + 12.0f * distance / elapsed_seconds;
    return 1.0f - std::exp(-6.2831853f * cutoff * elapsed_seconds);
}

// Smooth image landmarks for the preview. Keep world coordinates unchanged.
class LandmarkFilter {
public:
    void update(std::vector<Hand>& hands, std::int64_t timestamp_ms) {
        const auto elapsed_ms = timestamp_ms - last_sample_ms_;
        if (elapsed_ms <= 0 || elapsed_ms > 200) {
            previous_count_ = 0;
        }

        const auto hand_count = std::min(hands.size(), previous_.size());
        const auto matches = match_hands(hands);
        const float elapsed_seconds = std::max(0.001f, elapsed_ms / 1000.0f);
        for (std::size_t i = 0; i < hand_count; ++i) {
            const int previous_index = matches[i];
            if (previous_index >= 0) {
                smooth_hand(hands[i], previous_[previous_index], elapsed_seconds);
            }
        }

        // Hands can swap order. Keep both previous hands until smoothing is complete.
        for (std::size_t i = 0; i < hand_count; ++i) {
            previous_[i] = hands[i];
        }
        previous_count_ = hand_count;
        last_sample_ms_ = timestamp_ms;
    }

private:
    // Each result is an index into the previous frame. A new hand gets -1.
    std::array<int, 2> match_hands(const std::vector<Hand>& hands) const {
        std::array<int, 2> best_matches{-1, -1};
        if (hands.empty() || previous_count_ == 0) {
            return best_matches;
        }

        // Try all assignments together so two nearby hands cannot claim the same wrist.
        const int previous_count = static_cast<int>(previous_count_);
        // With one hand, the inner loop runs once with second = -1.
        const int second_limit = hands.size() > 1 ? previous_count : 0;
        float best_cost = std::numeric_limits<float>::infinity();
        for (int first = -1; first < previous_count; ++first) {
            const float first_cost = match_cost(hands[0], first);
            for (int second = -1; second < second_limit; ++second) {
                if (first >= 0 && first == second) {
                    continue;
                }
                float cost = first_cost;
                if (hands.size() > 1) {
                    cost += match_cost(hands[1], second);
                }
                if (cost < best_cost) {
                    best_cost = cost;
                    best_matches = {first, second};
                }
            }
        }
        return best_matches;
    }

    float match_cost(const Hand& current, int previous_index) const {
        if (previous_index < 0) {
            // A new hand costs slightly more than the largest allowed wrist movement.
            return 0.30f;
        }
        const Hand& previous = previous_[previous_index];
        const float wrist_distance = distance(previous.landmarks[0], current.landmarks[0]);
        const bool previous_reliable = !previous.handedness.empty() && previous.handedness_score > 0.8f;
        const bool current_reliable = !current.handedness.empty() && current.handedness_score > 0.8f;
        if (wrist_distance > 0.25f ||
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
    std::size_t previous_count_ = 0;
    std::int64_t last_sample_ms_ = 0;
};
} // namespace wgr
