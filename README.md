# Wayland Gesture Recognition (WGR)

Camera-based, touchless input for Wayland desktops, written in C++.

> Status: design stage. No executable implementation is available yet.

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
