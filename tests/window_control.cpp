#include <wgr/window_control.hpp>
#include <cstdlib>
#include <iostream>
using namespace wgr;
void require(bool v,const char* msg) { if(!v){std::cerr<<msg<<'\n';std::exit(1);} }
struct Fake:WindowBackend {
    std::optional<WindowTarget> current=WindowTarget{"0x123",123};
    int calls=0,x=0,y=0,px=0,py=0;
    bool pointer(int dx,int dy) override {px+=dx;py+=dy;return true;}
    std::optional<WindowTarget> focused_floating() override {return current;}
    bool move(const WindowTarget& t,int dx,int dy) override {
        if(current!=std::optional<WindowTarget>{t}) return false;
        ++calls;x+=dx;y+=dy;return true;
    }
};
int main(){
    Fake f; WindowControl c(f,1000,true);
    auto grab=[&](Phase p,int t,float x=0,float y=0){c.on_event({Gesture::grab,p,t,0,0,x,y});};
    grab(Phase::begin,0);grab(Phase::update,40,.05f,.02f);
    require(f.calls==0,"unarmed");
    c.on_event({Gesture::arm,Phase::end,50});
    c.on_event({Gesture::pointer,Phase::update,60,.2f,.2f});
    c.on_event({Gesture::pointer,Phase::update,95,.24f,.22f});
    require(f.px==-40 && f.py==20,"pointer motion");
    grab(Phase::begin,100);grab(Phase::update,110,.04f,.02f);
    require(f.calls==0,"rate bound");
    grab(Phase::update,140,.04f,.02f);
    require(f.x==-40 && f.y==20,"mirrored move");
    grab(Phase::update,180,.04f,.02f);
    require(f.calls==1,"dead zone");
    grab(Phase::update,220,.5f,.5f);
    require(f.x==-120 && f.y==100,"bounded movement");
    f.current=WindowTarget{"0x456",456};
    grab(Phase::update,260,.6f,.6f);
    f.current=WindowTarget{"0x123",123};
    grab(Phase::update,300,.7f,.7f);
    require(f.calls==2,"no reacquire after focus change");
    grab(Phase::begin,340);grab(Phase::cancel,350);grab(Phase::update,390,.1f,.1f);
    require(f.calls==2,"cancel");
    grab(Phase::begin,400);grab(Phase::end,440,.2f,.2f);grab(Phase::update,480,.3f,.3f);
    require(f.calls==2,"end");
    c.on_event({Gesture::disarm,Phase::end,500});
    grab(Phase::begin,550);grab(Phase::update,590,.1f,.1f);
    require(f.calls==2,"disarm");
    std::cout<<"window control tests passed\n";
}
