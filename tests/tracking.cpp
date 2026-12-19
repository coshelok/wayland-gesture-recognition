#include <wgr/tracking.hpp>
#include <iostream>
#include <cstdlib>

void require(bool ok, const char* message) {
    if (!ok) {
        std::cerr << message << '\n';
        std::exit(1);
    }
}

wgr::Hand hand(float x, const char* handedness = "Left") {
    wgr::Hand sample_hand;
    for (auto& p : sample_hand.landmarks) {
        p.x = x;
    }
    sample_hand.handedness = handedness;
    sample_hand.handedness_score = 0.99f;
    return sample_hand;
}

void test_smoothing_weight() {
    require(wgr::smooth_coordinate(10, 30, 0.25f) == 15, "move a quarter of the distance");
    require(wgr::smooth_coordinate(30, 10, 0.25f) == 25, "smooth decreasing coordinates too");
    require(wgr::smooth_coordinate(10, 30, 1.0f) == 30, "full weight follows the measurement");
}

void test_uncertain_handedness() {
    wgr::LandmarkFilter filter;
    std::vector<wgr::Hand> hands{hand(0.20f, "Left")};
    filter.update(hands, 0);

    hands = {hand(0.21f, "Right")};
    hands[0].handedness_score = 0.8f;
    filter.update(hands, 33);
    require(hands[0].landmarks[0].x < 0.21f, "the current label must score above 0.8");

    hands = {hand(0.22f, "Left")};
    filter.update(hands, 66);
    require(hands[0].landmarks[0].x < 0.22f, "the previous label must also score above 0.8");

    hands = {hand(0.23f, "Right")};
    filter.update(hands, 99);
    require(hands[0].landmarks[0].x == 0.23f, "a confident hand change starts fresh");
}

void test_nearby_hands() {
    wgr::LandmarkFilter filter;
    std::vector<wgr::Hand> hands{hand(0.20f, ""), hand(0.24f, "")};
    filter.update(hands, 0);

    // Both wrists are closer to 0.24. The second hand is the better match for it.
    hands = {hand(0.23f, ""), hand(0.245f, "")};
    filter.update(hands, 33);
    require(hands[0].landmarks[0].x < 0.23f && hands[1].landmarks[0].x > 0.24f &&
                hands[1].landmarks[0].x < 0.245f,
            "choose the best pair of matches together");
}

void test_new_hand() {
    wgr::LandmarkFilter filter;
    std::vector<wgr::Hand> hands{hand(0.30f)};
    filter.update(hands, 0);

    hands = {hand(0.301f, "Right"), hand(0.32f)};
    hands[1].has_world_landmarks = true;
    hands[1].world_landmarks[0].x = 0.05f;
    filter.update(hands, 33);
    require(hands[0].landmarks[0].x == 0.301f, "a new right hand cannot inherit the left wrist");
    require(hands[1].landmarks[0].x > 0.30f && hands[1].landmarks[0].x < 0.32f,
            "the left hand keeps its history after changing index");
    require(hands[1].world_landmarks[0].x == 0.05f, "world coordinates stay unchanged");
}

void test_one_remaining_hand() {
    wgr::LandmarkFilter filter;
    std::vector<wgr::Hand> hands{hand(0.20f, ""), hand(0.30f, "")};
    filter.update(hands, 0);

    hands = {hand(0.29f, "")};
    filter.update(hands, 33);
    require(hands[0].landmarks[0].x > 0.29f && hands[0].landmarks[0].x < 0.30f,
            "the remaining hand follows the closer second wrist");
}

void test_equal_distance() {
    wgr::LandmarkFilter filter;
    std::vector<wgr::Hand> hands{hand(0.5f, "")};
    filter.update(hands, 0);

    // Both wrists are exactly 1/64 away. Only the second inherits the history on a tie.
    hands = {hand(0.484375f, ""), hand(0.515625f, "")};
    filter.update(hands, 33);
    require(hands[0].landmarks[0].x == 0.484375f && hands[1].landmarks[0].x > 0.5f &&
                hands[1].landmarks[0].x < 0.515625f,
            "equal distances preserve the original pairing order");
}

void test_tracking_rate() {
    wgr::TrackingRate rate;
    require(rate.due(0), "first frame");
    rate.observed(0, false);
    require(!rate.due(99) && rate.due(100), "search every 100 ms while idle");
    rate.observed(100, true);
    require(rate.due(133), "track on the next frame");
    rate.observed(499, false);
    require(rate.due(500), "track through 400 ms after the last visible hand");
    require(!rate.due(501) && rate.due(599), "return to idle");

    wgr::TrackingRate full(false);
    full.observed(0, false);
    require(full.due(1), "full rate override");
}

int main() {
    test_tracking_rate();
    test_smoothing_weight();
    test_uncertain_handedness();
    test_nearby_hands();
    test_new_hand();
    test_one_remaining_hand();
    test_equal_distance();
    wgr::LandmarkFilter filter;
    std::vector<wgr::Hand> hands{hand(0.2f)};
    filter.update(hands, 0);
    hands = {hand(0.21f)};
    filter.update(hands, 33);
    require(hands[0].landmarks[0].x > 0.2f && hands[0].landmarks[0].x < 0.21f, "smooth small motion");
    hands = {hand(0.4f)};
    filter.update(hands, 66);
    require(hands[0].landmarks[0].x > 0.38f, "responsive fast motion");
    hands.clear();
    filter.update(hands, 99);
    hands = {hand(0.41f)};
    filter.update(hands, 132);
    require(hands[0].landmarks[0].x == 0.41f, "reset on loss");
    hands = {hand(0.2f), hand(0.7f, "Right")};
    filter.update(hands, 400);
    hands = {hand(0.71f, "Right"), hand(0.21f)};
    filter.update(hands, 433);
    require(hands[0].landmarks[0].x > 0.7f && hands[0].landmarks[0].x < 0.71f &&
                hands[1].landmarks[0].x > 0.2f && hands[1].landmarks[0].x < 0.21f,
            "match reordered hands");
    hands = {hand(0.72f, "Right")};
    filter.update(hands, 700);
    require(hands[0].landmarks[0].x == 0.72f, "reset after long gap");
    std::cout << "tracking tests passed\n";
}
