#include "ailo/speech.h"
#include "ailo_error_internal.h"
#include "ailo_image_decode_internal.hpp"
#include "ailo_media_internal.hpp"
#include "ailo_speech_text_internal.hpp"
#include <algorithm>
#include <array>
#include <climits>
#include <cmath>
#include <cstddef>
#include <cstdlib>
#include <cstring>
#include <exception>

namespace {
struct codec_memory {
  const std::function<void(size_t)> &reserve;
  size_t live = 0, peak = 0;
  std::exception_ptr failure;
  bool allocation_failed = false;
  void check() {
    if (failure)
      std::rethrow_exception(failure);
    if (allocation_failed)
      throw std::bad_alloc();
  }
};
struct alignas(std::max_align_t) codec_allocation {
  size_t size;
};
thread_local codec_memory *active_codec_memory = nullptr;
void *codec_malloc(size_t size) noexcept {
  auto &memory = *active_codec_memory;
  if (memory.failure || memory.allocation_failed)
    return nullptr;
  if (size > SIZE_MAX - sizeof(codec_allocation) ||
      size + sizeof(codec_allocation) > SIZE_MAX - memory.live) {
    memory.allocation_failed = true;
    return nullptr;
  }
  const size_t charge = size + sizeof(codec_allocation);
  try {
    const size_t next = memory.live + charge;
    if (next > memory.peak) {
      memory.reserve(next - memory.peak);
      memory.peak = next;
    }
  } catch (...) {
    // Let stb clean its C allocation paths before rethrowing at the bridge.
    memory.failure = std::current_exception();
    return nullptr;
  }
  auto *allocation = static_cast<codec_allocation *>(std::malloc(charge));
  if (!allocation) {
    memory.allocation_failed = true;
    return nullptr;
  }
  allocation->size = size;
  memory.live += charge;
  return allocation + 1;
}
void codec_free(void *p) noexcept {
  if (!p)
    return;
  auto *allocation = static_cast<codec_allocation *>(p) - 1;
  active_codec_memory->live -= allocation->size + sizeof(codec_allocation);
  std::free(allocation);
}
void *codec_realloc(void *p, size_t size) noexcept {
  auto *output = codec_malloc(size);
  if (output && p) {
    const auto *allocation = static_cast<codec_allocation *>(p) - 1;
    std::memcpy(output, p, std::min(size, allocation->size));
    codec_free(p);
  }
  return output;
}
struct codec_scope {
  codec_memory *previous;
  explicit codec_scope(codec_memory &m) : previous(active_codec_memory) {
    active_codec_memory = &m;
  }
  ~codec_scope() { active_codec_memory = previous; }
};
} // namespace

#define STB_IMAGE_IMPLEMENTATION
#define STB_IMAGE_STATIC
#define STBI_NO_STDIO
#define STBI_ONLY_JPEG
#define STBI_ONLY_PNG
#define STBI_MALLOC(n) codec_malloc(n)
#define STBI_FREE(p) codec_free(p)
#define STBI_REALLOC_SIZED(p, old_size, new_size) codec_realloc(p, new_size)
#include <stb/stb_image.h>
#define MINIAUDIO_IMPLEMENTATION
#define MA_NO_ENCODING
#define MA_NO_DEVICE_IO
#define MA_NO_RESOURCE_MANAGER
#define MA_NO_NODE_GRAPH
#define MA_NO_ENGINE
#define MA_NO_GENERATION
// Keep synthesis overshoot in float until the streamed file path can scale it.
#define MA_DR_MP3_FLOAT_OUTPUT
#define MA_API static
/* Isolate miniaudio's one non-MA_API global from mtmd's decoder instance. */
#define ma_atomic_global_lock ailo_media_decoder_atomic_lock
#include <miniaudio/miniaudio.h>

namespace ailo {
namespace image {
void decode(
    const void *data, size_t size, size_t max_pixels,
    const std::function<void(size_t)> &reserve,
    const std::function<bool()> &cancelled,
    const std::function<void(const unsigned char *, int, int)> &consume) {
  const auto *bytes = static_cast<const unsigned char *>(data);
  const auto format = client::media_format(bytes, size, AILO_CONTENT_IMAGE);
  if (format == "png") {
    size_t offset = 8;
    bool ended = false;
    while (offset <= size && size - offset >= 12) {
      const auto *p = bytes + offset;
      const uint32_t length = uint32_t(p[0]) << 24 | uint32_t(p[1]) << 16 |
                              uint32_t(p[2]) << 8 | uint32_t(p[3]);
      if (length > size - offset - 12)
        throw client::failure(AILO_INVALID_ARGUMENT, "PNG chunk is truncated");
      if (!std::memcmp(p + 4, "acTL", 4) || !std::memcmp(p + 4, "fcTL", 4) ||
          !std::memcmp(p + 4, "fdAT", 4))
        throw client::failure(
            AILO_UNSUPPORTED,
            "Animated image input requires a video/frame adapter");
      offset += static_cast<size_t>(length) + 12;
      if (!std::memcmp(p + 4, "IEND", 4)) {
        ended = length == 0;
        break;
      }
    }
    if (!ended || offset != size)
      throw client::failure(AILO_INVALID_ARGUMENT,
                            "PNG is incomplete or has trailing data");
  } else if (size < 4 || bytes[size - 2] != 255 || bytes[size - 1] != 217)
    throw client::failure(AILO_INVALID_ARGUMENT,
                          "JPEG is incomplete or has trailing data");
  codec_memory memory{reserve, 0, 0, {}, false};
  codec_scope scope(memory);
  int width = 0, height = 0, channels = 0;
  if (size > INT_MAX ||
      !stbi_info_from_memory(bytes, static_cast<int>(size), &width, &height,
                             &channels) ||
      width <= 0 || height <= 0) {
    memory.check();
    throw client::failure(AILO_INVALID_ARGUMENT,
                          "Invalid encoded image header");
  }
  if (static_cast<size_t>(width) > max_pixels / static_cast<size_t>(height))
    throw pixel_limit();
  // stb's public memory loader discards the input cursor. Use the same
  // loader with its context so JPEG framing ends at the decoded image.
  stbi__context input;
  stbi__start_mem(&input, bytes, static_cast<int>(size));
  std::unique_ptr<stbi_uc, decltype(&stbi_image_free)> image(
      stbi__load_and_postprocess_8bit(&input, &width, &height, &channels, 3),
      stbi_image_free);
  if (!image) {
    memory.check();
    throw client::failure(AILO_INVALID_ARGUMENT, "Image decoding failed");
  }
  if (format == "jpeg" && input.img_buffer != input.img_buffer_end)
    throw client::failure(AILO_INVALID_ARGUMENT, "JPEG has trailing data");
  if (cancelled())
    throw client::failure(AILO_CANCELLED, "Image decoding cancelled");
  consume(image.get(), width, height);
}
} // namespace image
} // namespace ailo

namespace ailo {
namespace client {
std::string media_format(const void *data, size_t size,
                         ailo_content_kind kind) {
  if (!data || !size)
    throw failure(AILO_INVALID_ARGUMENT, "Media payload is empty");
  const auto *p = static_cast<const unsigned char *>(data);
  if (kind == AILO_CONTENT_IMAGE) {
    const unsigned char png[] = {137, 80, 78, 71, 13, 10, 26, 10};
    if (size >= sizeof(png) && !std::memcmp(p, png, sizeof(png)))
      return "png";
    if (size >= 3 && p[0] == 255 && p[1] == 216 && p[2] == 255)
      return "jpeg";
  } else if (kind == AILO_CONTENT_AUDIO) {
    if (size >= 12 && !std::memcmp(p, "RIFF", 4) &&
        !std::memcmp(p + 8, "WAVE", 4))
      return "wav";
    if (size >= 4 && !std::memcmp(p, "fLaC", 4))
      return "flac";
    if (size >= 3 &&
        (!std::memcmp(p, "ID3", 3) || (p[0] == 255 && (p[1] & 224) == 224)))
      return "mp3";
  }
  throw failure(AILO_UNSUPPORTED, "Unsupported encoded image/audio format");
}
const char *media_mime(const std::string &format) {
  if (format == "png")
    return "image/png";
  if (format == "jpeg")
    return "image/jpeg";
  if (format == "wav")
    return "audio/wav";
  if (format == "mp3")
    return "audio/mpeg";
  if (format == "flac")
    return "audio/flac";
  throw failure(AILO_UNSUPPORTED, "Unsupported media format");
}
mtmd_bitmap *decode_media(state &self, ailo_content_kind kind,
                          std::string_view encoded, ailo_media_detail detail,
                          const std::function<void(size_t)> &reserve) {
  const auto &limits = self.media->config;
  const auto *bytes = reinterpret_cast<const unsigned char *>(encoded.data());
  if (kind == AILO_CONTENT_IMAGE) {
    mtmd_bitmap *result = nullptr;
    image::decode(
        bytes, encoded.size(), limits.max_image_pixels, reserve,
        [&] { return self.is_cancelled(); },
        [&](const unsigned char *image, int width, int height) {
          const size_t pixels =
              static_cast<size_t>(width) * static_cast<size_t>(height);
          if (detail == AILO_MEDIA_DETAIL_LOW &&
              std::max(width, height) > 512) {
            const double scale = 512.0 / std::max(width, height);
            const int nx = std::max(1, static_cast<int>(width * scale));
            const int ny = std::max(1, static_cast<int>(height * scale));
            reserve(static_cast<size_t>(nx) * static_cast<size_t>(ny) * 6);
            std::vector<unsigned char> resized(static_cast<size_t>(nx) *
                                               static_cast<size_t>(ny) * 3);
            // Area averages avoid inventing texture when selecting coarse
            // detail.
            for (int y = 0; y < ny; ++y) {
              if (self.is_cancelled())
                throw failure(AILO_CANCELLED, "Image resizing cancelled");
              const int y0 = static_cast<int>(static_cast<size_t>(y) *
                                              static_cast<size_t>(height) /
                                              static_cast<size_t>(ny));
              const int y1 = static_cast<int>(static_cast<size_t>(y + 1) *
                                              static_cast<size_t>(height) /
                                              static_cast<size_t>(ny));
              for (int x = 0; x < nx; ++x) {
                const int x0 = static_cast<int>(static_cast<size_t>(x) *
                                                static_cast<size_t>(width) /
                                                static_cast<size_t>(nx));
                const int x1 = static_cast<int>(static_cast<size_t>(x + 1) *
                                                static_cast<size_t>(width) /
                                                static_cast<size_t>(nx));
                const unsigned n = static_cast<unsigned>((x1 - x0) * (y1 - y0));
                for (unsigned c = 0; c < 3; ++c) {
                  uint64_t sum = 0;
                  for (int yy = y0; yy < y1; ++yy)
                    for (int xx = x0; xx < x1; ++xx)
                      sum += image[(static_cast<size_t>(yy) *
                                        static_cast<size_t>(width) +
                                    static_cast<size_t>(xx)) *
                                       3 +
                                   c];
                  resized[(static_cast<size_t>(y) * static_cast<size_t>(nx) +
                           static_cast<size_t>(x)) *
                              3 +
                          c] = static_cast<unsigned char>(sum / n);
                }
              }
            }
            result =
                mtmd_bitmap_init(static_cast<uint32_t>(nx),
                                 static_cast<uint32_t>(ny), resized.data());
            return;
          }
          reserve(pixels * 3);
          result = mtmd_bitmap_init(static_cast<uint32_t>(width),
                                    static_cast<uint32_t>(height), image);
        });
    return result;
  }
  const int rate = mtmd_get_audio_sample_rate(self.media->context.get());
  return decode_audio(self, encoded, rate, reserve);
}
mtmd_bitmap *decode_audio(state &self, std::string_view encoded, int rate,
                          const std::function<void(size_t)> &reserve) {
  const auto &limits = self.media->config;
  const auto *bytes = reinterpret_cast<const unsigned char *>(encoded.data());
  if (rate <= 0 || rate > 384000)
    throw failure(AILO_UNSUPPORTED,
                  "Audio encoder has no supported sample rate");
  auto config =
      ma_decoder_config_init(ma_format_f32, 1, static_cast<ma_uint32>(rate));
  codec_memory memory{reserve, 0, 0, {}, false};
  codec_scope scope(memory);
  config.allocationCallbacks.onMalloc = [](size_t n, void *) {
    return codec_malloc(n);
  };
  config.allocationCallbacks.onRealloc = [](void *p, size_t n, void *) {
    return codec_realloc(p, n);
  };
  config.allocationCallbacks.onFree = [](void *p, void *) { codec_free(p); };
  ma_decoder decoder;
  if (ma_decoder_init_memory(bytes, encoded.size(), &config, &decoder) !=
      MA_SUCCESS) {
    memory.check();
    throw failure(AILO_INVALID_ARGUMENT,
                  "Audio decoding initialization failed");
  }
  struct cleanup {
    ma_decoder &decoder;
    ~cleanup() { ma_decoder_uninit(&decoder); }
  } guard{decoder};
  ma_uint64 frames = 0;
  if (ma_decoder_get_length_in_pcm_frames(&decoder, &frames) != MA_SUCCESS ||
      !frames) {
    memory.check();
    throw failure(AILO_INVALID_ARGUMENT,
                  "Cannot determine finite decoded audio length");
  }
  const uint64_t maximum =
      uint64_t(limits.max_audio_seconds) * static_cast<unsigned>(rate);
  if (frames > maximum ||
      frames > limits.max_decoded_bytes / (2 * sizeof(float)))
    throw failure(AILO_OUT_OF_RANGE,
                  "Decoded audio exceeds its duration or memory limit");
  reserve(static_cast<size_t>(frames) * sizeof(float) * 2);
  std::vector<float> samples(static_cast<size_t>(frames));
  ma_uint64 offset = 0;
  while (offset < frames) {
    if (self.is_cancelled())
      throw failure(AILO_CANCELLED, "Audio decoding cancelled");
    const auto n = std::min(frames - offset, ma_uint64(4096));
    ma_uint64 got = 0;
    const auto result =
        ma_decoder_read_pcm_frames(&decoder, samples.data() + offset, n, &got);
    if ((result != MA_SUCCESS && result != MA_AT_END) || !got || got > n) {
      memory.check();
      throw failure(AILO_INVALID_ARGUMENT,
                    "Encoded audio is truncated or corrupt");
    }
    offset += got;
  }
  for (float value : samples)
    if (!std::isfinite(value))
      throw failure(AILO_INVALID_ARGUMENT, "Audio contains non-finite samples");
  return mtmd_bitmap_init_from_audio(samples.size(), samples.data());
}

ailo_status
decode_audio_file(const char *path,
                  const std::function<ailo_status(const float *, size_t)> &sink,
                  ailo_error *error) {
  // This includes decoder workspace, resampling, and any container metadata
  // retained by the codec. The decoded output is another 1.25 KiB.
  constexpr size_t budget = 768 * 1024;
  size_t reserved = 0;
  const std::function<void(size_t)> reserve = [&](size_t n) {
    if (n > budget - reserved)
      throw failure(AILO_OUT_OF_RANGE,
                    "Audio decoding exceeded its 768 KiB budget");
    reserved += n;
  };
  try {
    codec_memory memory{reserve, 0, 0, {}, false};
    codec_scope scope(memory);
    auto config =
        ma_decoder_config_init(ma_format_f32, 1, AILO_SPEECH_SAMPLE_RATE);
    config.allocationCallbacks.onMalloc = [](size_t n, void *) {
      return codec_malloc(n);
    };
    config.allocationCallbacks.onRealloc = [](void *p, size_t n, void *) {
      return codec_realloc(p, n);
    };
    config.allocationCallbacks.onFree = [](void *p, void *) { codec_free(p); };
    ma_decoder decoder;
    if (ma_decoder_init_file(path, &config, &decoder) != MA_SUCCESS) {
      memory.check();
      return ailo_error_set(error, AILO_IO_FAILED,
                            "Cannot open or identify WAV, MP3 or FLAC audio");
    }
    struct close_decoder {
      ma_decoder &decoder;
      ~close_decoder() { ma_decoder_uninit(&decoder); }
    } close{decoder};
    ma_uint64 flac_frames = 0;
    // FLAC's STREAMINFO count and the backend cursor are in native frames.
    // Query only FLAC here: a duration query may scan an unindexed MP3.
    if (decoder.pBackendVTable == &g_ma_decoding_backend_vtable_flac &&
        ma_data_source_get_length_in_pcm_frames(decoder.pBackend,
                                                &flac_frames) != MA_SUCCESS)
      return ailo_error_set(error, AILO_INVALID_ARGUMENT,
                            "Cannot read the FLAC sample count");
    std::array<float, AILO_SPEECH_SAMPLE_RATE / 50> pcm;
    for (;;) {
      ma_uint64 frames = 0;
      const auto result =
          ma_decoder_read_pcm_frames(&decoder, pcm.data(), pcm.size(), &frames);
      memory.check();
      if ((result != MA_SUCCESS && result != MA_AT_END) ||
          frames > pcm.size() || (!frames && result == MA_SUCCESS))
        return ailo_error_set(error, AILO_INVALID_ARGUMENT,
                              "Invalid encoded audio");
      if (frames) {
        float peak = 1.0f;
        for (size_t i = 0; i < frames; ++i) {
          if (!std::isfinite(pcm[i]))
            return ailo_error_set(error, AILO_INVALID_ARGUMENT,
                                  "Audio contains non-finite samples");
          peak = std::max(peak, std::abs(pcm[i]));
        }
        // Float WAV and lossy decode/resampling can exceed full scale. A
        // single gain for the existing 20 ms block preserves its peak shape.
        if (peak > 1.0f)
          for (size_t i = 0; i < frames; ++i)
            pcm[i] /= peak;
        const auto status = sink(pcm.data(), static_cast<size_t>(frames));
        if (status != AILO_OK)
          return status;
      }
      if (result == MA_AT_END) {
        ma_uint64 cursor = 0;
        if (flac_frames && (ma_data_source_get_cursor_in_pcm_frames(
                                decoder.pBackend, &cursor) != MA_SUCCESS ||
                            cursor < flac_frames))
          return ailo_error_set(error, AILO_INVALID_ARGUMENT,
                                "FLAC ended before its declared sample count");
        return AILO_OK;
      }
    }
  } catch (const failure &problem) {
    return ailo_error_set(error, problem.status, problem.what());
  } catch (const std::bad_alloc &) {
    return ailo_error_set(error, AILO_NO_MEMORY,
                          "Audio decoding allocation failed");
  }
}
} // namespace client
} // namespace ailo
