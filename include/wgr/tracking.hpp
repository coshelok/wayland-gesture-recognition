#pragma once

#include <wgr/hand_landmarker.hpp>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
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

// Speed-adaptive EMA in normalized image space. Match by wrist and handedness;
// never extrapolate a lost hand. World coordinates remain raw.
class LandmarkFilter {
public:
    void update(std::vector<Hand>& hands, std::int64_t timestamp_ms) {
        const auto elapsed_ms = timestamp_ms - last_sample_ms_;
        const auto hand_count = std::min<std::size_t>(hands.size(), 2);
        if (elapsed_ms <= 0 || elapsed_ms > 200) {
            previous_count_ = 0;
        }
        const float elapsed_seconds = std::max(0.001f, elapsed_ms / 1000.0f);
        std::array<int, 2> matches{-1, -1};
        float best_cost = -1;
        // At most two hands: exhaustively find a one-to-one assignment.
        // A match of -1 means the hand has no match in the previous frame.
        for (int first_match = -1; first_match < static_cast<int>(previous_count_); ++first_match) {
            for (int second_match = -1; second_match < static_cast<int>(previous_count_);
                 ++second_match) {
                if ((hand_count == 0 && first_match != -1) || (hand_count < 2 && second_match != -1) ||
                    (first_match >= 0 && first_match == second_match)) {
                    continue;
                }
                const std::array<int, 2> candidate{first_match, second_match};
                float cost = 0;
                bool valid = true;
                for (std::size_t hand_index = 0; hand_index < hand_count; ++hand_index) {
                    const int previous_index = candidate[hand_index];
                    if (previous_index < 0) {
                        cost += 0.30f;
                        continue;
                    }
                    const auto& previous_hand = previous_[previous_index];
                    const auto& current_hand = hands[hand_index];
                    const float wrist_distance =
                        distance(previous_hand.landmarks[0], current_hand.landmarks[0]);
                    if (wrist_distance > 0.25f ||
                        (!previous_hand.handedness.empty() && !current_hand.handedness.empty() &&
                         previous_hand.handedness_score > 0.8f &&
                         current_hand.handedness_score > 0.8f &&
                         previous_hand.handedness != current_hand.handedness)) {
                        valid = false;
                        break;
                    }
                    cost += wrist_distance;
                }
                if (valid && (best_cost < 0 || cost < best_cost)) {
                    best_cost = cost;
                    matches = candidate;
                }
            }
        }
        for (std::size_t hand_index = 0; hand_index < hand_count; ++hand_index) {
            if (matches[hand_index] < 0) {
                continue;
            }
            const auto& previous_hand = previous_[matches[hand_index]];
            for (std::size_t point_index = 0; point_index < 21; ++point_index) {
                auto& point = hands[hand_index].landmarks[point_index];
                const auto& previous_point = previous_hand.landmarks[point_index];
                const float smoothing_factor =
                    motion_alpha(distance(point, previous_point), elapsed_seconds);
                point = {previous_point.x + smoothing_factor * (point.x - previous_point.x),
                         previous_point.y + smoothing_factor * (point.y - previous_point.y),
                         previous_point.z + smoothing_factor * (point.z - previous_point.z)};
            }
        }
        for (std::size_t hand_index = 0; hand_index < hand_count; ++hand_index) {
            previous_[hand_index] = hands[hand_index];
        }
        previous_count_ = hand_count;
        last_sample_ms_ = timestamp_ms;
    }

private:
    static float distance(const Point3& a, const Point3& b) { return std::hypot(a.x - b.x, a.y - b.y); }

    std::array<Hand, 2> previous_{};
    std::size_t previous_count_ = 0;
    std::int64_t last_sample_ms_ = 0;
};
} // namespace wgr
