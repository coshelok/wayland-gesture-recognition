# Requirements

## MVP
- Linux Wayland session and ordinary webcam.
- Single-hand tracking with local inference.
- Explicit arm/disarm and at least three configurable actions.
- One validated backend with permission handling.
- Safe cancellation on tracking loss, camera failure or session disconnect.
- No video recording or transmission by default.

## Later
- Qt settings, user calibration, context profiles, custom gestures and multi-hand input.
- Continuous native gestures on supported compositors.
- User-session service; optional autostart.

## Acceptance targets (not measured)
- Aim for 30 FPS on a representative laptop and report hardware and model settings.
- Measure capture-to-dispatch latency (median and p95); initial goal under 100 ms median.
- Evaluate intentional recognition and false activations with a documented test set.
- Verify held input is released on cancellation and shutdown.
- Keep CPU/RAM measurements and reproducible test instructions.

## Privacy and accessibility
Show camera and activation state clearly; provide immediate manual disable. Do not claim assistive-device effectiveness without user testing. Keep configuration local; diagnostics must avoid raw video by default.
