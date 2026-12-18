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
    h.landmarks[4]=type==1?h.landmarks[8]:Point3{0.12f,0.45f,0};
    return h;
}
int main() {
    const auto open=sample(0), pinch=sample(1), fist=sample(2);
    require(classify(open,1).open,"open geometry");
    require(classify(pinch,1).pinch<0.24f && !classify(pinch,1).open,"pinch geometry");
    require(classify(fist,1).fist,"fist geometry");
    require(!classify(Hand{},1).valid,"invalid geometry");
    GestureEngine engine;
    std::vector<GestureEvent> events;
    auto emit=[&](GestureEvent e){events.push_back(e);};
    auto frame=[&](const Hand& h,int t){engine.observe({h},1,t,emit);};
    auto arm=[&](int t){for(int i=0;i<=400;i+=100)frame(open,t+i);};
    frame(pinch,0); frame(pinch,100);
    require(events.empty(),"unarmed pinch ignored");
    arm(200);
    require(engine.armed() && events.size()==1 && events.back().gesture==Gesture::arm,"arm hold");
    frame(pinch,650); frame(pinch,690); frame(pinch,730);
    require(events.back().phase==Phase::begin && events.back().gesture==Gesture::pinch,"pinch begin");
    auto moved=pinch;
    for(auto& p:moved.landmarks)p.x+=0.05f;
    frame(moved,760);
    require(events.back().phase==Phase::update && events.back().dx>0.049f,"pinch displacement");
    frame(open,800); frame(open,830); frame(open,860);
    require(events.back().phase==Phase::end && events.back().gesture==Gesture::pinch,"pinch end");
    frame(pinch,900); frame(pinch,980);
    engine.observe({},1,1000,emit);
    require(!engine.armed() && events[events.size()-2].phase==Phase::cancel &&
        events.back().gesture==Gesture::disarm,"loss cancellation");
    arm(1100); frame(pinch,1550); frame(pinch,1630);
    frame(fist,1660);
    require(events.back().gesture==Gesture::pinch && events.back().phase==Phase::cancel,"fist cancels pinch");
    frame(fist,1760); frame(fist,1860); frame(fist,1910);
    require(!engine.armed() && events.back().gesture==Gesture::disarm,"fist disarm");
    arm(2000); engine.tick(2601,emit);
    require(!engine.armed(),"timeout disarm");
    arm(2700); engine.observe({open,open},1,3150,emit);
    require(!engine.armed(),"ambiguous hands disarm");
    std::cout<<"gesture tests passed\n";
}
