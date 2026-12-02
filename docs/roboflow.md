# Roboflow vision handler

Roboflow Inference v1 detection/instance-segmentation HTTP profile,
referencing release [v1.8.5](https://github.com/roboflow/inference/tree/b044636e3b64c63c807a34727ec37f96db523e41)
(`b044636e3b64c63c807a34727ec37f96db523e41`). This extends the native
[RF-DETR contract](vision-rfdetr.md); it does not add a production HTTP listener.

- Expose an independent C89 `ailo_roboflow_handler_*` receiver and Lua binding,
  using the existing HTTP request/transport callbacks. The application owns
  sockets, TLS, authentication and scheduling. Constructor configuration copies
  model IDs and borrows explicit RF-DETR or YOLO26 contexts; those contexts outlive the
  handler. Lua pins them. No second model implementation or arbitrary model-ID
  download path. API keys in Roboflow requests do not authorize local access or
  change the configured artifact sources.
- Implement `POST /infer/object_detection`, `POST /infer/instance_segmentation`,
  legacy `GET|POST /{project}/{version}`, `GET /info`, `GET /model/registry`,
  `POST /model/add`, `/model/remove`, `/model/clear`, and `GET /openapi.json`.
  Registry operations describe/load/unload the configured contexts; unloading
  releases model memory while retaining the context's copied configuration.
  Lua uses `ailo.new_roboflow_handler{models={{model_id="project/1",context=model}}}`
  and the same `handle(request, transport)` callbacks as the OpenAI receiver.
  C89 can add MNN YOLO26 bindings with
  `ailo_roboflow_handler_create_with_yolo26`. The same model registry, detection
  and legacy inference routes serve both engines. YOLO26 bindings are
  detection-only.
- Follow upstream defaults and field names: confidence 0.4, maximum 300
  detections, pixel-space center `x/y/width/height`, `confidence`, `class`,
  `class_id`, detection/inference IDs, elapsed seconds and image dimensions.
  Segmentation supports polygon and COCO RLE responses. Preserve RF-DETR's
  NMS-free behavior. Roboflow ranks query/class pairs globally; implement that
  policy in the existing native backend without changing the C89 detector's
  one-class-per-query contract. Honor explicit Roboflow background-label mapping.
  `max_candidates` caps the ranked candidates before class filtering for both
  engines. `max_detections` caps the remaining predictions.
- Accept individual or batch base64 JPEG/PNG JSON images and legacy encoded
  bodies/form/multipart uploads. URL images use the existing application-owned
  media resolver, with byte/deadline/cancellation enforcement. Python pickle/
  NumPy transport and platform workflows, billing, active-learning persistence
  and visualization rendering are outside this native prediction profile.
  Mask decoding uses `accurate`; reduced-grid `fast`/`tradeoff` modes return 501.
  Reject unsupported meaningful options rather than pretend to honor them.
- Keep request images and native prediction results explicitly materialized and
  bounded. Serialize JSON directly through lonejson to the transport; no complete
  HTTP response buffer or staging file. Begin/write/finish/abort, disconnects,
  failures after begin and private-error redaction follow the existing serving
  contract. A batch retains input order. Serialize mutable handler operations;
  overlap/reentry reports busy, independent handlers can run concurrently.
  Cancellation is safe from another thread and reaches the handler's active
  vision operation; idle handlers do not cancel other context borrowers.
- Defaults: 32 MiB request body, 16 KiB target, eight images, 128 MiB decoded
  batch and 128 MiB response. Enforce model-specific image/working/result limits
  as well. Large buffers stay on the heap and guarded 128 KiB workers remain a
  verification gate.
- Check in `docs/roboflow.openapi.json`. Use its operation definitions to
  generate the route table and embedded `/openapi.json` response when practical.
  Cover route/schema consistency, HTTP errors, formats/options, batch behavior,
  lifecycle, cancellation and transport failure with fast tests, then run real
  Nano/Seg-Nano HTTP inference through the production handler. Preserve SDK
  exports, installed consumers, licenses and source inclusion manifests.
  The optional `AILO_ROBOFLOW_REFERENCE_PYTHON` CMake input enables contour
  fixtures using `tests/roboflow-reference-requirements.txt`; it is not a runtime dependency.

Keep this document small. OpenAPI describes the implemented compatibility
profile. With a resolver, the handler serves the checked-in specification.
The standalone server and other handlers without a resolver describe image
uploads only.
