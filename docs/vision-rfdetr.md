# RF-DETR implementation

Agreed direction, 2026-11-17. Extend [architecture.md](architecture.md) with
native RF-DETR detection and instance segmentation. Implement the broad surface
first, with short build/unit feedback loops; real-model qualification follows.
Roboflow-compatible HTTP endpoints use the separate [Roboflow handler](roboflow.md).

## Source and runtime boundary

- Maintain a directly edited in-tree fork under `vendor/rfdetr/`, initially from
  [LocalAI rf-detr.cpp](https://github.com/localai-org/rf-detr.cpp/tree/98d0f381b832ef08a608b65c7dd78db066ed8b9a),
  commit `98d0f381b832ef08a608b65c7dd78db066ed8b9a`. No RF-DETR patch series or
  second GGML copy. Import inference, needed conversion helpers and useful
  tests; exclude unrelated CLI, rendering, video and JSON-wrapper machinery.
- Keep model loading, preprocessing, graph construction and postprocessing
  together in the fork. `src/ailo_vision_rfdetr_*` owns libailo policy and the
  public bridge. Reuse our pinned GGML, CPU backend and static Vulkan providers,
  including Raphael protections. Evaluate upstream's GGML patches individually;
  any necessary shared-GGML change follows its existing patch workflow.
- Keep RF-DETR native archives separate in the static link closure. Support
  GNU/musl, static/shared libailo and relocated CMake/pkg-config consumers.
  Native dependencies stay private. No Python, Roboflow service or account is
  required at inference time; CUDA/HIP remain outside the deployment policy.
- Record import URL/revision and file provenance briefly. Preserve source
  copyright/license notices, Apache-2.0 text, any upstream NOTICE and prominent
  modification notices in changed imported files. Attribute every imported
  source used in builds, including nested dependencies and conversion helpers,
  in `NOTICES` and existing third-party license metadata. Ship applicable
  attribution in source and binary packages; record weight licenses separately.

## Public C89 and Lua surface

Use `include/ailo/vision_rfdetr.h` and `ailo_vision_rfdetr_*` names. This is an
RF-DETR API, independent of language-model clients, mtmd and conversations;
it does not promise a complete mirror of upstream's public API. Shared image
or result types may use `ailo_vision_*` where their semantics are common.

- Provide an opaque context with create, load, detect, capabilities, devices,
  cancel and destroy operations. Use existing `ailo_status`/`ailo_error`, model
  source/cache/checksum/download policy, scoped pslog and device identities.
  Copy constructor configuration; lazy construction does no acquisition.
  Capabilities/device queries do not download. Report requested and actual
  placement, precision and CPU fallback operations.
- Accept bounded encoded JPEG/PNG bytes or an explicit RGB8 image view with
  width, height, stride and byte length. Borrow input only for the synchronous
  call. Reuse bounded decoding; validate dimensions, arithmetic and lengths
  before native access. An image is a finite materialized value, not a stream.
- Detection options include score threshold, maximum results and a class-ID
  allowlist. Return class ID/name, confidence and `(x1,y1,x2,y2)` in original
  image pixels, sorted by descending score with deterministic tie handling.
  Preserve the checkpoint's class mapping and preprocessing metadata.
- Segmentation uses the same operation with an explicit mask request, rejected
  for detection-only models. Return binary UINT8 masks (0/255), original-image
  dimensions and row stride. Make score/mask thresholds independently explicit.
  Initialize detect options to score 0.5, mask threshold 0.5 and 300 results;
  NULL options select those defaults, while an initialized record can express
  zero thresholds. Model query count still bounds available results.
- Results own their arrays, names and masks until their matching free call;
  they survive subsequent inference and context destruction. Set output handles
  to NULL before validation. No exceptions cross C; failure never masquerades
  as an empty success or silently omits requested masks.
- Serialize mutable operations per context, returning BUSY for overlap/reentry;
  independent contexts can run concurrently. Cancellation is safe from another
  thread and checked during acquisition and between preprocessing/graph/output
  stages. Kernels may finish before cancellation takes effect. Remove global
  logger ownership and keep worker callbacks scoped to their context.
- Bound encoded bytes, decoded pixels, working memory and cumulative result/mask
  bytes through explicit configuration. Zero limits select documented defaults:
  existing media limits for encoded/decoded images, 8 GiB for per-context native
  working memory and 128 MiB for each owned result. Reject over-budget
  work before allocation when sizes are known and propagate allocation failure
  otherwise. Large buffers belong on the heap; preserve default musl worker
  stacks. No zero-copy or streaming claim for copied/materialized values.
- Add matching Lua construction, detection, introspection, cancellation and
  cleanup with binary-safe image/mask values and the same error/ownership rules.
  CPU is required. `auto` selects qualified paths only; explicit Vulkan/device
  requests fail clearly when unavailable and never silently switch placement.

## Implementation and feedback order

1. Implement the broad native surface together: source import/build separation,
   shared GGML, load/preprocess/inference/postprocess, errors and ownership,
   cancellation/logging/limits, C89 bridge, Lua and install/export metadata.
   Build affected targets incrementally. Follow each coherent change with fast,
   focused unit checks using synthetic tensors/GGUFs and tiny image fixtures.
   Cover observable boundaries and allocation failures; do not build a large
   test framework or run broad E2E/model campaigns while this surface is forming.
2. Once that complete surface works without the HTTP adapter, run real inference.
   Start with Nano detection and Seg-Nano, F32 references and F16 weights.
   Prove CPU outputs against pinned Roboflow reference outputs: class mapping,
   box matching/IoU, scores, masks and preprocessing. Freeze numerical tolerances
   before judging results. Never treat skipped missing fixtures as model proof.
3. Then compare CPU/Vulkan on Raphael, including repeatability, precision,
   fallback transfers, latency and peak memory. Retain our correctness policy;
   model size or upstream CUDA measurements do not qualify this GPU. Keep the
   previously agreed 16 GiB total qualification budget and run models serially.
   Finish guarded 128 KiB worker, concurrency, lifecycle and installed-consumer
   checks plus normal project gates before claiming support. Broaden model and
   quantization coverage only after these initial cases work.

Keep documentation small during implementation: update this contract only when
decisions change, plus necessary API/usage and legal/provenance notes. No running
diary or per-iteration reports. Write C/C++ comments explaining consequential
decisions, ownership/lifetime constraints, numerical policy and non-obvious
upstream adaptations; avoid comments that merely narrate the code.

## Unattended reference weights

Use official Apache-2.0 Roboflow checkpoints and a pinned compatible converter.
The inspected fork pins `rfdetr==1.9.0`; conversion is an offline data-generation
step, separate from runtime and ordinary builds. Roboflow's
[official weight registry](https://github.com/roboflow/rf-detr/blob/e56ec6152b0eb1ac8bcca8690aa7ba59761d861f/src/rfdetr/assets/model_weights.py)
provides public Nano and Seg-Nano downloads at:

- `https://repo.roboflow.com/rfdetr/nano_coco/checkpoint_best_regular.pth`
- `https://repo.roboflow.com/rfdetr/rf-detr-seg-n-ft.pth`

Both answered unauthenticated HTTPS requests on 2026-11-17. Before qualification,
verify compatibility with the pinned converter and record SHA-256, size, source
license, preprocessing and conversion identity for each checkpoint/output GGUF.
Keep preparation explicit and all generated files/caches inside this repository;
download no models during ordinary builds or fast unit checks. LocalAI's
`mudler/rfdetr-cpp-*` Hugging Face repositories offer community GGUF conversions,
not official Roboflow artifacts; they may be used only with pinned provenance
and matching conversion metadata. No browser login, click-through or paid-model
dependency. Roboflow HTTP compatibility is specified in [roboflow.md](roboflow.md).

Optional CPU oracle checks use `tests/fixtures/rfdetr.json` for exact input
identities. Set `AILO_RFDETR_REFERENCE_ROOT` to a prepared directory with
`nano.pth`, `seg-nano.pth`, `dog.jpeg` and converted `<variant>-<f32|f16>.gguf`.
Set `AILO_RFDETR_REFERENCE_PYTHON` to the pinned preparation environment; the
explicit `ailo_rfdetr_reference_data` target generates PyTorch references there.
CTest's `vision-rfdetr-inference-*` cases require those files, compare owned
public results and observe 128 KiB workers. No fixture is downloaded by CMake.
