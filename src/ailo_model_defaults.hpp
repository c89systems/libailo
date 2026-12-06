/* Copyright 2026 C89 Systems AB. SPDX-License-Identifier: MIT. */
#ifndef AILO_MODEL_DEFAULTS_HPP
#define AILO_MODEL_DEFAULTS_HPP

#include "ailo/artifact.h"
#include <cstring>

namespace ailo {
namespace model {

struct model_pin {
  const char *repo, *revision, *file, *sha256;
};

inline constexpr model_pin text_default{
    "bartowski/Qwen2.5-0.5B-Instruct-GGUF",
    "c6f6d6134e86f8c53897f3d892b3a3da0143e8bc",
    "Qwen2.5-0.5B-Instruct-Q4_K_M.gguf",
    "6eb923e7d26e9cea28811e1a8e852009b21242fb157b26149d3b188f3a8c8653"};
inline constexpr model_pin server_text_default{
    "HugeFace5Y/Qwen3-4B-Instruct-2507-Q4_K_M-GGUF",
    "558885470fcc423d11af65bb57ea7a63291c85fe",
    "qwen3-4b-instruct-2507-q4_k_m.gguf",
    "1571ec5115bcfed4b4327fc27b5f44ea284806caf5331eef89326191c9b031d6"};
inline constexpr model_pin vision_language_default{
    "ggml-org/SmolVLM-256M-Instruct-GGUF",
    "b9e4379657e1450d04d02eec8e345667265b0a00",
    "SmolVLM-256M-Instruct-Q8_0.gguf",
    "2a31195d3769c0b0fd0a4906201666108834848db768af11de1d2cef7cd35e65"};
inline constexpr model_pin vision_projector_default{
    vision_language_default.repo, vision_language_default.revision,
    "mmproj-SmolVLM-256M-Instruct-Q8_0.gguf",
    "7e943f7c53f0382a6fc41b6ee0c2def63ba4fded9ab8ed039cc9e2ab905e0edd"};
inline constexpr model_pin audio_language_default{
    "ggml-org/Qwen3-ASR-0.6B-GGUF", "928ab958557df9aa2ef1c93e0e83c7ad0933fae2",
    "Qwen3-ASR-0.6B-Q8_0.gguf",
    "bca259818b50ca7c4c05e9bdb35a5dc04fa039653a6d6f3f0f331f96f6aa1971"};
inline constexpr model_pin audio_projector_default{
    audio_language_default.repo, audio_language_default.revision,
    "mmproj-Qwen3-ASR-0.6B-Q8_0.gguf",
    "41a342b5e4c514e968cb756de6cd1b7be39eff43c44c57a2ef5fc6522e36603d"};
inline constexpr model_pin recognizer_default{
    "mudler/parakeet-cpp-gguf", "07a08a3a405d20c5434b9a1442f6e6cf571f57ad",
    "realtime_eou_120m-v1-q8_0.gguf",
    "62616b914d6f5a683a5dea672df055b57de5c49dddf871b8b44b9c814dc3d896"};
inline constexpr model_pin vad_default{
    recognizer_default.repo, recognizer_default.revision, "silero-vad-f32.gguf",
    "1398e5ce230bd8f20c06f825ed3a41dc4528ef7e6fe8f8ec8a5b7aedefbee943"};
inline constexpr model_pin diarization_default{
    recognizer_default.repo, recognizer_default.revision,
    "nemotron-3-diarization-q8_0.gguf",
    "76c5bb1fb20d82706142ad32769b7ab496d2458489473a000fd7074c52ceec22"};
inline constexpr model_pin rfdetr_default{
    "mudler/rfdetr-cpp-nano", "c3dc0c037df499f5503545247df6618415fca643",
    "rfdetr-nano-f16.gguf",
    "d798cc448faa53209b88fc905c91beb1dd104634b95f6948cc4877540a8fd3ee"};

inline bool has_source(const ailo_artifact_source &source) {
  return (source.local_path && *source.local_path) ||
         (source.repo && *source.repo) ||
         (source.revision && *source.revision) ||
         (source.filename && *source.filename);
}

inline bool matches_pin(const ailo_artifact_source &source,
                        const model_pin &pin) {
  return (!source.local_path || !*source.local_path) && source.repo &&
         source.revision && source.filename &&
         std::strcmp(source.repo, pin.repo) == 0 &&
         std::strcmp(source.revision, pin.revision) == 0 &&
         std::strcmp(source.filename, pin.file) == 0;
}

inline ailo_artifact_source with_default(ailo_artifact_source source,
                                         const model_pin &pin) {
  if (!has_source(source)) {
    source.repo = pin.repo;
    source.revision = pin.revision;
    source.filename = pin.file;
    source.sha256 = &pin.sha256;
    source.sha256_count = 1;
  }
  return source;
}

} // namespace model
} // namespace ailo
#endif
