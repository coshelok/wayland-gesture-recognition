# Model assets

Version 0.0.4 uses the official MediaPipe Hand Landmarker task bundle:
https://storage.googleapis.com/mediapipe-models/hand_landmarker/hand_landmarker/float16/1/hand_landmarker.task

Run `bash scripts/setup_mediapipe.sh` from the repository root to obtain the bundle and the pinned MediaPipe C API SDK. The bundle contains the palm and landmark models used internally by the MediaPipe graph. No ONNX model is needed. The older ONNX files can be retained locally for testing the old Git revision.

Official documentation: https://ai.google.dev/edge/mediapipe/solutions/vision/hand_landmarker

MediaPipe C API version: 0.10.32, matching library and headers. Models and native binaries are not committed.
