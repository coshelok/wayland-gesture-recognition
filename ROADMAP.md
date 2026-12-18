# Roadmap

See [CMakeLists.txt](CMakeLists.txt) for the development version and the [changelog](CHANGELOG.md) for its history. Some implemented features still need live testing.

## Implemented milestones

| Version | Main change |
|---|---|
| 0.0.1 | Camera preview and FPS diagnostics |
| 0.0.2 | ONNX palm detection |
| 0.0.3 | 21-point hand landmark prototype |
| 0.0.4 | Native MediaPipe video tracking |
| 0.0.5 | SDL3 camera/preview instead of OpenCV |
| 0.0.6 | Adaptive inference and landmark smoothing |
| 0.0.7 | Gesture engine and cancellation tests |
| 0.0.8 | Experimental Hyprland floating-window movement |
| 0.0.9 | Five-finger grab prototype and cursor movement |
| 0.0.10 | Higher-resolution capture and sensitivity controls |
| 0.0.11 | Native Wayland virtual pointer for free cursor motion |
| 0.0.12 | Three-finger grab prototype |
| 0.0.31 | Fist grab, turn-to-stop disarming, temporary floating of tiled windows, native camera mode selection and separate CLI settings module |

Some older gesture prototypes have been replaced. For the actual controls, read [Gestures](docs/GESTURES.md). Live validation of the current implementation and performance benchmarks are still pending.

## Next priorities (proposed)

- Validate the current gestures, camera modes, pointer motion and window grabs on real hardware.
- Improve code readability for new C++ contributors without removing functionality or adding unnecessary dependencies.
- Measure processed FPS, inference rate, latency, CPU and memory usage.
- Add graceful shutdown and improve restoration of temporary window state.

## Future milestones (proposed)

- Gesture engine: calibration, configurable bindings, additional static and dynamic gestures, recorded landmark-sequence tests.
- Wayland integration: capability checks, additional desktop actions, evaluate portal/libei and compositor-specific backends.
- User experience: session service, optional autostart, settings UI, diagnostics and profiles.
- Stable release: validate supported environments, recovery, latency and false activations; package dependencies and finalize project and asset licensing.

No dates or future version numbers are commitments.
