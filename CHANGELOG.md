# Changelog

## 0.0.4 — Native MediaPipe migration

- Replaced both OpenCV DNN ONNX pipelines and custom ROI math with MediaPipe VIDEO mode.
- Added normalized and world landmarks, handedness, one-hand default and optional second hand.
- Added pinned native SDK bootstrap, optional preview-free build and a model smoke test.
- Default Release builds; performance and live validation pending.

## 0.0.3 — Hand pose prototype

- Added oriented hand crop, ONNX hand landmarks, inverse coordinate mapping and skeleton rendering.
- Added palm-only fallback and clearer missing-model errors.
- Build and inference verification pending.

## 0.0.2 — Palm detection prototype

- Added ONNX palm inference, anchor decoding, non-maximum suppression and visualization.
- Added model download instructions and camera-only mode.
- Build and inference confirmed by the project owner.

## 0.0.1 — Camera prototype

- Added CMake build configuration and a C++23 camera wrapper.
- Added local webcam preview with resolution, measured FPS and camera options.
- Camera preview confirmed by the project owner on OpenCV 5.1.0.

## Unreleased

- Added bounded headless camera diagnostics, backend fallback and clearer capture warnings.
- Avoid repeated unsupported window visibility queries.

- Established project vision, proposed architecture and development roadmap.
- Documented planned gestures, requirements and compatibility research.
- Added contribution and issue templates.

No software release has been published.
