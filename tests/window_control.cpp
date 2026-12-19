#include <wgr/window_control.hpp>
#include <cstdlib>
#include <iostream>
using namespace wgr;

void require(bool condition, const char* message) {
    if (!condition) {
        std::cerr << message << '\n';
        std::exit(1);
    }
}

struct Fake : WindowBackend {
    std::optional<WindowTarget> current = WindowTarget{"0x123", 123};
    int finishes = 0;

    void finish_grab() noexcept override { ++finishes; }

    int move_calls = 0;
    int window_x = 0;
    int window_y = 0;
    int cursor_x = 0;
    int cursor_y = 0;

    bool pointer(int dx, int dy) override {
        cursor_x += dx;
        cursor_y += dy;
        return true;
    }

    std::optional<WindowTarget> focused_floating() override { return current; }

    bool move(const WindowTarget& target, int dx, int dy) override {
        if (current != std::optional<WindowTarget>{target}) {
            return false;
        }
        ++move_calls;
        window_x += dx;
        window_y += dy;
        return true;
    }
};

void test_grab_without_window() {
    Fake backend;
    backend.current.reset();
    WindowControl control(backend, 1000, false, false);
    control.on_event({Gesture::arm, Phase::end, 0});
    control.on_event({Gesture::grab, Phase::begin, 50});

    // A window that appears after the grab began must stay in place.
    backend.current = WindowTarget{"0x456", 456};
    control.on_event({Gesture::grab, Phase::update, 100, 0, 0, .1f, 0});
    control.on_event({Gesture::pointer, Phase::update, 150, .2f, .2f});
    control.on_event({Gesture::pointer, Phase::update, 200, .3f, .2f});
    control.on_event({Gesture::grab, Phase::end, 250});
    require(backend.move_calls == 0 && backend.finishes == 0, "no window acquired mid-grab");
    require(backend.cursor_x == 0, "ignore free pointer movement during a grab");

    control.on_event({Gesture::pointer, Phase::update, 300, .5f, .2f});
    require(backend.cursor_x == 0, "first pointer sample after release sets a new origin");
    control.on_event({Gesture::pointer, Phase::update, 350, .52f, .2f});
    require(backend.cursor_x == 20, "resume pointer movement after release");
}

void test_large_movement() {
    Fake backend;
    WindowControl control(backend, 1000, false, false);
    control.on_event({Gesture::arm, Phase::end, 0});
    control.on_event({Gesture::pointer, Phase::update, 10, 0.2f, 0.2f});

    // At this gain, a change of 0.12 requests 120 pixels. One update can move at most 80.
    control.on_event({Gesture::pointer, Phase::update, 40, 0.32f, 0.2f});
    require(backend.cursor_x == 80, "limit the first pointer step");
    control.on_event({Gesture::pointer, Phase::update, 70, 0.32f, 0.2f});
    require(backend.cursor_x == 120, "move the remaining 40 pixels");

    control.on_event({Gesture::grab, Phase::begin, 100});
    control.on_event({Gesture::grab, Phase::update, 130, 0, 0, -0.12f, 0});
    require(backend.window_x == -80, "limit the first negative drag step");
    control.on_event({Gesture::grab, Phase::update, 160, 0, 0, -0.12f, 0});
    require(backend.window_x == -120, "subtract the distance already dragged");
    control.on_event({Gesture::grab, Phase::update, 190, 0, 0, -0.12f, 0});
    require(backend.move_calls == 2, "stop once the window reaches its target");
}

void test_uneven_frames() {
    Fake backend;
    WindowControl control(backend, 1000, false, false);
    control.on_event({Gesture::arm, Phase::end, 0});

    // A 30 FPS camera can deliver three updates 33, 29 and 38 ms apart.
    control.on_event({Gesture::pointer, Phase::update, 10, .20f, .20f});
    control.on_event({Gesture::pointer, Phase::update, 43, .21f, .20f});
    control.on_event({Gesture::pointer, Phase::update, 72, .22f, .20f});
    require(backend.cursor_x == 20, "apply the pointer sample that arrived 1 ms early");
    control.on_event({Gesture::pointer, Phase::update, 110, .23f, .20f});
    require(backend.cursor_x == 30, "keep the total pointer displacement");

    control.on_event({Gesture::grab, Phase::begin, 200});
    auto drag = [&](int time_ms, float offset) {
        control.on_event({Gesture::grab, Phase::update, time_ms, 0, 0, offset, 0});
    };
    drag(224, .01f);
    require(backend.move_calls == 0, "reject a drag more than 5 ms early");
    drag(225, .02f);
    require(backend.window_x == 20, "allow a drag up to 5 ms early");
    drag(250, .03f);
    require(backend.move_calls == 1, "early updates cannot accumulate a timing advantage");
    drag(255, .04f);
    require(backend.move_calls == 2 && backend.window_x == 40, "apply the latest drag offset");
}

int main() {
    test_grab_without_window();
    test_large_movement();
    test_uneven_frames();
    Fake backend;
    WindowControl control(backend, 1000, true, false);
    auto grab = [&](Phase phase, int time_ms, float offset_x = 0, float offset_y = 0) {
        control.on_event({Gesture::grab, phase, time_ms, 0, 0, offset_x, offset_y});
    };
    grab(Phase::begin, 0);
    grab(Phase::update, 40, .05f, .02f);
    require(backend.move_calls == 0 && backend.finishes == 0, "unarmed");
    control.on_event({Gesture::arm, Phase::end, 50});
    control.on_event({Gesture::pointer, Phase::update, 60, .2f, .2f});
    control.on_event({Gesture::pointer, Phase::update, 95, .24f, .22f});
    require(backend.cursor_x == -40 && backend.cursor_y == 20, "pointer motion");
    grab(Phase::begin, 100);
    grab(Phase::update, 110, .04f, .02f);
    require(backend.move_calls == 0, "rate bound");
    grab(Phase::update, 140, .04f, .02f);
    require(backend.window_x == -40 && backend.window_y == 20, "mirrored move");
    grab(Phase::update, 180, .04f, .02f);
    require(backend.move_calls == 1, "dead zone");
    grab(Phase::update, 220, .5f, .5f);
    require(backend.window_x == -120 && backend.window_y == 100, "bounded movement");
    backend.current = WindowTarget{"0x456", 456};
    grab(Phase::update, 260, .6f, .6f);
    backend.current = WindowTarget{"0x123", 123};
    grab(Phase::update, 300, .7f, .7f);
    require(backend.move_calls == 2 && backend.finishes == 1,
            "finish on focus change without reacquiring");
    grab(Phase::begin, 340);
    grab(Phase::cancel, 350);
    grab(Phase::update, 390, .1f, .1f);
    require(backend.move_calls == 2 && backend.finishes == 2, "finish on cancel");
    grab(Phase::begin, 400);
    grab(Phase::end, 440, .2f, .2f);
    grab(Phase::update, 480, .3f, .3f);
    require(backend.move_calls == 2 && backend.finishes == 3, "finish on release");
    control.on_event({Gesture::disarm, Phase::end, 500});
    grab(Phase::begin, 550);
    grab(Phase::update, 590, .1f, .1f);
    require(backend.move_calls == 2 && backend.finishes == 3,
            "disarm after release does not finish twice");
    control.on_event({Gesture::arm, Phase::end, 600});
    grab(Phase::begin, 650);
    control.on_event({Gesture::disarm, Phase::cancel, 680});
    require(backend.finishes == 4, "disarm during grab finishes once");
    Fake filtered;
    WindowControl motion(filtered, 1000, false);
    motion.on_event({Gesture::arm, Phase::end, 0});
    motion.on_event({Gesture::pointer, Phase::update, 10, .2f, .2f});
    motion.on_event({Gesture::pointer, Phase::update, 43, .21f, .2f});
    require(filtered.cursor_x > 0 && filtered.cursor_x < 10, "smooth small pointer motion");
    motion.on_event({Gesture::grab, Phase::begin, 80});
    motion.on_event({Gesture::grab, Phase::update, 113, 0, 0, .01f, 0});
    require(filtered.window_x == filtered.cursor_x && filtered.window_y == 0,
            "smooth grab from new origin");
    motion.on_event({Gesture::grab, Phase::cancel, 120});
    motion.on_event({Gesture::pointer, Phase::update, 130, .7f, .3f});
    motion.on_event({Gesture::pointer, Phase::update, 163, .7f, .3f});
    require(filtered.cursor_x == filtered.window_x && filtered.cursor_y == 0,
            "reset after cancellation");
    Fake wide;
    WindowControl hd(wide, 1600, true, false, 1280.0f / 720);
    hd.on_event({Gesture::arm, Phase::end, 0});
    hd.on_event({Gesture::pointer, Phase::update, 10, 0, 0});
    hd.on_event({Gesture::pointer, Phase::update, 43, 32.0f / 1280, 32.0f / 720});
    require(wide.cursor_x == -40 && wide.cursor_y == 40, "equal pixel travel on HD frame");
    hd.on_event({Gesture::grab, Phase::begin, 80});
    hd.on_event({Gesture::grab, Phase::update, 113, 0, 0, 32.0f / 1280, 32.0f / 720});
    require(wide.window_x == wide.cursor_x && wide.window_y == wide.cursor_y, "same gain during drag");
    std::cout << "window control tests passed\n";
}
