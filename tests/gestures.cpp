#include <wgr/gestures.hpp>
#include <wgr/pose.hpp>
#include <cmath>
#include <cstdlib>
#include <iostream>
#include <vector>

using namespace wgr;

void require(bool ok, const char* message) {
    if (!ok) {
        std::cerr << message << '\n';
        std::exit(1);
    }
}

enum class HandShape { open_palm, fist, three_finger_pinch };

Hand sample(HandShape shape) {
    Hand hand;
    hand.landmarks[0] = {0.5f, 0.8f, 0};
    // A curled fingertip sits close to its base at y = 0.5.
    const float tip_y = shape == HandShape::fist ? 0.48f : 0.2f;
    for (int index = 5; index <= 17; index += 4) {
        const float x = 0.35f + (index - 5) / 40.0f;
        hand.landmarks[index] = {x, 0.5f, 0};
        hand.landmarks[index + 1] = {x, 0.4f, 0};
        hand.landmarks[index + 2] = {x, 0.3f, 0};
        hand.landmarks[index + 3] = {x, tip_y, 0};
    }
    hand.landmarks[4] = Point3{0.12f, 0.45f, 0};
    if (shape == HandShape::three_finger_pinch) {
        for (int index : {4, 8, 12}) {
            hand.landmarks[index] = {0.5f, 0.2f, 0};
        }
    }
    return hand;
}

Hand flipped(Hand hand) {
    for (auto& point : hand.landmarks) {
        point.x = 1 - point.x;
    }
    return hand;
}

void test_controls(Hand open, Hand fist, bool use_world_landmarks) {
    std::vector<GestureEvent> events;
    GestureEngine engine([&events](const GestureEvent& event) { events.push_back(event); });
    auto frame = [&](Hand hand, int timestamp_ms) {
        if (use_world_landmarks) {
            hand.has_world_landmarks = true;
            hand.world_landmarks = hand.landmarks;
        }
        engine.observe({hand}, use_world_landmarks ? 1.77f : 1.0f, timestamp_ms);
    };
    auto arm = [&](int start) {
        const auto before = events.size();
        frame(open, start);
        frame(open, start + 99);
        require(!engine.armed() && events.size() == before, "wait for the full 100 ms palm hold");
        frame(open, start + 100);
        require(engine.armed() && events.size() == before + 1 && events.back().gesture == Gesture::arm,
                "arm once after 100 ms with an open palm");
        require(gesture_label(events.back()) == "ARMED", "log activation as ARMED");
    };
    auto back = flipped(fist);
    frame(fist, 0);
    frame(fist, 100);
    require(events.empty(), "unarmed fist ignored");
    arm(500);
    frame(fist, 650);
    frame(fist, 749);
    require(events.size() == 1, "wait for closed fist");
    frame(fist, 750);
    require(events.back().gesture == Gesture::grab && events.back().phase == Phase::begin,
            "grab with fist");
    require(gesture_label(events.back()) == "GRAB BEGIN", "keep the grab start label");
    auto moved = fist;
    for (auto& point : moved.landmarks) {
        point.x += 0.05f;
    }
    frame(moved, 790);
    frame(moved, 950);
    frame(moved, 1100);
    require(engine.armed() && events.back().phase == Phase::update && events.back().dx > 0.049f,
            "sustained fist drags without disarming");
    require(gesture_label(events.back()) == "GRAB UPDATE", "keep the drag update label");

    auto sideways = fist;
    for (auto& point : sideways.landmarks) {
        point.z = point.x - 0.5f;
        point.x = 0.5f;
    }
    const auto before_turn = events.size();
    frame(sideways, 1140);
    frame(back, 1190);
    frame(back, 1289);
    require(engine.armed() && events.size() == before_turn, "pause immediately during turn");
    frame(fist, 1320);
    require(events.back().phase == Phase::update && events.size() == before_turn + 1,
            "brief turn resumes drag");
    frame(open, 1350);
    frame(open, 1409);
    require(events.back().phase == Phase::update, "wait for the full 60 ms before release");
    frame(open, 1410);
    require(engine.armed() && events.back().gesture == Gesture::grab &&
                events.back().phase == Phase::end,
            "opening the hand releases the grab and keeps pointer control armed");
    require(gesture_label(events.back()) == "GRAB END", "keep the release label");
    frame(open, 1450);
    require(events.back().gesture == Gesture::pointer, "pointer resumes after release");
    require(gesture_label(events.back()) == "POINTER UPDATE", "keep the pointer update label");

    frame(back, 1500);
    frame(back, 1599);
    require(engine.armed(), "a 99 ms fist turn keeps pointer control armed");
    frame(back, 1600);
    require(!engine.armed() && events.back().gesture == Gesture::disarm &&
                events.back().phase == Phase::end &&
                events[events.size() - 2].gesture == Gesture::pointer,
            "back-facing fist stops free pointer without grabbing");
    require(gesture_label(events.back()) == "DISARMED", "log a deliberate stop");
    arm(2000);
    frame(fist, 2150);
    frame(fist, 2250);
    frame(back, 2300);
    frame(back, 2399);
    require(engine.armed() && events.back().phase == Phase::begin,
            "a 99 ms fist turn pauses the drag without cancelling it");
    const auto before_stop = events.size();
    frame(back, 2400);
    require(!engine.armed() && events.size() == before_stop + 2, "turn sends two events during a drag");
    require(events[before_stop].gesture == Gesture::grab && events[before_stop].phase == Phase::cancel,
            "the first event cancels the drag");
    require(events.back().gesture == Gesture::disarm && events.back().phase == Phase::end,
            "the second event reports a deliberate stop");
    const auto stopped = events.size();
    frame(fist, 2500);
    frame(open, 2950);
    frame(open, 3049);
    require(events.size() == stopped, "stop persists until open palm hold");
    frame(fist, 3080);
    arm(3100);
    frame(fist, 3250);
    frame(fist, 3350);
    engine.observe({}, 1, 3380);
    require(!engine.armed() && events[events.size() - 2].phase == Phase::cancel &&
                events.back().gesture == Gesture::disarm,
            "tracking loss cancels drag");
    require(gesture_label(events[events.size() - 2]) == "GRAB CANCEL" &&
                gesture_label(events.back()) == "DISARMED (automatic)",
            "distinguish tracking loss from a deliberate stop");
    arm(3700);
    const auto before_timeout = events.size();
    engine.tick(4001);
    engine.cancel(4050);
    require(!engine.armed() && events.size() == before_timeout + 1 &&
                events.back().gesture == Gesture::disarm && events.back().phase == Phase::cancel &&
                events.back().timestamp_ms == 4001,
            "a timeout disarms once even if the loop then cancels on exit");
    arm(4400);
    engine.observe({open, open}, 1, 4550);
    require(!engine.armed(), "ambiguous hands disarm");
}

void test_grab_timeout(const Hand& open, const Hand& fist) {
    std::vector<GestureEvent> events;
    GestureEngine engine([&events](const GestureEvent& event) { events.push_back(event); });
    engine.observe({open}, 1, 0);
    engine.observe({open}, 1, 100);
    engine.observe({fist}, 1, 150);
    engine.observe({fist}, 1, 250);
    require(events.size() == 2 && gesture_label(events.back()) == "GRAB BEGIN", "start a grab");

    engine.tick(450);
    require(engine.armed() && events.size() == 2, "a 200 ms gap keeps the grab active");
    engine.tick(451);
    require(!engine.armed() && events.size() == 4 && gesture_label(events[2]) == "GRAB CANCEL" &&
                gesture_label(events[3]) == "DISARMED (automatic)",
            "a longer gap cancels the grab before disarming");
}

void test_hand_change(Hand open, Hand fist) {
    std::vector<GestureEvent> events;
    GestureEngine engine([&events](const GestureEvent& event) { events.push_back(event); });

    open.handedness = "Left";
    open.handedness_score = 0.95f;
    engine.observe({open}, 1, 250);
    engine.observe({open}, 1, 350);
    require(engine.armed(), "arm before checking hand changes");

    // A single uncertain label must not interrupt the grab.
    fist.handedness = "Right";
    fist.handedness_score = 0.8f;
    engine.observe({fist}, 1, 400);
    fist.handedness = "Left";
    fist.handedness_score = 0.95f;
    engine.observe({fist}, 1, 500);
    require(events.size() == 2 && events.back().gesture == Gesture::grab &&
                events.back().phase == Phase::begin,
            "uncertain hand labels keep the grab timer running");

    fist.handedness = "Right";
    engine.observe({fist}, 1, 550);
    require(!engine.armed() && events.size() == 4 && events[2].gesture == Gesture::grab &&
                events[2].phase == Phase::cancel && events[3].gesture == Gesture::disarm &&
                events[3].phase == Phase::cancel,
            "a confident hand change cancels the grab before disarming");
}

void test_pose_geometry(const Hand& open, const Hand& fist) {
    const Pose pinch = classify(sample(HandShape::three_finger_pinch), 1);
    require(classify(open, 1).open, "open geometry");
    require(classify(fist, 1).fist, "fist geometry");
    require(pinch.valid && !pinch.fist && !pinch.holding, "a three-finger pinch cannot grab or hold");
    require(!classify(Hand{}, 1).valid, "invalid geometry");

    auto relaxed = fist;
    relaxed.landmarks[8] = {0.46f, 0.335f, 0};
    const auto partial = classify(relaxed, 1);
    require(partial.valid && partial.holding && !partial.fist,
            "one uncertain finger only holds a grab");
    relaxed.landmarks[8] = open.landmarks[8];
    require(!classify(relaxed, 1).holding, "an extended finger breaks the hold");
    relaxed.landmarks[8] = relaxed.landmarks[6];
    require(!classify(relaxed, 1).valid, "a zero-length finger segment invalidates the pose");

    auto mixed = open;
    mixed.has_world_landmarks = true;
    mixed.world_landmarks = flipped(fist).landmarks;
    mixed.landmarks[0].x += 0.1f;
    const auto pose = classify(mixed, 1.77f);
    require(pose.fist && !pose.open && pose.normal_z * classify(open, 1).normal_z < -0.99f,
            "world landmarks determine finger curl and orientation");
    require(std::abs(pose.x - 0.52f) < 1e-5f && std::abs(pose.y - 0.56f) < 1e-5f,
            "pointer position uses the original image coordinates");

    auto rotated = fist;
    for (auto& point : rotated.landmarks) {
        const float x = point.x;
        point.x = -point.y;
        point.y = x;
    }
    require(classify(rotated, 1).normal_z * classify(fist, 1).normal_z > 0.99f,
            "in-plane rotation preserves facing");
}

int main() {
    const Hand open = sample(HandShape::open_palm);
    const Hand fist = sample(HandShape::fist);
    test_pose_geometry(open, fist);
    test_grab_timeout(open, fist);
    test_hand_change(open, fist);
    test_controls(open, fist, false);
    test_controls(flipped(open), flipped(fist), true);
    std::cout << "gesture tests passed\n";
}
