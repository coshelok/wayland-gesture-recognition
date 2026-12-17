# Architecture

Proposed pipeline (0.0.4 uses native MediaPipe for the hand landmark inference block):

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
| Capture | Timestamp frames; bounded latest-frame queue |
| Tracking | MediaPipe VIDEO mode: internal detection, ROI tracking, 21 normalized/world landmarks and handedness |
| Motion | Palm-relative features, filtering, velocity and calibration |
| Gestures | Idle, candidate, active, end and cancel transitions |
| Router | Profiles, capability checks and action mapping |
| Backends | Authorized input and compositor-specific operations |
| Daemon | Lifecycle, configuration, diagnostics and resource cleanup |
| UI | Camera preview, gesture mapping and calibration |

Capture and inference should not block desktop input dispatch. Use monotonic timestamps and bounded queues; discard stale frames. Backends expose capabilities rather than pretending all compositors support the same events. On tracking loss or disconnect, cancel active gestures and release held buttons. Keep inference and gesture recognition independent of Qt and compositor APIs.

Use C++23, CMake/Ninja, native MediaPipe Tasks C API with OpenCV capture, Qt 6/QML, JSON and GoogleTest. Evaluate libei/portal first and native IPC or plugins when necessary. A custom protocol is optional research, not a prerequisite.
