# Model assets

WGR 0.0.12 uses the official MediaPipe Hand Landmarker task bundle:

https://storage.googleapis.com/mediapipe-models/hand_landmarker/hand_landmarker/float16/1/hand_landmarker.task

Run `bash scripts/setup_mediapipe.sh` from the repository root to obtain the bundle and pinned MediaPipe 0.10.32 native C API SDK. The script supports Linux x86_64, verifies the downloaded wheel's SHA-256, extracts the native library and fetches matching headers. It checks that the downloaded model bundle is a readable ZIP archive.

The model contains the palm and hand landmark models used internally by MediaPipe. No ONNX model, Python or pip is needed for the current pipeline. A compatible alternative task bundle can be selected using `--model PATH`.

Official documentation: https://ai.google.dev/edge/mediapipe/solutions/vision/hand_landmarker

The downloaded models and native binaries are not committed. Project and asset redistribution licensing still needs final review.
