# YOLO26 detection with MNN

`ailo/vision_yolo26.h` runs a prepared MNN export from a local file or
SHA-256-pinned remote artifact. Use a trusted
YOLO26 detection checkpoint and export with `format=mnn imgsz=640 batch=1
dynamic=False nms=False`. The adapter validates the static FP32 input and the
`[1,300,6]` one-to-one output, uses RGB letterboxing, and maps boxes back to
original image pixels. CPU is the default. Explicit Vulkan requires a Vulkan
pipeline and allows CPU fallback per operator.

Nano is the model test fixture. The pin is in `tests/fixtures/yolo26.json`.
Set `AILO_YOLO26_REFERENCE_ROOT` to the prepared directory to enable model
tests. The optional CMake target `ailo_yolo26_reference_data` uses an explicit
`AILO_YOLO26_CHECKPOINT`, `AILO_YOLO26_IMAGE` and
`AILO_YOLO26_REFERENCE_PYTHON`. Qualification used Ultralytics 8.4.216,
MNN 3.6.2, torch 2.6.0+cpu, ONNX 1.17.0, ONNX Runtime 1.22.1 and OpenCV
4.11.0. The numerical fixture uses a lossless PNG of the decoded input so
JPEG decoder differences do not affect the graph comparison. Model weights,
reference data and Python tools stay outside the SDK and source archives.
