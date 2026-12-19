# Changelog

## 0.0.85 — Desktop control declarations

- Declare `VirtualPointer` alongside `WindowBackend` in `window_backend.hpp`. Keep Wayland types, callbacks and connection cleanup in `src/virtual_pointer.cpp`.

## 0.0.84 — Model setup in the README

- Keep the MediaPipe version, model download, verification steps and custom model option together in the main build guide.

## 0.0.83 — Starting pointer and window motion

- Initialize the motion filter and update schedule together. Test that the first position after a tracking gap becomes the new pointer origin without a jump.

## 0.0.82 — Gesture timer resets

- Clear pending holds in one place when control stops or tracking is cancelled. Test that a brief turn interrupts a pending grab without disarming.

## 0.0.81 — First frame setup

- Create the preview and window controller in the same first-frame setup step. The loop reuses the preview for each subsequent frame.

## 0.0.80 — Pointer and window movement

- Set the horizontal and vertical gains once for both cursor movement and dragging. Check that a stationary hand keeps the mirrored pointer still after a move.

## 0.0.79 — Window operations and Hyprland replies

- Separate the window backend interface from gesture handling. Declare Hyprland requests and replies together so their implementations no longer depend on hand tracking.

## 0.0.78 — Camera settings in one header

- Group `--fixed-fps` with the other camera options. Declare `FixedFps` alongside `Camera` in `camera.hpp` and keep Linux device operations in `fixed_fps.cpp`.

## 0.0.77 — Camera status in the capture loop

- Let `Camera` report the negotiated format and actual RGB dimensions. The event loop now asks directly whether camera access was denied.

## 0.0.76 — Setup and validation guide

- Group camera options and window controls in the README. Keep validation goals in the roadmap and version history in the changelog, removing the separate requirements page.

## 0.0.75 — Test registration

- Share the CMake setup for the seven C++ test programs. Keep the existing executable names, test commands and IPC timeout.

## 0.0.74 — Hyprland coordinates

- Let the coordinate parser handle whitespace for cursor positions, window positions and sizes. Keep rejecting extra text after the numbers.

## 0.0.73 — Hand geometry in one file

- Keep the finger and palm calculations together in `src/pose.cpp`. The header now exposes just the `Pose` result and `classify()`.

## 0.0.72 — Adaptive detection timing

- Use the initial search time to schedule the first frame. Test the 100 ms idle interval and the 400 ms full-rate tracking window at their boundaries.

## 0.0.71 — Palm activation after a hand change

- Fix unintended activation when tracking pauses for more than 200 ms just after a hand change. The returning palm must complete a fresh 100 ms hold.

## 0.0.70 — From hand landmarks to window movement

- Add a runnable example and regression test that passes timed hand poses through gesture recognition and window control. It checks grabbing, movement, release and cancellation without a camera or desktop session.

## 0.0.69 — Pointer and drag steps

- Show how hand coordinates turn into pixel steps. Test that large movements finish over several updates without moving twice for the same offset.

## 0.0.68 — Coordinate smoothing

- Use the same smoothing calculation for preview landmarks, cursor positions and window offsets. Keep the measurement history separate for each use.

## 0.0.67 — Hyprland command replies

- Separate reply parsing from command selection. Test which errors allow a retry with the legacy syntax and which errors stop the command.

## 0.0.66 — Consistent hand matching

- Use one rule for left/right changes in gesture control and preview smoothing. Check that uncertain labels preserve the previous hand's history.

## 0.0.65 — Named hand shapes in gesture tests

- Use named examples of an open palm, a fist and the old three-finger pinch so each test shows which hand shape it exercises.

## 0.0.64 — Incremental version updates

- Limit the version macro to `src/settings.cpp` so changing the version alone recompiles one source file per build and relinks WGR.

## 0.0.63 — Finger bend and reach

- Separate the angle and reach calculations in `classify_finger()` and explain how the two measurements determine the finger state.

## 0.0.62 — Hand pose calculations

- Name the finger landmarks, palm orientation threshold and widest fingertip gap in `classify()`. Show how each field of the resulting pose is calculated.

## 0.0.61 — Hand preview coordinates

- Move the coordinate conversion into `preview_point()`. Calculate each landmark's pixel position once per frame and reuse it for both lines and dots.

## 0.0.60 — Reading numeric options

- Move `next_number()` out of the command-line loop. Its parameters show which arguments it reads, which index it advances and what range it accepts.

## 0.0.59 — System call explanations

- Explain how WGR waits for Wayland callbacks, restores the V4L2 camera setting and handles partial Hyprland socket transfers. The runtime logic is unchanged.

## 0.0.58 — Camera loop resources

- Store the window controller and preview directly in `CameraLoop` using `std::optional`. Create each object only when its mode is enabled and the first frame supplies the dimensions.

## 0.0.57 — Explicit gesture states

- Replace the two control flags in `GestureEngine` with one `State` enum. The three cases in `observe()` match the gesture state diagram.
- Check that releasing a grab keeps pointer control armed and that a gap of more than 200 ms cancels the grab before disarming.

## 0.0.56 — Gesture state diagram

- Map the three gesture states to the flags and functions in `GestureEngine`. Explain how release, a brief turn and tracking loss affect an active grab.

## 0.0.55 — Gesture event delivery

- Connect the gesture handler once when creating `GestureEngine`. The camera loop and gesture helpers no longer pass it through every call.
- Check that a fist turn cancels a drag before disarming and that exiting after a timeout does not send a second stop event.

## 0.0.54 — Camera loop readability

- Separate camera setup from the frame loop. Give event handling, frame waits, recognition, gesture delivery and preview drawing their own functions.
- Update the reading guide and include `src/pose.cpp` in the standalone gesture test command.

## 0.0.53 — More responsive movement with uneven frame timing

- Accept pointer and window movement up to 5 ms early while keeping the 30 ms schedule. This avoids waiting another camera frame when updates arrive slightly early.

## 0.0.52 — Faster fist-turn stop

- Reduce the fist-turn hold from 150 ms to 100 ms for both pointer control and window dragging. Activation and grab still take 100 ms, and release takes 60 ms.

## 0.0.51 — Faster open-palm activation

- Reduce the open-palm hold time from 350 ms to 100 ms for both initial activation and reactivation. Keep grab, release and fist-turn timings unchanged.

## 0.0.50 — Clearer gesture logs

- Show `ARMED` after open-palm activation, `DISARMED` after a fist turn and `DISARMED (automatic)` on cancellation. Keep gesture timing and desktop actions unchanged.

## 0.0.49 — Preview hand matching

- Separate single-hand wrist matching from two-hand pairing to make the loop bounds clear and resolve a GCC warning. Keep the existing smoothing rules and tie-breaking order.

## 0.0.48 — Optional fixed camera frame rate

- Add `--fixed-fps` to temporarily disable exposure-driven frame rate changes on the selected V4L2 camera. Verify the setting and restore it on exit if WGR changed it.

## 0.0.47 — Camera buffer lifetime and timing

- Return the SDL camera buffer immediately after a successful conversion. Keep borrowing native RGB24 pixels until the next read.
- Report camera wait time, successful read time and the number of queued frames skipped by WGR in `--stats`.

## 0.0.46 — Window drag performance

- Read the cursor position and focused window in one Hyprland request at grab start and during movement. Verify the window before each move and wait for success before moving the cursor.
- Show average desktop control time per processed frame with `--window-control --stats`. Keep detector timing separate.

## 0.0.45 — Pose implementation

- Move the full hand pose classification into `pose.cpp` while retaining the small inline geometry helpers in `pose.hpp`. Preserve all calculations and public signatures.
- Build the same implementation for the gesture tests and the application.

## 0.0.44 — Named tracking and motion limits

- Name the adaptive inference intervals, smoothing parameters and hand matching limits.
- Name desktop movement intervals, dead zones and displacement limits. Keep all existing values and formulas unchanged.

## 0.0.43 — Named gesture thresholds

- Name the gesture hold durations, tracking timeout, hand identity and palm-facing thresholds.
- Name the finger bend, reach and palm geometry thresholds. Preserve the existing values, comparisons and event order.

## 0.0.42 — Hyprland reply parsing

- Separate reply parsing from window management. Give hexadecimal address validation a named function while preserving the original parsing rules.
- Add parser tests for cursor coordinates, tiled and floating windows, malformed records and windows belonging to WGR itself.

## 0.0.41 — Wayland pointer synchronization

- Separate the synchronization callback, bounded wait and polling of the display socket into named steps. Preserve the 250 ms deadline, read/cancel pairing, error handling and pointer motion requests.

## 0.0.40 — Hyprland IPC

- Separate Unix socket transport from window management, with named steps for connecting, sending and receiving. Preserve the shared 45 ms deadline, reply size limit and error handling.
- Test real local Unix sockets, including complete replies, size limits and a partial reply that times out. Window management and Lua/legacy dispatch remain unchanged.

## 0.0.39 — MediaPipe hand detection

- Separate RGB frame preparation, MediaPipe detection and reading the results.
- Share the checks for all 21 image and world landmarks. Invalid image coordinates still exclude a hand. Invalid world coordinates still allow recognition using image coordinates.

## 0.0.38 — Camera capture

- Separate frame acquisition and RGB conversion in `Camera::read()`. Keep the native dimensions, frame queue limit and recovery from damaged frames.
- Make the frame rate comparison explicit when native camera modes have equal pixel counts.

## 0.0.37 — Preview hand tracking

- Separate matching hands across frames from smoothing their image landmarks. Keep the existing matching thresholds and smoothing formula.
- Test nearby wrists, a new hand entering the frame and preservation of world coordinates.

## 0.0.36 — Startup and camera loop

- Separate startup mode selection from the camera loop. Move the detector self-test, camera format output and gesture logging into named functions.
- Check that the command-line parser accepts `--window-control --stats` without requiring a live Hyprland session.

## 0.0.35 — Pointer and window movement

- Separate pointer movement, grab setup and window movement in `WindowControl`. Release and cancellation still share the same cleanup.
- Test that a grab without a target leaves other windows alone and pointer movement resumes after release.

## 0.0.34 — Gesture processing

- Split hand tracking checks, activation, fist turns, pointer movement and dragging into small functions. Keep the same timing and event order.
- Test the 350 ms activation threshold and how hand label confidence affects a grab.

## 0.0.33 — Hand pose classification

- Separate single-frame hand geometry in `pose.hpp` from gesture timing and events in `gestures.hpp`. Keep the same thresholds and calculations.
- Test uncertain fingers, invalid joints and the use of world and image landmarks.

## 0.0.32 — Frame statistics

- Move FPS and inference timing calculations out of the camera loop. Keep the existing `--stats` and `--frames` output.
- Test interval reporting and totals with and without detector runs.

## 0.0.31 — Changes since 0.0.12

- Smooth pointer and window movement independently of gesture recognition and account for the camera aspect ratio.
- Replace the three-finger grab with a closed fist. Turn the back of the fist toward the camera to stop control.
- Float a tiled window during a grab and restore tiling on release. Keep previously floating windows floating.
- Capture full native frames by default and skip frames that fail RGB conversion.
- Move command-line settings out of the camera loop and update the code and gesture guides.
- Use the CMake project version in `wgr --help`. The version advances by 19 to count the 18 preceding commits since 0.0.12 and this one. Those earlier builds still report 0.0.12.

## 0.0.12 — Three-finger grab

- Replace five-finger gather with thumb/index/middle tripod and a separate extended ring or little finger.
- Fist recognition no longer depends on the grab-distance heuristic; keep cancellation priority and separate entry/hold thresholds.
- Add synthetic regression tests for two/five-finger poses, fist exclusion, hysteresis and rotation/scale.
- No new dependencies. Live camera validation pending.

## 0.0.11 — Native pointer focus

- Use relative virtual-pointer events for free cursor movement instead of IPC warps.
- Synchronize pending pointer motion before selecting the focused floating window; retain IPC for dragging.
- Add native libwayland-client dependency and vendored protocol XML. No button injection or global focus configuration changes.
- Live compositor validation pending.

## 0.0.10 — HD capture and sensitivity

- Request 1280x720 at 30 FPS by default and report actual RGB dimensions.
- Make the preview resizable; add `--gain` to configure pointer and window movement sensitivity independently of capture resolution.
- Actual camera modes and performance require hardware validation.

## 0.0.9 — Five-finger grab and cursor

- Replace pinch with five-finger gather and palm-center pointer motion.
- Move real cursor along with grabbed floating window; check pointer is inside target.
- Report IPC permission errors explicitly; no privilege escalation or additional dependency.
- Native drag icon and live validation pending.

## 0.0.8 — Experimental window control

- Added an opt-in headless Hyprland backend over a bounded Unix socket request.
- Pinch moves the focused floating window with bounded relative motion; loss, release or focus change stops it.
- Added compositor-independent action routing tests. No additional library or root privileges.
- Live compositor validation pending.

## 0.0.7 — Gesture engine

- Added geometric open-palm, fist and pinch recognition using existing MediaPipe landmarks.
- Added arming, disarming, pinch begin/update/end/cancel, hysteresis and tracking-loss cancellation.
- Added optional terminal gesture diagnostics and dependency-free gesture tests.
- No new dependencies, no desktop input yet. Live gesture validation pending.

## 0.0.6 — Adaptive tracking

- Keep the 30 FPS camera request; reduce no-hand inference to at most 10 Hz and restore full rate while hands are visible.
- Add speed-adaptive normalized landmark smoothing, two-hand matching and loss/gap resets.
- Add separate inference throughput diagnostics and `--full-rate` / `--raw` switches.
- Add dependency-free C++ tracking tests.
- Application tested by the project owner; detailed performance measurements not reported.

## 0.0.5 — Minimal camera pipeline

- Removed direct OpenCV dependency; SDL3 now provides camera capture, RGB conversion and optional preview.
- Request 30 FPS, discard queued stale frames and use a software renderer for the minimal preview.
- Moved FPS and inference diagnostics to optional terminal output.
- Added camera enumeration and a packed/padded RGB smoke test.
- Build and real-world performance validation pending.

## 0.0.4 — Native MediaPipe migration

- Replaced both OpenCV DNN ONNX pipelines and custom ROI math with MediaPipe VIDEO mode.
- Added normalized and world landmarks, handedness, one-hand default and optional second hand.
- Added pinned native SDK bootstrap, optional preview-free build and a model smoke test.
- Default Release builds; performance and live validation pending.

## 0.0.3 — Hand pose prototype

- Added oriented hand crop, ONNX hand landmarks, inverse coordinate mapping and skeleton rendering.
- Added palm-only fallback and clearer missing-model errors.
- Build and inference verification pending.

## 0.0.2 — Palm detection prototype

- Added ONNX palm inference, anchor decoding, non-maximum suppression and visualization.
- Added model download instructions and camera-only mode.
- Build and inference confirmed by the project owner.

## 0.0.1 — Camera prototype

- Added CMake build configuration and a C++23 camera wrapper.
- Added local webcam preview with resolution, measured FPS and camera options.
- Camera preview confirmed by the project owner on OpenCV 5.1.0.

## Unreleased

- Added bounded headless camera diagnostics, backend fallback and clearer capture warnings.
- Avoid repeated unsupported window visibility queries.

- Established project vision, proposed architecture and development roadmap.
- Documented planned gestures, requirements and compatibility research.
- Added contribution and issue templates.

No software release has been published.
