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
    float x=0, y=0, dx=0, dy=0, facing=0;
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
    bool holding=false;
    float x=0, y=0, normal_z=0;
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
    // The palm plane stays measurable when the fingertips curl out of sight.
    // Its normal changes sign on a flip, but not on rotation in the image.
    const auto from_wrist = [&](int i) {
        return Point3{points[i].x - points[0].x, points[i].y - points[0].y,
                      points[i].z - points[0].z};
    };
    const auto index = from_wrist(5);
    const auto little = from_wrist(17);
    const Point3 normal{index.y * little.z - index.z * little.y,
                        index.z * little.x - index.x * little.z,
                        index.x * little.y - index.y * little.x};
    const float length = std::hypot(normal.x, normal.y, normal.z);
    if (!std::isfinite(length) || length < 1e-4f * palm * palm) return {};
    const float spread = std::max({dist(points[4], points[8]), dist(points[4], points[12]),
                                   dist(points[8], points[12])}) / palm;
    const bool open = extended == 4 && spread > 0.45f;
    float x=0,y=0;
    for(int i:{0,5,9,13,17}) {x+=h.landmarks[i].x/5;y+=h.landmarks[i].y/5;}
    if (!std::isfinite(spread) || !std::isfinite(x) || !std::isfinite(y)) return {};
    return {true, open, curled == 4, curled >= 3 && extended == 0, x, y, normal.z / length};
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
            // Calibrate with the open palm facing the camera. This also works
            // when the model does not provide a reliable handedness label.
            if (held(pose.open && std::abs(pose.normal_z) >= 0.4f, arm_since_, ms, 350)) {
                palm_sign_ = std::copysign(1.0f, pose.normal_z);
                armed_=true; arm_since_=-1;
                emit(GestureEvent{Gesture::arm,Phase::end,ms});
            }
            return;
        }

        const float facing = pose.normal_z * palm_sign_;
        const bool turned = facing <= -0.4f && (pose.fist || (turn_since_ >= 0 && pose.holding));
        if (held(turned, turn_since_, ms, 150)) {
            if (grabbing_) emit(event(Phase::cancel, ms, last_pose_));
            grabbing_ = armed_ = false;
            grab_since_ = release_since_ = turn_since_ = -1;
            emit(GestureEvent{Gesture::disarm, Phase::end, ms});
            return;
        }

        // Freeze during the turn, including the edge-on transition.
        if (pose.holding && facing < 0.25f) {
            grab_since_ = release_since_ = -1;
            return;
        }
        if (!grabbing_) {
            if (held(pose.fist, grab_since_, ms, 100)) {
                grabbing_ = true;
                grab_since_ = -1;
                origin_x_ = pose.x;
                origin_y_ = pose.y;
                last_pose_ = pose;
                emit(event(Phase::begin, ms, pose));
            } else if (!pose.holding) {
                emit(GestureEvent{Gesture::pointer, Phase::update, ms, pose.x, pose.y});
            }
            return;
        }
        if (held(!pose.holding, release_since_, ms, 60)) {
            emit(event(Phase::end, ms, pose));
            grabbing_ = false;
            release_since_ = -1;
        } else if (pose.holding) {
            last_pose_ = pose;
            emit(event(Phase::update, ms, pose));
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
        arm_since_=turn_since_=grab_since_=release_since_=-1;
        last_ms_=-1;
    }
private:
    static bool held(bool condition,std::int64_t& since,std::int64_t ms,int duration) {
        if (!condition) { since=-1; return false; }
        if (since<0) since=ms;
        return ms-since>=duration;
    }
    GestureEvent event(Phase phase,std::int64_t ms,const Pose& p) const {
        return {Gesture::grab,phase,ms,p.x,p.y,p.x-origin_x_,p.y-origin_y_,p.normal_z * palm_sign_};
    }
    bool armed_=false,grabbing_=false,have_hand_=false;
    std::int64_t last_ms_=-1,arm_since_=-1,turn_since_=-1,grab_since_=-1,release_since_=-1;
    Point3 wrist_{};
    std::string side_;
    float palm_sign_=1,side_score_=0,origin_x_=0,origin_y_=0;
    Pose last_pose_{};
};
}
