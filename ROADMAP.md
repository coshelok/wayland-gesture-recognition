# Roadmap

All milestones are proposed, not released.

## v0.0.1 — Camera preview
- Implement camera capture, preview and FPS diagnostics.
- Verify build and webcam operation on target hardware (confirmed by project owner).

## v0.0.2 — Palm detection
- Integrate FP32 palm ONNX model and display detections (confirmed by project owner).

## v0.0.3 — Hand landmarks
- Integrate 21-point hand pose model using palm regions (implementation; validation pending).

## v0.0.4 — Native MediaPipe
- Replace the OpenCV DNN pipeline with MediaPipe video tracking (implementation; validation pending).
- Benchmark against v0.0.3.

## v0.0.5 — Minimal dependencies and camera pipeline
- Replace OpenCV with SDL3; request 30 FPS and benchmark actual throughput.
- Keep preview optional and remove diagnostic overlays.

## v0.0.6 — Motion filtering and adaptive rate
- Add speed-adaptive normalized landmark smoothing and idle inference scheduling; benchmark on target hardware.

## v0.0.7 — Gesture engine prototype
- Implement initial pose and pinch state machines with loss cancellation and tests; tune on live camera.

## v0.0.8 — Window control
- Experimental Hyprland floating-window movement; test on the target compositor.

## v0.0.9 — Five-finger grab and cursor
- Add real cursor movement, five-finger grab and synchronized floating-window movement; live validation pending.

## v0.0.10 — HD capture and sensitivity
- Request 720p and expose sensitivity.

## v0.0.11 — Native pointer focus
- Use Wayland virtual pointer for free cursor movement.

## v0.0.12 — Distinct grab pose
- Three-finger tripod; tune against real hand poses.

## Next — Background lifecycle
- Add graceful shutdown, user service and explicit input safety boundaries.
- Extend action routing and evaluate additional compositor backends.

## v0.1 — Vision prototype
- Capture timestamped camera frames.
- Validate the official MediaPipe hand task and verify model licensing.
- Visualize landmarks and benchmark inference.

## v0.2 — Gesture engine
- Normalize and filter landmarks; implement static poses and swipe/pinch state machines.
- Add explicit activation, confidence thresholds and cancellation.
- Test recorded landmark sequences without retaining video.

## v0.3 — Wayland integration
- Probe portal/libei capabilities and Hyprland IPC.
- Deliver discrete desktop actions and pointer input where authorized.
- Evaluate continuous gesture delivery; document compositor-specific gaps.

## v0.4 — User experience
- Add Qt/QML settings, calibration, profiles and diagnostics.
- Experiment with custom gestures using DTW.

## v1.0 — Stable release
- Validate supported environments, latency, false activations and recovery.
- Package dependencies and publish installation and privacy documentation.
