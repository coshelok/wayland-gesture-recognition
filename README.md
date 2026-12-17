# Wayland Gesture Recognition (WGR)

Camera-based, touchless input for Wayland desktops, written in C++.

> Status: 0.0.5 — SDL3 camera and preview, native MediaPipe tracking. Build and live validation pending. Wayland input is not implemented yet.

## Build and run (Linux x86_64)

Install a C++23 compiler, CMake 3.20+, Ninja, SDL3 3.2+ development libraries, curl and unzip.

On Arch Linux install `sdl3` (plus build tools if missing):

```sh
sudo pacman -S --needed sdl3 gcc cmake ninja curl unzip
```

```sh
bash scripts/setup_mediapipe.sh
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
./build/wgr --self-test
./build/wgr
```

The bootstrap extracts a pinned native MediaPipe library from the official Linux wheel, checks its SHA-256, downloads matching C API headers and the official model bundle. Python, pip, Bazel and ONNX are not needed at runtime or for this bootstrap. The prebuilt SDK targets Linux x86_64 with glibc 2.28+; system shared library dependencies may still be required.

The default camera request is 640x480 RGB24 at 30 FPS. SDL selects the closest supported camera rate and converts camera pixels to RGB24. Real processed FPS depends on camera, inference and preview speed. The preview shows only camera and skeleton. Use `--stats` for terminal diagnostics and `--list-cameras` to enumerate devices. One hand is tracked by default; use `--hands 2` for two. Use `--camera-only` to skip inference, `--headless --stats --frames 300` to diagnose capture and inference without a window, or `--model PATH` for a custom compatible task bundle. Preview mirroring changes only display, not the landmarks sent to the application. Press Q or Escape to exit the preview.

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
- [Gesture specification](docs/GESTURES.md)
- [Compatibility](docs/COMPATIBILITY.md)
- [Requirements](docs/REQUIREMENTS.md)
- [Roadmap](ROADMAP.md)
- [Contributing](CONTRIBUTING.md)
- [Model assets](models/README.md)

## License

Project licensing is pending final review. MediaPipe is Apache-2.0; upstream assets are downloaded separately.
