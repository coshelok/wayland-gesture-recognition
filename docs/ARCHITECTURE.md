# Architecture

Proposed pipeline (0.0.6 uses SDL3 capture, adaptive MediaPipe inference and landmark filtering):

```mermaid
flowchart TD
 A[Camera capture] --> B[Hand landmark inference]
 B --> C[Normalization and filtering]
 C --> D[Gesture state machine]
 D --> E[Action router]
 E --> F[Portal and libei backend]
 E --> G[Compositor-specific backend]
 H[Qt settings UI] <--> I[User daemon]
 I --> D
 I --> E
```

## Component boundaries

| Component | Responsibility |
|---|---|
| Capture | SDL3 RGB24 camera capture; discard stale queued frames |
| Tracking | MediaPipe VIDEO mode; idle scheduling up to 10 Hz, full capture rate when a hand is visible |
| Motion | Speed-adaptive EMA for image landmarks; palm-relative features and calibration planned |
| Gestures | Idle, candidate, active, end and cancel transitions |
| Router | Profiles, capability checks and action mapping |
| Backends | Authorized input and compositor-specific operations |
| Daemon | Lifecycle, configuration, diagnostics and resource cleanup |
| UI | Camera preview, gesture mapping and calibration |

Capture and inference should not block desktop input dispatch. Use monotonic timestamps and bounded queues; discard stale frames. Backends expose capabilities rather than pretending all compositors support the same events. On tracking loss or disconnect, cancel active gestures and release held buttons. Keep inference and gesture recognition independent of Qt and compositor APIs.

Use C++23, CMake/Ninja, native MediaPipe Tasks C API with SDL3 capture and optional preview, Qt 6/QML, JSON and GoogleTest. Evaluate libei/portal first and native IPC or plugins when necessary. A custom protocol is optional research, not a prerequisite.

In 0.0.11 the Hyprland backend uses `zwlr_virtual_pointer_v1` for free pointer motion and the compositor's IPC for relative floating-window movement. Focus follows the compositor's settings; no global config changes or simulated button presses are performed.
