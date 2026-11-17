# Imported RF-DETR sources

Maintained in-tree fork; edit directly, without a patch series.

- Origin: https://github.com/localai-org/rf-detr.cpp
- Base commit: `98d0f381b832ef08a608b65c7dd78db066ed8b9a`.
- Archive: `https://codeload.github.com/localai-org/rf-detr.cpp/tar.gz/98d0f381b832ef08a608b65c7dd78db066ed8b9a`
- Archive SHA-256: `5100a9b61a45cfd9f31be8bb60b8d05fd75456e90978907bbae57c65b8c972fe`.
- `src/*`, `include/rfdetr.h` and `scripts/*` retain their original relative
  paths and come from that snapshot, under Apache-2.0 (`LICENSE`).
- `third_party/stb/*` comes from the same snapshot; resize2 v2.18 is by Jeff
  Roberts and Jorge L Rodriguez, under the included MIT/public-domain terms.
- The CMake integration is libailo-owned. Upstream's GGML submodule, CLI,
  rendering and JSON facade are excluded. Shared GGML is supplied by libailo.

Modification notices in imported files identify adaptations. See `../../NOTICES`
for distribution attribution; model weights are separate inputs.
Local modifications are maintained by C89 Systems AB.
The F32 convolution composition in `src/transformer_ops.cpp` additionally
derives from GGML in llama.cpp v0.8.0 (MIT); it carries an inline notice.
