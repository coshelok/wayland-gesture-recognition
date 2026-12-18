# Requirements

## Current build and runtime requirements (0.0.12)

- Linux x86_64 for the supplied MediaPipe bootstrap; a glibc 2.28+ compatible SDK and required system libraries.
- C++23 compiler, CMake 3.20+, Ninja for the documented build commands, pkg-config, Wayland client library and scanner, SDL3 3.2+.
- Bash, curl, unzip and sha256sum to download the pinned MediaPipe SDK and model.
- A webcam accessible to SDL3 for live recognition. Camera permission and supported formats depend on the session and device.
- A compatible Hyprland session with virtual pointer and IPC access for optional desktop control.

No Python, OpenCV, ONNX, Qt or libei is required by the current build. See the [README](../README.md) for installation commands.

## MVP goals and progress

| Goal | Status |
|---|---|
| Local hand tracking and preview | Implemented |
| Explicit arm/disarm and gesture events | Implemented; thresholds need live validation |
| One desktop-control backend | Experimental Hyprland implementation; current revision needs live testing |
| Tracking loss and gesture cancellation | Implemented; shutdown and recovery need further validation |
| At least three configurable desktop actions | Not yet implemented |
| Local processing without video recording or upload | Current design; no recording or upload feature in the application |

## Acceptance targets (not measured)

- Aim for 30 processed FPS on representative hardware. Report camera-loop and inference FPS separately.
- Measure capture-to-dispatch latency (median and p95); initial goal under 100 ms median.
- Evaluate intentional recognition and false activation rates using a documented test set.
- Verify cancellation and temporary floating-window restoration under tracking loss, focus changes, IPC failures and shutdown.
- Record CPU and RAM usage and provide reproducible test instructions.

## Later

Graceful shutdown, session service, optional autostart, user calibration, context profiles, custom gesture bindings, additional actions, other compositor backends and a settings UI.

## Privacy and accessibility

Keep processing local; model/SDK downloads are setup operations, not camera uploads. Diagnostics should avoid raw video by default. Provide clear activation state and immediate manual disable as the UI develops. Do not claim assistive-device effectiveness without user testing.
