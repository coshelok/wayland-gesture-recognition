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

int main() {
    wgr::TrackingRate rate;
    require(rate.due(0), "first frame");
    rate.observed(0, false);
    require(!rate.due(33) && rate.due(100), "idle rate");
    rate.observed(100, true);
    require(rate.due(133) && rate.due(499), "active rate");
    rate.observed(499, false);
    require(!rate.due(510) && rate.due(599), "return to idle");
    wgr::TrackingRate full(false);
    full.observed(0, false);
    require(full.due(1), "full rate override");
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
