#include <wgr/gestures.hpp>
#include <cstdlib>
#include <iostream>

using namespace wgr;
void require(bool ok,const char* message) {
    if (!ok) { std::cerr<<message<<'\n'; std::exit(1); }
}
Hand sample(int type) {
    Hand h;
    h.landmarks[0]={0.5f,0.8f,0};
    for(int i=5;i<=17;i+=4) {
        float x=0.35f+(i-5)/40.0f;
        h.landmarks[i]={x,0.5f,0};
        h.landmarks[i+1]={x,0.4f,0};
        h.landmarks[i+2]={x,0.3f,0};
        h.landmarks[i+3]={x,type==2?0.48f:0.2f,0};
    }
    h.landmarks[4]=Point3{0.12f,0.45f,0};
    if(type==1) for(int i:{4,8,12})h.landmarks[i]={0.5f,0.2f,0};
    return h;
}
int main() {
    const auto open=sample(0), grab=sample(1), fist=sample(2);
    require(classify(open,1).open,"open geometry");
    require(classify(grab,1).gathered && !classify(grab,1).open,"grab geometry");
    require(classify(fist,1).fist && !classify(fist,1).gathered && !classify(fist,1).holding,"fist geometry");
    auto five=grab;
    five.landmarks[16]=five.landmarks[20]=five.landmarks[4];
    require(!classify(five,1).gathered && !classify(five,1).holding,"five-finger gather rejected");
    auto near=grab; near.landmarks[4].x+=0.11f;
    require(!classify(near,1).gathered && classify(near,1).holding,"grab hysteresis");
    // A relaxed hand can keep both outer fingers apart from the tripod
    // without fully straightening either of them.
    auto relaxed = grab;
    relaxed.landmarks[16] = {0.64f, 0.34f, 0};
    relaxed.landmarks[20] = {0.74f, 0.34f, 0};
    require(classify(relaxed, 1).gathered, "bent outer fingers away from tripod");
    auto tripod = relaxed;
    tripod.has_world_landmarks = true;
    tripod.world_landmarks = relaxed.landmarks;
    tripod.world_landmarks[8].x -= 0.055f;
    tripod.world_landmarks[12].x += 0.055f;
    tripod.world_landmarks[4].z = 0.035f;
    require(classify(tripod, 1.77f).gathered, "thumb touching two adjacent fingertips in 3D");
    auto world=grab; world.world_landmarks=grab.landmarks; world.has_world_landmarks=true;
    for(auto& p:world.world_landmarks) {const auto x=p.x;p.x=-2*p.y;p.y=2*x;p.z*=2;}
    require(classify(world,1.77f).gathered,"world pose rotation and scale");
    auto two=open; two.landmarks[4]=two.landmarks[8];
    require(!classify(two,1).gathered,"two-finger pinch ignored");
    require(!classify(Hand{},1).valid,"invalid geometry");
    GestureEngine engine;
    std::vector<GestureEvent> events;
    auto emit=[&](GestureEvent e){events.push_back(e);};
    auto frame=[&](const Hand& h,int t){engine.observe({h},1,t,emit);};
    auto arm=[&](int t){for(int i=0;i<=400;i+=100)frame(open,t+i);};
    frame(grab,0); frame(grab,100);
    require(events.empty(),"unarmed grab ignored");
    arm(200);
    require(engine.armed() && events.size()==1 && events.back().gesture==Gesture::arm,"arm hold");
    frame(grab,650); frame(grab,690); frame(grab,750);
    require(events.back().phase==Phase::begin && events.back().gesture==Gesture::grab,"grab begin");
    auto moved=grab;
    for(auto& p:moved.landmarks)p.x+=0.05f;
    frame(moved,780);
    require(events.back().phase==Phase::update && events.back().dx>0.049f,"grab displacement");
    frame(five,800); frame(five,830); frame(five,860);
    require(events.back().phase==Phase::end && events.back().gesture==Gesture::grab,"grab end");
    frame(grab,900); frame(grab,1000);
    engine.observe({},1,1020,emit);
    require(!engine.armed() && events[events.size()-2].phase==Phase::cancel &&
        events.back().gesture==Gesture::disarm,"loss cancellation");
    arm(1100); frame(grab,1550); frame(grab,1650);
    frame(fist,1660);
    require(events.back().gesture==Gesture::grab && events.back().phase==Phase::cancel,"fist cancels grab");
    frame(fist,1760); frame(fist,1860); frame(fist,1910);
    require(!engine.armed() && events.back().gesture==Gesture::disarm,"fist disarm");
    arm(2000); engine.tick(2601,emit);
    require(!engine.armed(),"timeout disarm");
    arm(2700); engine.observe({open,open},1,3150,emit);
    require(!engine.armed(),"ambiguous hands disarm");
    arm(3200);
    frame(tripod, 3650);
    frame(near, 3683);
    frame(tripod, 3716);
    require(events.back().gesture == Gesture::arm, "short hold ignored");
    frame(tripod, 3750);
    require(events.back().gesture == Gesture::grab && events.back().phase == Phase::begin,
            "small tracking fluctuation during grab onset");
    frame(fist, 3783);
    require(events.back().phase == Phase::cancel, "fist still cancels relaxed grab");
    const auto after_cancel = events.size();
    frame(tripod, 3800);
    frame(near, 3900);
    frame(near, 4000);
    require(events.size() == after_cancel + 1 && events.back().gesture == Gesture::pointer,
            "sustained loose hold returns to pointing");
    frame(tripod, 4033);
    frame(open, 4066);
    frame(tripod, 4133);
    require(events.back().gesture == Gesture::pointer, "open hand resets pending grab");
    std::cout<<"gesture tests passed\n";
}
