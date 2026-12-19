# Wayland Gesture Recognition (WGR)

Camera-based, touchless input for Wayland desktops, written in C++.

> Window control is experimental and currently supports Hyprland only. Close your fist to drag a window and turn the back of your fist toward the camera to stop. Live validation is pending.

## How it works

SDL3 captures a camera frame, MediaPipe finds 21 landmarks per hand, and WGR turns those positions into gesture events. By default the application only displays the camera and skeleton. Desktop control is experimental and must be explicitly enabled.

New to the code? The [reading guide](docs/ARCHITECTURE.md#reading-the-code-for-the-first-time) follows one camera frame through `CameraLoop::run()` and traces a fist grab to the desktop.

## Build and run (Linux x86_64)

Install a C++23 compiler, CMake 3.20+, Ninja, SDL3 3.2+, Wayland client library and scanner, pkg-config, Bash, curl, unzip and sha256sum.

On Arch Linux install `sdl3` (plus build tools if missing):

```sh
sudo pacman -S --needed sdl3 wayland pkgconf gcc cmake ninja curl unzip
```

```sh
git clone https://github.com/coshelok/wayland-gesture-recognition.git
cd wayland-gesture-recognition
bash scripts/setup_mediapipe.sh
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
./build/wgr --self-test
./build/wgr
```

If you already cloned the repository, run the commands from its root and skip the first two lines. Run `./build/wgr --help` to see the build version and command-line options. The [CMake project](CMakeLists.txt) defines the source version.

The bootstrap extracts a pinned native MediaPipe library from the official Linux wheel, checks its SHA-256, downloads matching C API headers and the official model bundle. Python, pip, Bazel and ONNX are not needed at runtime or for this bootstrap. The prebuilt SDK targets Linux x86_64 with glibc 2.28+; system shared library dependencies may still be required.

By default WGR selects the native camera mode with the most pixels, preferring the closest rate to 30 FPS (or `--fps`) at that resolution. If the camera lists no modes, SDL selects a native format. WGR converts the full frame to RGB24 at the captured dimensions without cropping or resizing. Resizing the preview only changes its display size. Explicit `--width` or `--height` overrides native mode and lets SDL scale the output. An omitted dimension in this mode defaults to 1280 wide or 720 high. Real processed FPS depends on camera, inference and preview speed. The resizable preview shows only camera and skeleton. Use `--width 640 --height 480` for lower capture cost, or `--width 1920 --height 1080` to request Full HD. Camera resolution does not necessarily change physical field of view. Actual RGB frame dimensions are reported at startup. Use `--stats` for terminal diagnostics and `--list-cameras` to enumerate devices. One hand is tracked by default; use `--hands 2` for two. Use `--camera-only` to skip inference, `--headless --stats --frames 300` to diagnose capture and inference without a window, or `--model PATH` for a custom compatible task bundle. Preview mirroring does not alter the raw landmarks used for pose recognition; `--no-mirror` also reverses the default horizontal desktop-motion convention. Press Q or Escape to exit the preview.

### Keep the camera frame rate steady in low light

If capture falls from 30 to 15 FPS in dim light and `Wait/frame` increases, try running WGR with `--fixed-fps`.

```sh
./build/wgr --window-control --fixed-fps --stats
```

`--fps 30` requests a camera rate. On supported Linux cameras, `--fixed-fps` additionally sets the [V4L2 dynamic frame rate control](https://docs.kernel.org/userspace-api/media/v4l/ext-ctrls-camera.html) to zero. Automatic exposure can still adjust brightness within the frame interval. The image may look darker in low light. Actual throughput still depends on the camera and processing time.

WGR leaves this device setting alone unless you pass the flag. If WGR changes it, WGR restores it on normal exit, including Ctrl+C with SDL's default signal handling. Unplugging the camera or killing the process can prevent restoration. The flag requires SDL's V4L2 driver and a camera with `exposure_dynamic_framerate`. If SDL selects another driver, try `SDL_CAMERA_DRIVER=v4l2 ./build/wgr --fixed-fps --stats`. Use `--list-cameras` with the same driver to check camera indices.

### Adaptive tracking

Camera capture still requests 30 FPS. With no detected hands, MediaPipe runs at up to 10 Hz (actual rate depends on frame timing); with a detected hand it runs on every received frame, with a 400 ms grace period after loss. This does not reduce the camera's physical frame rate. A speed-adaptive EMA smooths normalized landmarks, with wrist/handedness matching for up to two hands. The filter resets on loss or gaps over 200 ms; world landmarks remain raw. This is a lightweight heuristic, not persistent hand identity tracking.

Use `--full-rate` to disable adaptive inference and `--raw` to disable smoothing of preview landmarks and pointer/window motion. Pose recognition and cancellation always use raw landmarks. `--stats` reports camera-loop throughput separately from actual inference calls per second. Compare using:

```sh
./build/wgr --headless --stats --frames 300
./build/wgr --headless --stats --frames 300 --full-rate
ctest --test-dir build --output-on-failure
```

The tracking logic can also be tested without SDL or MediaPipe:
```sh
c++ -std=c++23 -O2 -Iinclude tests/tracking.cpp -o /tmp/wgr-tracking-test
/tmp/wgr-tracking-test
```

### Gesture diagnostics

To see how a fist moves a window without using a webcam, run the [gesture-to-window example](docs/GESTURES.md#testing). It uses the real gesture engine and records window movement in memory.

```sh
./build/wgr --gestures
./build/wgr --headless --gesture-updates
```

Face an open palm toward the camera for 100 ms to arm. This sets the reference orientation for either hand. Close the same hand into a fist for 100 ms to grab. Move the fist to drag and open your hand for 60 ms to release. To stop, turn the closed fist so the back of your hand faces the camera. Movement pauses during the turn. Hold the reversed fist for 100 ms to disarm, then show your open palm to the camera to enable control again. Loss of tracking, a gap over 200 ms, or multiple hands disarms the engine. A single control hand is supported. Without `--window-control`, gesture events cannot move the desktop. Logging is enabled by `--gestures` or `--gesture-updates` (and automatically in window-control mode). Coordinates are normalized and unmirrored. Thresholds are preliminary and need camera testing. The gesture classifier prefers MediaPipe world landmarks and falls back to aspect-corrected image geometry.

```sh
c++ -std=c++23 -O2 -Iinclude tests/gestures.cpp src/pose.cpp -o /tmp/wgr-gesture-test
/tmp/wgr-gesture-test
```

### Move a window with a gesture (experimental, Hyprland)

```sh
./build/wgr --window-control
```

WGR schedules cursor and window moves 30 ms apart. It accepts a camera sample up to 5 ms early so a small variation in frame timing does not delay motion by a whole frame. The camera rate and gesture hold times stay the same.

To diagnose slow dragging, run `./build/wgr --window-control --stats`. Compare a stationary fist with a moving fist. `Mean detection` measures each detector call, including image preparation. `Control/frame` measures the time spent handling desktop events, including waits for Hyprland, averaged over all processed frames in that interval. At 30 FPS the entire frame has about 33.3 ms.

If FPS stays low after release, run `./build/wgr --camera-only --headless --stats --frames 150` under the same lighting. Compare the lines after the first second.

- `Camera FPS` counts usable frames processed by WGR. The negotiated FPS at startup describes the camera mode reported by SDL.
- `Wait/frame` averages the time WGR sleeps between unsuccessful polls per processed frame. A long wait with few skips means WGR often has to wait for the next image.
- `Read/frame` averages the time for a successful camera read, including RGB conversion when needed.
- `Skipped (total)` counts older frames WGR discarded because SDL already had newer ones. It excludes conversion failures and frames lost before WGR could read them.

This opt-in mode runs without a preview to avoid stealing focus. Focus a non-fullscreen window. Show your open palm to the camera to arm, steer the cursor over the window and close your fist to drag. Open your hand to release. Free cursor motion uses the native Wayland virtual pointer protocol; Hyprland decides window focus according to its configuration. During a grab, cursor and window move together through IPC; this is not a native button drag and does not change the cursor icon. Set Hyprland `input:follow_mouse` to `1` if you want focus to follow the cursor. WGR does not change compositor settings. Turning the back of the closed fist toward the camera or losing tracking cancels movement. Ctrl+C exits; graceful signal-driven cancellation and restoration after abrupt termination are not guaranteed yet. No root or external shell commands are needed for desktop control; Wayland virtual pointer and compositor IPC must be available to the session user. The vendored protocol XML is from swaywm/wlr-protocols (MIT). Closing your fist over a focused tiled window makes it floating before the drag starts. Release or cancellation attempts to return it to tiling. Windows that were already floating keep their original mode. Hyprland chooses the new tile position. The backend checks focus and window identity, stops on IPC error and does not automatically reacquire until the next grab. Use `--gain 3200` for twice the default pointer and window sensitivity (1600 logical pixels per camera frame width on both axes, before per-update limits). Movement is relative and horizontally mirrored by default; `--no-mirror` reverses that convention. Already applied movement is not undone on cancellation.

Uses Hyprland's Unix socket and attempts Lua dispatch with explicit legacy-dispatch fallback. If IPC reports permission denied, run as the logged-in user and check `hyprctl version`, `hyprctl cursorpos` and socket permissions. Do not chmod the socket or run the application as root. Actual compositor compatibility and responsiveness remain to be tested. No KDE, GNOME or Sway backend yet.

### Lightweight build

```sh
cmake -S . -B build-headless -G Ninja -DCMAKE_BUILD_TYPE=Release -DWGR_PREVIEW=OFF
cmake --build build-headless
./build-headless/wgr --stats --frames 300
```

OpenCV is no longer a project dependency. SDL3 handles camera capture, pixel format conversion and the optional preview. MediaPipe handles detection and temporal tracking. The headless build excludes preview code and does not initialize SDL video. MediaPipe still copies incoming pixels into its own image; WGR only repacks if rows have padding. Actual CPU, memory and latency improvements must be measured. On Linux, SDL may use V4L2 or PipeWire depending on availability.

## Design goals

- Local processing, no cloud inference or video uploads.
- Native compositor integration where available; no X11 dependency in the intended input backend.
- Configurable gestures, calibration, explicit activation and modular backends.
- A small C++ core with optional preview and future UI.

## Documentation

- [Architecture](docs/ARCHITECTURE.md)
- [Gesture specification](docs/GESTURES.md) and [state diagram](docs/GESTURES.md#gesture-states)
- [Compatibility](docs/COMPATIBILITY.md)
- [Requirements](docs/REQUIREMENTS.md)
- [Roadmap](ROADMAP.md)
- [Contributing](CONTRIBUTING.md)
- [Model assets](models/README.md)

## License

Project licensing is pending final review. MediaPipe is Apache-2.0; upstream assets are downloaded separately.
