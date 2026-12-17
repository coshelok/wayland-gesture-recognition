# Wayland Gesture Recognition (WGR)

Camera-based, touchless input for Wayland desktops, written in C++.

> Status: 0.0.1 — initial camera preview prototype. Gesture recognition and Wayland input are not implemented yet.

## Build and run (Linux)

Install a C++23-capable compiler, CMake 3.20+, Ninja and OpenCV 4 development libraries (including HighGUI and V4L2 video capture support).

```sh
cmake -S . -B build -G Ninja
cmake --build build
./build/wgr
```

Use `./build/wgr --help` for camera options. Press Q or Escape to quit. The preview window requires a working OpenCV HighGUI backend in the current desktop session; native Wayland rendering is not guaranteed by this prototype. The camera is accessed locally via V4L2 and frames are not saved or transmitted.

### Troubleshooting

Test camera capture independently of the desktop window:

```sh
./build/wgr --headless --frames 60
```

If capture succeeds but the preview does not open, inspect the OpenCV GUI backend and desktop session. If capture fails, list camera devices with `v4l2-ctl --list-devices` (from v4l-utils) and try another `--camera` index. Do not run the application as root merely to bypass device permissions.

Build and webcam verification on target hardware are pending.

WGR aims to turn hand movements into desktop actions using an ordinary webcam. Unlike a shortcut-only controller, it aims to support continuous gestures with begin, update, end and cancel phases where the compositor permits them.

## Design goals

- Local processing; no cloud inference or video uploads.
- Native compositor integration where available; no X11 dependency.
- Configurable gestures, calibration and explicit activation.
- Modular backends with capability detection.
- Optional interaction alongside traditional input.

## Proposed stack

C++23, CMake/Ninja, OpenCV DNN, MediaPipe-derived ONNX hand models, Qt 6/QML, libei and XDG RemoteDesktop portal, compositor-specific IPC, JSON and GoogleTest.

## Documentation

- [Architecture](docs/ARCHITECTURE.md)
- [Gesture specification](docs/GESTURES.md)
- [Compatibility](docs/COMPATIBILITY.md)
- [Requirements](docs/REQUIREMENTS.md)
- [Roadmap](ROADMAP.md)
- [Contributing](CONTRIBUTING.md)

## Scope

The initial prototype targets one hand, one camera and a small set of reliable gestures. Native continuous desktop animations are an experimental goal, not a currently supported feature. WGR is not intended to replace all traditional input.

## License

Project licensing is pending final dependency and model license review.
