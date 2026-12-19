#include "fake_window.hpp"
#include "sample_hand.hpp"
#include <wgr/gestures.hpp>
#include <wgr/window_control.hpp>
#include <cstdlib>
#include <iostream>

using namespace wgr;

void require(bool ok, const char* message) {
    if (!ok) {
        std::cerr << message << '\n';
        std::exit(1);
    }
}

int main() {
    // Keep the example's pixel arithmetic simple. One frame width equals 1000 pixels.
    FakeWindow window;
    constexpr bool mirror = false;
    constexpr bool smooth = false;
    WindowControl control(window, 1000, mirror, smooth);
    GestureEngine gestures([&control](const GestureEvent& event) { control.on_event(event); });

    const Hand palm = sample(HandShape::open_palm);
    const Hand fist = sample(HandShape::fist);
    const Hand turned = flipped(fist);
    constexpr float aspect = 1.0f;

    // Each observation supplies the hand, frame aspect ratio and time in milliseconds.
    gestures.observe({palm}, aspect, 0);
    gestures.observe({palm}, aspect, 100);
    require(gestures.armed() && window.grab_requests == 0, "an open palm arms control");

    gestures.observe({fist}, aspect, 150);
    gestures.observe({fist}, aspect, 249);
    require(window.grab_requests == 0, "wait for the full fist hold");
    gestures.observe({fist}, aspect, 250);
    require(window.grab_requests == 1, "grab the window once");

    // Move the entire hand right by 5% of the frame width.
    Hand moved = fist;
    for (Point3& point : moved.landmarks) {
        point.x += 0.05f;
    }
    gestures.observe({moved}, aspect, 290);
    require(window.window_x == 50 && window.window_y == 0, "drag 50 pixels to the right");

    gestures.observe({palm}, aspect, 320);
    gestures.observe({palm}, aspect, 380);
    require(window.finishes == 1 && gestures.armed(), "release and keep pointer control");

    // Grab again and turn the fist. Cancellation and disarming finish this grab only once.
    gestures.observe({fist}, aspect, 430);
    gestures.observe({fist}, aspect, 530);
    require(window.grab_requests == 2, "grab again without rearming");
    gestures.observe({turned}, aspect, 580);
    gestures.observe({turned}, aspect, 680);
    require(window.finishes == 2 && !gestures.armed(), "cancel once and disarm");
    require(window.move_calls == 1 && window.window_x == 50, "keep the window at its last position");

    std::cout << "Gesture to window test passed\n";
}
