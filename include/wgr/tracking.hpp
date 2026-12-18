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
    bool due(std::int64_t ms) const {
        return !adaptive_ || !started_ || ms <= active_until_ || ms >= next_search_;
    }
    void observed(std::int64_t ms, bool present) {
        started_ = true;
        if (present) active_until_ = ms + 400;
        next_search_ = ms + 100;
    }
private:
    bool adaptive_, started_ = false;
    std::int64_t active_until_ = -1, next_search_ = 0;
};

inline float motion_alpha(float distance, float dt) {
    const float cutoff = 2.0f + 12.0f * distance / dt;
    return 1.0f - std::exp(-6.2831853f * cutoff * dt);
}

// Speed-adaptive EMA in normalized image space. Match by wrist and handedness;
// never extrapolate a lost hand. World coordinates remain raw.
class LandmarkFilter {
public:
    void update(std::vector<Hand>& hands, std::int64_t ms) {
        const auto elapsed = ms - last_ms_;
        const auto n = std::min<std::size_t>(hands.size(), 2);
        if (elapsed <= 0 || elapsed > 200) count_ = 0;
        const float dt = std::max(0.001f, elapsed / 1000.0f);
        std::array<int,2> match{-1,-1};
        float best = -1;
        // At most two hands: exhaustively find a one-to-one assignment.
        for (int a=-1; a<static_cast<int>(count_); ++a) {
            for (int b=-1; b<static_cast<int>(count_); ++b) {
                if ((n==0 && a!=-1) || (n<2 && b!=-1) || (a>=0 && a==b)) continue;
                const std::array<int,2> candidate{a,b};
                float cost = 0;
                bool valid = true;
                for (std::size_t i=0; i<n; ++i) {
                    const int j = candidate[i];
                    if (j<0) { cost += 0.30f; continue; }
                    const auto& prev = previous_[j];
                    const auto& cur = hands[i];
                    const float d = distance(prev.landmarks[0], cur.landmarks[0]);
                    if (d>0.25f || (!prev.handedness.empty() && !cur.handedness.empty() &&
                        prev.handedness_score>0.8f && cur.handedness_score>0.8f &&
                        prev.handedness!=cur.handedness)) { valid=false; break; }
                    cost += d;
                }
                if (valid && (best<0 || cost<best)) { best=cost; match=candidate; }
            }
        }
        for (std::size_t i=0; i<n; ++i) {
            if (match[i]<0) continue;
            const auto& prev = previous_[match[i]];
            for (std::size_t k=0; k<21; ++k) {
                auto& p = hands[i].landmarks[k];
                const auto& q = prev.landmarks[k];
                const float alpha = motion_alpha(distance(p,q), dt);
                p = {q.x+alpha*(p.x-q.x), q.y+alpha*(p.y-q.y), q.z+alpha*(p.z-q.z)};
            }
        }
        for (std::size_t i=0; i<n; ++i) previous_[i]=hands[i];
        count_=n;
        last_ms_=ms;
    }
private:
    static float distance(const Point3& a, const Point3& b) {
        return std::hypot(a.x-b.x,a.y-b.y);
    }
    std::array<Hand,2> previous_{};
    std::size_t count_=0;
    std::int64_t last_ms_=0;
};
}
