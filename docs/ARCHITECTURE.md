# Architecture

## How WGR works

WGR reads an image from the webcam, finds the hand and its 21 landmarks (joint positions), recognizes the gesture and optionally moves the desktop cursor or a window.

```mermaid
flowchart TD
    A[SDL3 camera] --> B[RGB24 frame]
    B --> C[MediaPipe Hand Landmarker]
    R[Adaptive inference rate] --> C
    C --> D[Raw hand landmarks]
    D --> E[Gesture engine]
    D --> F[Optional preview smoothing]
    B --> G[SDL3 preview]
    F --> G
    E --> H[Gesture events]
    H --> I[Optional terminal log]
    H --> J[Window controller - opt-in]
    J --> K[Motion smoothing and limits]
    K --> L[Wayland virtual pointer]
    K --> M[Hyprland IPC]
```

All of these steps currently run in the main loop, not in separate worker threads or a background daemon. There is no general action router, Qt settings UI or portal/libei backend yet.

## Source files

The `src/` directory contains C++ implementations. The `include/wgr/` directory contains header files (`.hpp`): declarations, shared data types and, for some modules, the implementation itself.

| File | What it does |
|---|---|
| [src/main.cpp](../src/main.cpp) | Starts the application, reads frames, calls the detector, dispatches events and updates the preview and statistics. |
| [frame_stats.hpp](../include/wgr/frame_stats.hpp) | Counts processed frames and detector runs separately. Prints interval statistics for `--stats` and a summary when `--frames` is reached. |
| [src/settings.cpp](../src/settings.cpp), [settings.hpp](../include/wgr/settings.hpp) | Parse command-line options and store application settings. |
| [src/camera.cpp](../src/camera.cpp), [camera.hpp](../include/wgr/camera.hpp) | Select and open a webcam, discard stale frames and convert images to RGB24. |
| [src/fixed_fps.cpp](../src/fixed_fps.cpp) | Implements `FixedFps` from `camera.hpp`. It temporarily disables exposure-driven frame rate changes when requested. |
| [frame.hpp](../include/wgr/frame.hpp) | Shared image and point data types. |
| [src/hand_landmarker.cpp](../src/hand_landmarker.cpp), [hand_landmarker.hpp](../include/wgr/hand_landmarker.hpp) | Wrap the native MediaPipe C API and return hand landmarks. |
| [tracking.hpp](../include/wgr/tracking.hpp) | `TrackingRate` schedules detector runs. `LandmarkFilter` matches hands across frames and smooths image landmarks for the preview. |
| [src/pose.cpp](../src/pose.cpp), [pose.hpp](../include/wgr/pose.hpp) | Reads the landmarks of one hand in one frame to determine finger positions, palm orientation and pointer coordinates. |
| [gestures.hpp](../include/wgr/gestures.hpp) | Tracks poses across frames, checks hold times and emits gesture events. |
| [window_control.hpp](../include/wgr/window_control.hpp) | Translate gesture events into pointer and window movement. |
| [window_backend.hpp](../include/wgr/window_backend.hpp) | Define the window identity and desktop operations shared by Hyprland and the test backend. Declare the virtual pointer used by Hyprland. |
| [src/hyprland.cpp](../src/hyprland.cpp) | Check window identity and move or float windows. |
| [src/hyprland_ipc.cpp](../src/hyprland_ipc.cpp), [hyprland_ipc.hpp](../include/wgr/hyprland_ipc.hpp) | Declare the request and reply functions in the header. Send commands and read replies over the Unix socket in the source file. |
| [src/hyprland_reply.cpp](../src/hyprland_reply.cpp) | Parse and validate window records and cursor coordinates from Hyprland replies. |
| [src/virtual_pointer.cpp](../src/virtual_pointer.cpp) | Implement `VirtualPointer` and manage its Wayland connection. Only this file needs the Wayland protocol headers. |
| [src/preview.cpp](../src/preview.cpp), [preview.hpp](../include/wgr/preview.hpp) | Draw the camera image and hand skeleton in an optional SDL3 window. |
| [tests/](../tests/) | Independent tests for frame statistics, tracking, gestures, window-control logic, Unix socket exchange and Hyprland reply parsing. |
| [CMakeLists.txt](../CMakeLists.txt) | Configure dependencies, build the executable and register tests. |

## Reading the code for the first time

Start with `main()` at the bottom of [src/main.cpp](../src/main.cpp). It selects a mode based on the command-line options. The `--camera-only` mode calls `run_camera()` with a null detector. Normal recognition creates a hand detector first. The `--self-test` mode tests the detector on blank frames without opening a camera.

Try following `wgr --fps 30 --stats` through [`parse_arguments()`](../src/settings.cpp). The loop starts at `argv[1]`, which holds `--fps`. The function `next_number()` takes the loop index by reference and advances it to `argv[2]`. Then `parse_int()` checks that `30` is a whole number between 1 and 240. The loop advances once more to `argv[3]` and reads `--stats`.

`run_camera()` opens the camera, applies the optional fixed FPS setting and starts `CameraLoop::run()`. The loop keeps the gesture timers, previous hand positions and statistics between frames. Follow one pass through `run()` in [src/main.cpp](../src/main.cpp).

1. `poll_events()` checks for a quit request, camera removal or loss of permission. Each of these cancels active gestures before leaving the loop.
2. `camera_.read()` tries to get an image. If no image is ready, the loop checks for tracking loss and calls `wait_for_frame()` before trying again.
3. `setup_first_frame()` reports the image dimensions and creates the preview or window controller if enabled. Both need the actual frame size.
4. `recognize_hands()` checks whether the detector is due. It passes raw landmarks to `gestures_.observe()`.
5. If the preview exists, `preview_->draw()` draws the frame and the latest hand positions. The loop records statistics and checks the frame limit.

`CameraLoop` stores the window controller and preview in two `std::optional` members. Both start empty because the frame dimensions are unknown. On the first usable frame, `emplace()` constructs each enabled object directly inside the loop. Later frames reuse it. When the loop goes out of scope, even after an exception, C++ destroys the objects before the camera closes and SDL shuts down.

The `CameraLoop` constructor gives `GestureEngine` one function to call for every event. The engine stores it as `emit_`. Whenever you see `emit_(...)` in [gestures.hpp](../include/wgr/gestures.hpp), follow the event to `CameraLoop::handle_gesture()` for desktop control and logging. The same function handles events from a new observation, a timeout (`tick()`) or a forced stop (`cancel()`).

To follow a fist grab from detection to desktop movement, start inside `recognize_hands()`. The [gesture state diagram](GESTURES.md#gesture-states) shows when `GestureEngine` changes the value of `state_`.

1. In [src/pose.cpp](../src/pose.cpp), `classify()` checks whether all four non-thumb fingers are curled in the current frame.
2. In `gestures.hpp`, `GestureEngine::observe()` checks which hand is in view. Once control is armed, `handle_turn()` can pause or stop motion. Otherwise `update_pointer()` starts a grab after 100 ms of a closed fist, and `update_grab()` handles movement and release on subsequent frames.
3. In `window_control.hpp`, `WindowControl::on_event()` routes free pointer movement to `move_pointer()`. For a grab, `begin_grab()` selects the window, `move_window()` applies each movement and `finish_grab()` asks the backend to restore any temporary change to floating mode.

For a shorter example, open [tests/gesture_control.cpp](../tests/gesture_control.cpp). It connects `GestureEngine` to `WindowControl` and supplies hand positions directly. Follow the timestamps in `main()` to see which frame starts a grab, which moves the window and which releases it. The [testing guide](GESTURES.md#testing) shows how to run it without a camera.

## Important implementation details

- SDL3 camera capture defaults to the highest native pixel count. The frame rate closest to the requested FPS breaks ties. Explicit dimensions request a scaled output.
- With `--fixed-fps`, [`FixedFps::enable()`](../src/fixed_fps.cpp) looks for a single open video device in `/proc/self/fd` and checks its capture capability and name against the SDL camera. SDL indices can differ from Linux device numbers. If the [V4L2 auto-exposure priority control](https://docs.kernel.org/userspace-api/media/v4l/ext-ctrls-camera.html) allows auto-exposure to lower the frame rate, WGR sets it to zero. The destructor uses a duplicate descriptor to restore the setting on the same device before SDL closes the camera.
- `Camera::read()` skips up to eight older frames when newer ones are queued. It returns an `RgbFrame` whose pixels remain valid until the next read or camera destruction. Native RGB24 pixels belong to SDL. For other formats, WGR converts the image at the same dimensions into its own buffer and immediately releases the original to SDL. An empty queue or a failed conversion returns an empty frame so the loop can still check for tracking loss.
- MediaPipe runs locally in VIDEO mode on the CPU. Input timestamps increase monotonically. In `HandLandmarker::detect()`, `create_image()` removes row padding when needed. After detection, `read_hands()` copies the results before MediaPipe releases its memory.
- Each hand needs 21 valid image landmarks in normalized coordinates. A second set of 21 landmarks in meters is optional. If those world landmarks are missing or invalid, WGR uses the image coordinates for pose recognition.
- Adaptive inference searches at up to 10 Hz when no hand is detected, runs on received frames while a hand is detected and keeps full-rate inference for 400 ms after loss. This does not change the physical camera rate.
- Pose classification uses raw landmarks. The preview and desktop controls keep separate histories but share [`smooth_coordinate()`](../include/wgr/tracking.hpp). It moves partway from the previous coordinate toward the new measurement. For example, a weight of 0.25 moves 10 toward 30 by 5, giving 15. `motion_alpha()` increases the weight for faster motion to reduce lag. This is a speed-adaptive exponential moving average (EMA).
- In [`Preview::draw()`](../src/preview.cpp), `preview_point()` converts each hand landmark to a pixel position. For a 641-pixel-wide frame, X ranges from 0 to 640. A landmark at `x = 0.25` appears at pixel 160, or at pixel 480 when mirrored. The lines and dots use the same array of 21 positions.
- MediaPipe can return hands in a different order between frames. For one hand, `closest_wrist()` finds the nearest compatible wrist in the previous frame. For two, `match_hands()` compares pairs so each previous wrist can match only once. `smooth_hand()` smooths the 21 image landmarks of a matched hand. A new hand starts with its measured coordinates.
- Preview smoothing and gesture control both check wrist distance and call [`Hand::handedness_changed()`](../include/wgr/hand_landmarker.hpp). A left/right change counts only when both labels are present and both scores exceed 0.8. This keeps a drag active when one frame has an uncertain label.
- Gesture events carry a gesture type, phase, timestamp and, when relevant, position, displacement and palm-facing value. Only one hand can control input. For timing and orientation thresholds, see `GestureEngine`. For the geometry calculations and thresholds, follow `classify()` and `classify_finger()` in [src/pose.cpp](../src/pose.cpp).
- The window controller is independent of the compositor implementation. The Hyprland backend currently uses the Wayland virtual pointer for free cursor movement and native Hyprland IPC for window dragging and cursor movement during a drag.
- `WindowControl::accept_move()` ignores motion inside the dead zone and schedules moves 30 ms apart. A frame up to 5 ms early can move the pointer or window immediately. The next interval starts at the scheduled time for an early move and at the actual sample time for a late move. This prevents a series of early frames from steadily increasing the command rate.
- During a drag, WGR reads the cursor and active window together using a [Hyprland batch request](https://github.com/hyprwm/Hyprland/blob/v0.57.2/src/ipc/s1/S1.cpp#L117-L171). An explicit `unknown request` switches back to separate queries. A timeout or invalid reply stops the drag. WGR verifies window identity and floating mode before moving the window, then moves the cursor only if the window move succeeded.
- [`hyprland_request()`](../src/hyprland_ipc.cpp) gives the entire exchange 45 ms to connect, send the command and receive the reply. A [socket hangup](https://man7.org/linux/man-pages/man2/poll.2.html) can leave unread data. `read_reply()` collects those last bytes before treating a zero-byte read as the end of the reply. The IPC module owns the socket. `hyprland.cpp` handles window policy and chooses between Lua and legacy commands.
- When a grab starts, [`focused_floating()`](../src/hyprland.cpp) waits for Wayland to process earlier pointer movements. It then asks Hyprland for the cursor position through IPC. [`wait_for_sync()`](../src/virtual_pointer.cpp) uses a 250 ms deadline. The [Wayland client API](https://wayland.freedesktop.org/docs/html/apb.html) separates reading events into a queue from dispatching them to callbacks. The sync callback sets `completed` to `true`.
- [`parse_dispatch_reply()`](../src/hyprland_reply.cpp) classifies Hyprland's response to a desktop command. While the command syntax is unknown, `dispatch()` tries Lua first. Only an unsupported dispatcher triggers a second attempt with the legacy syntax. WGR remembers the first successful syntax for the rest of the session.
- All desktop input is opt-in. The preview is disabled in window-control mode so it does not steal focus. There is no simulated mouse-button drag.

## Dependencies and limitations

C++23, CMake/Ninja, SDL3, native MediaPipe Tasks C API and Wayland client/protocol tools are the current build stack. OpenCV, Python, ONNX, Qt and libei are not required by the current application. The preview can be excluded at build time.

The main loop is synchronous. Actual camera FPS, inference FPS, CPU/RAM use, dispatch latency and live compositor behavior still need measurement. See [Compatibility](COMPATIBILITY.md) and [Roadmap](../ROADMAP.md) for limitations and future plans.
