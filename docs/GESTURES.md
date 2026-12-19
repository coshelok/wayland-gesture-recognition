# Gestures

WGR uses an open palm and a closed fist for desktop control. These gestures replace the earlier pinch, five-finger gather and three-finger grab prototypes.

## Quick start

Run `./build/wgr --gestures` to see recognition events without controlling the desktop. Use `--gesture-updates` to also log continuous motion events. Actual desktop input requires `./build/wgr --window-control` in a compatible Hyprland session.

| What to do | Result | Hold time |
|---|---|---|
| Show an open palm toward the camera | Arm gesture control and set the reference palm orientation | 100 ms |
| Move a relaxed or open hand | Move the pointer while armed and not grabbing | Continuous |
| Close the four non-thumb fingers into a fist | Begin a grab; move the focused window if the pointer is inside it | 100 ms |
| Move the closed fist | Update the grab displacement | Continuous |
| Open or relax the fist | Release the grab and resume free pointer control | 60 ms outside the holding pose |
| Turn the closed fist so the back faces the camera | Cancel the grab and disarm | 100 ms |

The hold times are minimum durations evaluated on detected frames, not guarantees of end-to-end response time. During a fist turn, movement pauses. To resume control after disarming, show your open palm to the camera again.

Pointer and window movement follow a 30 ms schedule. WGR accepts a movement sample up to 5 ms early to accommodate uneven camera timing. For example, an update arriving after 29 ms can move the window immediately. WGR only sends motion based on detected hand positions.

Each update can move up to 80 logical pixels per axis. Suppose the hand requests a horizontal drag of 120 pixels. WGR moves the window by 80 pixels first. If the next eligible update still requests 120 pixels from the grab origin, WGR subtracts the 80 pixels already moved and sends the remaining 40.

A focused tiled window is temporarily made floating on grab. Release or cancellation attempts to return it to tiling. An already floating window remains floating. Applied movement is not undone. This is not a native mouse-button drag; no button press or cursor icon change is injected.

## Gesture states

Start at **Disarmed**. Follow the arrows to see why opening your hand after a grab lets you keep moving the pointer, while turning your fist stops control.

```mermaid
stateDiagram-v2
    [*] --> Disarmed
    Disarmed --> Pointer : Open palm for 100 ms
    Pointer --> Grabbing : Closed fist for 100 ms
    Grabbing --> Pointer : Relax fist for 60 ms
    Pointer --> Disarmed : Turn for 100 ms or lose tracking
    Grabbing --> Disarmed : Turn for 100 ms or lose tracking
```

[`GestureEngine`](../include/wgr/gestures.hpp) stores the current state in `state_`. The `switch` in `observe()` selects one function for each state. Both `State::pointer` and `State::grabbing` keep control armed, so `armed()` returns `true` in either state.

| Value of `state_` | Function to read |
|---|---|
| `State::disarmed` | `update_activation()` waits for an open palm. |
| `State::pointer` | `update_pointer()` sends a pointer update or starts a grab. |
| `State::grabbing` | `update_grab()` updates the grab or releases it. |

While armed, `observe()` checks `handle_turn()` before updating the pointer or grab. A sideways fist pauses motion immediately. Hold the back of your fist toward the camera for 100 ms to disarm. Turn it back sooner to resume the same grab.

An observation with no hand cancels the grab immediately. If observations stop arriving, `tick()` cancels the grab once the gap exceeds 200 ms.

## How recognition works

MediaPipe provides 21 points for each hand. For each frame, `classify()` in [src/pose.cpp](../src/pose.cpp) uses 3D world landmarks when available. Otherwise it corrects image landmarks for the camera aspect ratio. It examines the four non-thumb fingers using the angle at the middle joint and the ratio of fingertip reach to finger-base reach from the wrist.

- Open palm: all four fingers are extended and fingertip spread exceeds 0.45 palm widths.
- Fist: all four non-thumb fingers are curled.
- Holding pose: at least three fingers are curled and none are classified as extended. This tolerates one uncertain finger during a drag.
- Palm orientation: the cross product of wrist-to-index-base and wrist-to-little-finger-base vectors defines a normal to the palm plane. Its normalized Z component is compared with the sign recorded when arming.
- Pointer position: average image position of the wrist and four finger bases (landmarks 0, 5, 9, 13 and 17).

[`classify_finger()`](../include/wgr/pose.hpp) checks two measurements. A straight finger has a bend cosine close to −1 because the directions from the middle joint to the base and to the tip are opposite. Reach compares the distances from the wrist to the tip and to the base. For example, 12 cm divided by 8 cm gives a reach ratio of 1.5. An extended finger needs both a straight shape and enough reach. A sharp bend or a short reach can each indicate a curled finger.

To calculate fingertip spread, `classify()` measures the three distances between the tips of the thumb, index finger and middle finger. It divides the widest gap by the palm width, measured between the bases of the index and little fingers. A gap of 6 cm across a palm 10 cm wide gives a spread of 0.6.

Arming requires an open palm with absolute normal Z of at least 0.4. Holding with relative facing below 0.25 freezes movement; a reversed fist with facing at most -0.4 can disarm. The thresholds are heuristics, not calibrated model-confidence scores, and need live camera validation.

## Events and safety

The terminal shows `ARMED` once the open palm has been held for 100 ms. Turning the fist to stop produces `DISARMED`. Tracking loss or another cancellation produces `DISARMED (automatic)`. If either happens during a drag, `GRAB CANCEL` comes first so the window controller can restore the original floating state. With `--gestures` alone these messages describe the recognition state. Desktop input requires `--window-control`.

Internally, `GestureEngine` in [gestures.hpp](../include/wgr/gestures.hpp) uses the END phase for a completed activation or deliberate stop and CANCEL for a forced stop. Grab offsets are relative to the start of the grab. Image coordinates are normalized and unmirrored. Display and desktop motion handle mirroring separately.

Tracking loss, multiple hands, invalid geometry, a large wrist jump, a confident handedness change or a gap over 200 ms cancels active input and disarms. The backend also stops a drag if window identity, focus or IPC checks fail. Window restoration is best-effort, particularly if the compositor disconnects or the process is interrupted.

Only one control hand is supported. Two hands can be displayed with `--hands 2` but cannot be used for desktop control.

## Testing

Start with [tests/gesture_control.cpp](../tests/gesture_control.cpp) to follow one drag from start to finish. [`sample()`](../tests/sample_hand.hpp) supplies 21 landmarks for each hand. The gesture engine sends events to the window controller. [`FakeWindow`](../tests/fake_window.hpp) records the commands in memory. With mirroring and smoothing off, moving the fist by 0.05 frame widths at a gain of 1000 moves the test window 50 pixels to the right.

Run the example with a C++23 compiler. It needs no camera, model or Hyprland session.

```sh
c++ -std=c++23 -O2 -Iinclude tests/gesture_control.cpp src/pose.cpp -o /tmp/wgr-gesture-control
/tmp/wgr-gesture-control
```

In [tests/gestures.cpp](../tests/gestures.cpp), `test_pose_geometry()` checks individual shapes, including the old three-finger pinch. `test_controls()` feeds a sequence of timed poses to the gesture engine.

```sh
c++ -std=c++23 -O2 -Iinclude tests/gestures.cpp src/pose.cpp -o /tmp/wgr-gesture-test
/tmp/wgr-gesture-test
```

For the complete registered test suite, use `ctest --test-dir build --output-on-failure` after building.

## Not implemented yet

Workspace swipes, scrolling, clicking, window resizing, two-hand zoom, configurable gesture bindings and user calibration are future features, not available controls.
