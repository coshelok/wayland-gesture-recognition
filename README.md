# Wayland Gesture Recognition (WGR)

Camera-based, touchless input for Wayland desktops, written in C++.

> Status: 0.0.4 — native MediaPipe Hand Landmarker migration. Build and live validation pending. Wayland input is not implemented yet.

## Build and run (Linux x86_64)

Install a C++23 compiler, CMake 3.20+, Ninja, OpenCV development libraries (core, videoio, imgproc and optional highgui), curl and unzip.

```sh
bash scripts/setup_mediapipe.sh
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
./build/wgr --self-test
./build/wgr
```

The bootstrap extracts a pinned native MediaPipe library from the official Linux wheel, checks its SHA-256, downloads matching C API headers and the official model bundle. Python, pip, Bazel and ONNX are not needed at runtime or for this bootstrap. The prebuilt SDK targets Linux x86_64 with glibc 2.28+; system shared library dependencies may still be required.

One hand is tracked by default; use `--hands 2` for two. Use `--camera-only` to skip inference, `--headless --frames 60` to diagnose capture and inference without a window, or `--model PATH` for a custom compatible task bundle. Preview mirroring changes only display, not the landmarks sent to the application. Press Q or Escape to exit the preview.

### Lightweight build

```sh
cmake -S . -B build-headless -G Ninja -DCMAKE_BUILD_TYPE=Release -DWGR_PREVIEW=OFF
cmake --build build-headless
./build-headless/wgr --frames 60
```

This excludes HighGUI as a direct dependency. OpenCV remains for camera capture and BGR-to-RGB conversion; the system's OpenCV build may have transitive dependencies. No OpenCV DNN or custom ONNX pipeline is used. Actual CPU, memory and latency improvements must be measured.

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
