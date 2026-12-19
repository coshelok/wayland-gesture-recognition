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

### MediaPipe and the hand model

Run `bash scripts/setup_mediapipe.sh` from the repository root. The [setup script](scripts/setup_mediapipe.sh) creates two local directories. Git ignores the downloaded files.

- `third_party/mediapipe/` contains the native MediaPipe 0.10.32 library and matching C API headers. The script checks the Linux wheel’s SHA-256 before extracting the library.
- `models/` contains [hand_landmarker.task](https://storage.googleapis.com/mediapipe-models/hand_landmarker/hand_landmarker/float16/1/hand_landmarker.task), the official bundle for palm detection and hand landmarks. The script checks that the downloaded ZIP archive is readable. Use `--model PATH` to select another compatible bundle.

The prebuilt SDK targets Linux x86_64 with glibc 2.28+ and may need additional system libraries. Setup and runtime require no Python, pip, Bazel or ONNX. See the [MediaPipe Hand Landmarker guide](https://ai.google.dev/edge/mediapipe/solutions/vision/hand_landmarker) for details.

### Camera and preview

Live recognition needs a webcam accessible to SDL3. WGR selects the native mode with the most pixels, then the frame rate closest to `--fps` (30 by default). If no modes are listed, SDL chooses the format. WGR reports the RGB dimensions at startup. Resizing the preview leaves the captured frame unchanged. Press Q or Escape to exit.

| Option | Effect |
|---|---|
| `--list-cameras` | Show available devices and their indices. |
| `--width 640 --height 480` | Request scaled output instead of native capture. An omitted width defaults to 1280 and an omitted height to 720. Resolution alone may not change the field of view. |
| `--hands 2` | Track up to two hands. Desktop control requires a single hand. |
| `--camera-only` | Skip inference to measure camera performance. |
| `--headless --stats --frames 300` | Measure 300 frames without a preview window. |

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

Use `--gestures` to log state changes or `--gesture-updates` to include movement. Both commands above leave desktop input disabled. See the [gesture guide](docs/GESTURES.md) for hold times, tracking loss and example logs.

To run just the gesture tests without SDL or MediaPipe, use the following commands.

```sh
c++ -std=c++23 -O2 -Iinclude tests/gestures.cpp src/pose.cpp -o /tmp/wgr-gesture-test
/tmp/wgr-gesture-test
```

### Move a window with a gesture (experimental, Hyprland)

```sh
./build/wgr --window-control
```

Run this as the logged-in user in a [compatible Hyprland session](docs/COMPATIBILITY.md#hyprland-requirements). This mode disables the preview to keep focus on the desktop and logs gesture changes automatically.

1. Focus a window outside fullscreen mode. Show an open palm for 100 ms to arm.
2. Steer the cursor inside the window and close your fist for 100 ms. A tiled window temporarily becomes floating.
3. Move your fist to drag. Open your hand for 60 ms to release. WGR tries to restore the previous window mode. Hyprland chooses the tile position.
4. Turn the back of your closed fist toward the camera for 100 ms to stop control. Press Ctrl+C to exit. Abrupt termination can prevent restoration.

Cancellation stops further movement. It leaves the window at its new position if it stays floating. An IPC error stops the drag until the next grab. See [Compatibility](docs/COMPATIBILITY.md) for permissions, focus settings and troubleshooting.

Movement is relative and horizontally mirrored by default. Use `--no-mirror` to reverse the horizontal direction and unmirror the preview. Use `--gain 3200` to double the default sensitivity of 1600 logical pixels per camera frame width on both axes. WGR limits each step and schedules moves 30 ms apart with a 5 ms early tolerance.

### Diagnose slow dragging

Run `./build/wgr --window-control --stats`. Compare a stationary fist with a moving fist. `Mean detection` measures each detector call, including image preparation. `Control/frame` measures the time spent handling desktop events, including waits for Hyprland, averaged over all processed frames in that interval. At 30 FPS the entire frame has about 33.3 ms.

If FPS stays low after release, run `./build/wgr --camera-only --headless --stats --frames 150` under the same lighting. Compare the lines after the first second.

- `Camera FPS` counts usable frames processed by WGR. The negotiated FPS at startup describes the camera mode reported by SDL.
- `Wait/frame` averages the time WGR sleeps between unsuccessful polls per processed frame. A long wait with few skips means WGR often has to wait for the next image.
- `Read/frame` averages the time for a successful camera read, including RGB conversion when needed.
- `Skipped (total)` counts older frames WGR discarded because SDL already had newer ones. It excludes conversion failures and frames lost before WGR could read them.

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
- [Roadmap and validation targets](ROADMAP.md)
- [Contributing](CONTRIBUTING.md)

## License

Project licensing and redistribution of downloaded assets are pending final review. The vendored virtual pointer protocol XML comes from swaywm/wlr-protocols (MIT). MediaPipe is Apache-2.0.
