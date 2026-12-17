# Model assets

Download the original FP32 ONNX palm detector from OpenCV Zoo (MediaPipe conversion):

```sh
curl -fL --retry 3 https://huggingface.co/opencv/palm_detection_mediapipe/resolve/main/palm_detection_mediapipe_2023feb.onnx -o models/palm_detection_mediapipe_2023feb.onnx
```

Source: https://huggingface.co/opencv/palm_detection_mediapipe
Upstream model directory is licensed Apache-2.0. The binary is downloaded separately, not redistributed here. The expected input is RGB float32 NHWC 1x192x192x3 in [0,1]. Outputs contain 2016 box/landmark regressions and logits. The original FP32 model is required; quantized alternatives are not tested.

Reference model implementation: https://github.com/opencv/opencv_zoo/tree/main/models/palm_detection_mediapipe
