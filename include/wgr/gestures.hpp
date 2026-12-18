#pragma once
#include <wgr/hand_landmarker.hpp>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string_view>
#include <vector>

namespace wgr {
enum class Gesture { arm, disarm, grab, pointer };
enum class Phase { begin, update, end, cancel };
struct GestureEvent {
    Gesture gesture;
    Phase phase;
    std::int64_t timestamp_ms;
    float x=0, y=0, dx=0, dy=0, grab_ratio=0;
};
constexpr std::string_view name(Gesture g) {
    switch(g) {
    case Gesture::arm: return "ARM";
    case Gesture::disarm: return "DISARM";
    case Gesture::grab: return "GRAB";
    case Gesture::pointer: return "POINTER";
    }
    return "?";
}
constexpr std::string_view name(Phase p) {
    switch(p) {
    case Phase::begin: return "BEGIN";
    case Phase::update: return "UPDATE";
    case Phase::end: return "END";
    case Phase::cancel: return "CANCEL";
    }
    return "?";
}

struct Pose {
    bool valid=false, open=false, fist=false;
    float spread=0, x=0, y=0;
    bool gathered=false, holding=false;
};

inline Pose classify(const Hand& h, float aspect) {
    if (!std::isfinite(aspect) || aspect<=0) return {};
    auto points=h.has_world_landmarks ? h.world_landmarks : h.landmarks;
    for (auto& p:points) {
        if (!h.has_world_landmarks) { p.x*=aspect; p.z*=aspect; }
        if (!std::isfinite(p.x) || !std::isfinite(p.y) || !std::isfinite(p.z)) return {};
    }
    const auto dist=[](Point3 a, Point3 b) {
        return std::hypot(a.x-b.x,a.y-b.y,a.z-b.z);
    };
    const float palm=dist(points[5],points[17]);
    if (palm<1e-5f || !std::isfinite(palm)) return {};
    int extended=0, curled=0;
    for (int i=5;i<=17;i+=4) {
        const auto a=points[i], b=points[i+1], c=points[i+3];
        const float u=dist(a,b), v=dist(c,b);
        if (u<1e-5f || v<1e-5f) return {};
        const float cosine=((a.x-b.x)*(c.x-b.x)+(a.y-b.y)*(c.y-b.y)+(a.z-b.z)*(c.z-b.z))/(u*v);
        const float reach=dist(c,points[0])/std::max(dist(a,points[0]),1e-5f);
        if (cosine<-0.75f && reach>1.15f) ++extended;
        if (cosine>-0.35f || reach<1.02f) ++curled;
    }
    // The thumb can touch both fingertips while the two fingers sit side by side.
    const float thumb_gap = std::max(dist(points[4], points[8]), dist(points[4], points[12])) / palm;
    const float spread = std::max(thumb_gap, dist(points[8], points[12]) / palm);
    Point3 center{};
    for (int i : {4, 8, 12}) {
        center.x += points[i].x / 3;
        center.y += points[i].y / 3;
        center.z += points[i].z / 3;
    }
    const float reach = dist(center, points[0]) / palm;
    const float separation = std::max(dist(points[16], center), dist(points[20], center)) / palm;
    const bool open = extended == 4 && spread > 0.45f;
    const bool fist = curled == 4;
    const bool gathered = !fist && thumb_gap <= 0.32f && spread <= 0.42f &&
                          reach >= 0.90f && separation >= 0.40f;
    const bool holding = !open && !fist && spread < 0.52f && reach >= 0.80f && separation >= 0.32f;
    float x=0,y=0;
    for(int i:{0,5,9,13,17}) {x+=h.landmarks[i].x/5;y+=h.landmarks[i].y/5;}
    if (!std::isfinite(spread) || !std::isfinite(reach) || !std::isfinite(separation) || !std::isfinite(x) || !std::isfinite(y)) return {};
    return {true, open, fist, spread, x, y, gathered, holding};
}

// One control hand only. Multiple hands, invalid geometry and tracking loss
// disarm instead of accidentally transferring an ongoing gesture.
class GestureEngine {
public:
    bool armed() const { return armed_; }
    template<class Emit>
    void observe(const std::vector<Hand>& hands, float aspect, std::int64_t ms, Emit&& emit) {
        if (last_ms_>=0 && (ms<=last_ms_ || ms-last_ms_>200)) cancel(ms,emit);
        last_ms_=ms;
        if (hands.size()!=1) { cancel(ms,emit); return; }
        const auto& h=hands.front();
        const auto wrist=h.landmarks[0];
        if (!std::isfinite(wrist.x) || !std::isfinite(wrist.y)) { cancel(ms,emit); return; }
        if (have_hand_ && (std::hypot(wrist.x-wrist_.x,wrist.y-wrist_.y)>0.25f ||
            (!side_.empty() && !h.handedness.empty() && side_score_>0.8f &&
             h.handedness_score>0.8f && side_!=h.handedness))) cancel(ms,emit);
        wrist_=wrist; side_=h.handedness; side_score_=h.handedness_score; have_hand_=true;
        const auto pose=classify(h,aspect);
        if (!pose.valid) { cancel(ms,emit); return; }

        if (!armed_) {
            if (held(pose.open,arm_since_,ms,350)) {
                armed_=true; arm_since_=-1;
                emit(GestureEvent{Gesture::arm,Phase::end,ms});
            }
            return;
        }

        // Fist is a safety gesture and always takes priority over grab.
        if (pose.fist) {
            if (grabbing_) {
                emit(event(Phase::cancel,ms,last_pose_));
                grabbing_=false;
            }
            grab_since_=release_since_=-1;
            if (held(true,fist_since_,ms,250)) {
                armed_=false; fist_since_=-1;
                emit(GestureEvent{Gesture::disarm,Phase::end,ms});
            }
            return;
        }
        fist_since_=-1;
        if (!grabbing_) {
            // Tolerate a brief fluctuation inside the hold band, but require
            // a confirmed tripod at both ends of the 100 ms interval.
            if (release_since_ >= 0 && ms - release_since_ >= 60) grab_since_ = -1;
            if (grab_since_ >= 0 && !pose.gathered && pose.holding) {
                if (release_since_ < 0) release_since_ = ms;
                return;
            }
            release_since_ = -1;
            if (held(pose.gathered,grab_since_,ms,100)) {
                grabbing_=true; grab_since_=-1;
                origin_x_=pose.x; origin_y_=pose.y; last_pose_=pose;
                emit(event(Phase::begin,ms,pose));
            } else if (grab_since_<0) {
                emit(GestureEvent{Gesture::pointer,Phase::update,ms,pose.x,pose.y});
            }
            return;
        }
        last_pose_=pose;
        if (held(!pose.holding,release_since_,ms,60)) {
            emit(event(Phase::end,ms,pose));
            grabbing_=false; release_since_=grab_since_=-1;
        } else if (release_since_<0) {
            // Avoid movement caused by separating fingers during release.
            emit(event(Phase::update,ms,pose));
        }
    }

    template<class Emit>
    void tick(std::int64_t ms, Emit&& emit) {
        if (last_ms_>=0 && ms-last_ms_>200 && (have_hand_ || armed_)) cancel(ms,emit);
    }

    template<class Emit>
    void cancel(std::int64_t ms, Emit&& emit) {
        if (grabbing_) emit(event(Phase::cancel,ms,last_pose_));
        if (armed_) emit(GestureEvent{Gesture::disarm,Phase::cancel,ms});
        armed_=grabbing_=have_hand_=false;
        arm_since_=fist_since_=grab_since_=release_since_=-1;
        last_ms_=-1;
    }
private:
    static bool held(bool condition,std::int64_t& since,std::int64_t ms,int duration) {
        if (!condition) { since=-1; return false; }
        if (since<0) since=ms;
        return ms-since>=duration;
    }
    GestureEvent event(Phase phase,std::int64_t ms,const Pose& p) const {
        return {Gesture::grab,phase,ms,p.x,p.y,p.x-origin_x_,p.y-origin_y_,p.spread};
    }
    bool armed_=false,grabbing_=false,have_hand_=false;
    std::int64_t last_ms_=-1,arm_since_=-1,fist_since_=-1,grab_since_=-1,release_since_=-1;
    Point3 wrist_{};
    std::string side_;
    float side_score_=0,origin_x_=0,origin_y_=0;
    Pose last_pose_{};
};
}
