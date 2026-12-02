/* Copyright 2026 C89 Systems AB. SPDX-License-Identifier: Apache-2.0. */
/* Derived from the Kokoro converter in Vox v0.19.5 (Dariumi and contributors).
 */
#include "ailo/tts.h"
#include "ailo_model_internal.hpp"
#include <zlib.h>

#include <algorithm>
#include <array>
#include <cerrno>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <fcntl.h>
#include <limits>
#include <memory>
#include <sys/stat.h>
#include <unistd.h>

namespace {
using namespace ailo::model;
enum class asset { weights, voice, lexicons };
enum class encoding { f32, bf16, u8 };
struct entry {
  asset input;
  uint64_t address, offset;
  size_t count, compressed;
  uint64_t gain;
  size_t row;
  encoding type;
};
#include "ailo_kokoro_layout.inc"

constexpr const char *repo = "hexgrad/Kokoro-82M";
constexpr const char *revision = "f3ff3571791e39611d31c381e3a41a3af07b4987";
constexpr const char *model_file = "af_heart-bf16.tmod";
constexpr const char *variant = "kokoro-v1.0-vox-v0.19.5-misaki-0.9.4-native";
// Whole-file SHA-256 from the pinned Vox converter and upstream assets.
constexpr const char *prepared_sha =
    "f44da639c7b36e0d8e2d5581f44a680b47d11c9c874f4ea21bded6b31d58546c";
constexpr const char *wheel_path =
    "/packages/82/ec/"
    "0ee4110ddb54278b8f21c40a140370ae8f687036c4edf578316602697c56/"
    "misaki-0.9.4-py3-none-any.whl";
constexpr size_t block_size = 65536;
constexpr uint64_t manifest_size = sizeof(manifest) - 1;
constexpr uint64_t data_start = (64 + manifest_size + 4095) & ~uint64_t(4095);
constexpr uint64_t model_size = data_start + data_size;
static_assert(sizeof(float) == 4 && std::numeric_limits<float>::is_iec559);

void store(unsigned char *dst, uint64_t bits, unsigned length) {
  for (unsigned i = 0; i < length; ++i)
    dst[i] = static_cast<unsigned char>(bits >> (8 * i));
}

uint32_t load32(const unsigned char *src) {
  return uint32_t(src[0]) | uint32_t(src[1]) << 8 | uint32_t(src[2]) << 16 |
         uint32_t(src[3]) << 24;
}

float load_float(const unsigned char *bytes) {
  const uint32_t bits = load32(bytes);
  float result;
  std::memcpy(&result, &bits, sizeof(result));
  return result;
}

std::array<unsigned char, 64> header() {
  std::array<unsigned char, 64> result{};
  std::memcpy(result.data(), "VOXM", 4);
  result[4] = 1;
  store(result.data() + 16, 64, 8);
  store(result.data() + 24, manifest_size, 8);
  store(result.data() + 32, data_start, 8);
  store(result.data() + 40, data_size, 8);
  return result;
}

void read(int file, void *memory, size_t count, uint64_t offset) {
  auto *out = static_cast<unsigned char *>(memory);
  while (count != 0) {
    const auto size = pread(file, out, count, static_cast<off_t>(offset));
    if (size < 0 && errno == EINTR)
      continue;
    if (size <= 0)
      throw failure(AILO_IO_FAILED,
                    "Cannot read verified Kokoro archive bytes");
    offset += size;
    out += size;
    count -= size;
  }
}

void write(int file, const void *memory, size_t count, uint64_t offset) {
  const auto *input = static_cast<const unsigned char *>(memory);
  while (count != 0) {
    const auto size = pwrite(file, input, count, static_cast<off_t>(offset));
    if (size < 0 && errno == EINTR)
      continue;
    if (size <= 0)
      io_failure("Cannot write prepared Kokoro model");
    offset += size;
    input += size;
    count -= size;
  }
}

ailo_artifact_source pinned(const ailo_artifact_source &options,
                            const char *repository, const char *tag,
                            const char *file, const char *const *sha) {
  auto source = options;
  source.repo = repository;
  source.revision = tag;
  source.filename = file;
  source.sha256 = sha;
  source.sha256_count = 1;
  return source;
}

fd open_asset(const ailo_artifact_source &source, transport_policy policy) {
  char *located = nullptr;
  ailo_error error{};
  const auto status =
      acquire(&source, &located, &error, policy, validation::artifact);
  if (status != AILO_OK)
    throw failure(status, error.message);
  const std::unique_ptr<char, decltype(&ailo_string_free)> location(
      located, ailo_string_free);
  fd input(
      open(location.get(), O_RDONLY | O_CLOEXEC | O_NOFOLLOW | O_NONBLOCK));
  if (!input)
    io_failure("Cannot open verified Kokoro archive");
  return input;
}

fd open_weights(int derived, const plan &policy,
                const transport_policy &transport) {
  const auto &weights = policy.files.front();
  fd input;
  try {
    const auto shared = directory(policy.directory, false);
    input = existing_file(shared.get(), weights.name);
    if (input) {
      validate_file(input.get(), weights, policy, 1);
      return input;
    }
  } catch (const failure &error) {
    if (error.status != AILO_DOWNLOAD_FAILED ||
        (input && !policy.allow_download))
      throw;
  }
  if (!policy.allow_download)
    throw failure(AILO_DOWNLOAD_FAILED,
                  "Cached Kokoro weights are missing in offline mode");
  // Leave the shared cache entry alone. Unlink the fresh checkpoint before
  // download so the kernel releases it even if preparation is interrupted.
  input = partial_file(derived, weights.name).take_unlinked();
  download(input.get(), weights, policy, 1, transport);
  validate_file(input.get(), weights, policy, 1);
  return input;
}

struct buffers {
  std::vector<unsigned char> work = std::vector<unsigned char>(block_size);
  std::vector<unsigned char> other = std::vector<unsigned char>(block_size);
};

struct inflater {
  z_stream stream{};
  inflater() {
    const int status = inflateInit2(&stream, -MAX_WBITS);
    if (status == Z_MEM_ERROR)
      throw std::bad_alloc();
    if (status != Z_OK)
      throw failure(AILO_INTERNAL_ERROR, "Cannot start Misaki decompression");
  }
  ~inflater() { inflateEnd(&stream); }
};

void lexicon(int input, int output, const entry &item, buffers &scratch) {
  inflater decoder;
  auto &z = decoder.stream;
  size_t packed = 0, decoded = 0;
  int status;
  do {
    if (!z.avail_in) {
      const auto count =
          std::min(item.compressed - packed, scratch.work.size());
      read(input, scratch.work.data(), count, item.address + packed);
      packed += count;
      z.next_in = scratch.work.data();
      z.avail_in = static_cast<unsigned>(count);
    }
    z.next_out = scratch.other.data();
    z.avail_out = static_cast<unsigned>(scratch.other.size());
    status = inflate(&z, Z_NO_FLUSH);
    const auto count = scratch.other.size() - z.avail_out;
    if ((status != Z_OK && status != Z_STREAM_END) ||
        count > item.count - decoded)
      throw failure(AILO_MODEL_FAILED, "Invalid Misaki lexicon bytes");
    write(output, scratch.other.data(), count,
          data_start + item.offset + decoded);
    decoded += count;
  } while (status != Z_STREAM_END);
  if (decoded != item.count || z.avail_in || packed != item.compressed)
    throw failure(AILO_MODEL_FAILED, "Unexpected Misaki lexicon size");
}

void normalize(unsigned char *bytes, size_t count, size_t row,
               const unsigned char *gain) {
  for (size_t base = 0; base < count; base += row, gain += 4) {
    double sum = 0;
    auto *weights = bytes + 4 * base;
    for (size_t i = 0; i < row; ++i) {
      const double sample = load_float(weights + 4 * i);
      sum += sample * sample;
    }
    const double scale = load_float(gain) / std::sqrt(sum);
    for (size_t i = 0; i < row; ++i) {
      auto *word = weights + 4 * i;
      const float normalized = static_cast<float>(load_float(word) * scale);
      uint32_t bits;
      std::memcpy(&bits, &normalized, sizeof(bits));
      store(word, bits, 4);
    }
  }
}

void tensor(int input, int output, const entry &item, buffers &scratch) {
  auto *bytes = scratch.work.data();
  const size_t capacity = scratch.work.size() / 4;
  const size_t block = item.row ? capacity / item.row * item.row : capacity;
  if (!block || (item.row && item.count % item.row != 0))
    throw failure(AILO_INTERNAL_ERROR, "Unexpected Kokoro tensor row length");
  const size_t width = item.type == encoding::bf16 ? 2 : 4;
  for (size_t offset = 0; offset < item.count;) {
    const auto count = std::min(block, item.count - offset);
    read(input, bytes, 4 * count, item.address + 4 * offset);
    if (item.row) {
      read(input, scratch.other.data(), 4 * (count / item.row),
           item.gain + 4 * (offset / item.row));
      normalize(bytes, count, item.row, scratch.other.data());
    }
    if (width == 2) {
      // Round IEEE binary32 to bfloat16 using round-to-nearest-even.
      for (size_t i = 0; i < count; ++i) {
        const uint32_t bits = load32(bytes + 4 * i);
        store(bytes + 2 * i, (bits + 0x7fffU + ((bits >> 16) & 1U)) >> 16, 2);
      }
    }
    write(output, bytes, width * count,
          data_start + item.offset + width * offset);
    offset += count;
  }
}

void verify_output(int handle, const plan &policy) {
  struct stat info{};
  if (fstat(handle, &info) != 0)
    io_failure("Cannot inspect prepared Kokoro model");
  if (!S_ISREG(info.st_mode))
    throw failure(AILO_IO_FAILED,
                  "Prepared Kokoro cache entry must be a regular file");
  if (info.st_size != static_cast<off_t>(model_size))
    throw failure(AILO_MODEL_FAILED,
                  "Unexpected size in prepared Kokoro cache");
  try {
    validate_file(handle, {model_file, {}, prepared_sha}, policy, 1);
  } catch (const failure &error) {
    if (error.status != AILO_DOWNLOAD_FAILED)
      throw;
    throw failure(AILO_MODEL_FAILED, "Prepared Kokoro checksum mismatch");
  }
}

bool verified_output(const fd &handle, const plan &policy) {
  if (!handle)
    return false;
  try {
    verify_output(handle.get(), policy);
    return true;
  } catch (const failure &error) {
    if (error.status != AILO_MODEL_FAILED)
      throw;
    return false;
  }
}

std::string prepare(const ailo_artifact_source &options) {
  const char *const weights_digest[]{weights_sha};
  const char *const voice_digest[]{voice_sha};
  const char *const wheel_digest[]{lexicons_sha};
  const auto weights =
      pinned(options, repo, revision, "kokoro-v1_0.pth", weights_digest);
  auto policy = make_plan(&weights, validation::artifact);
  policy.lock_name = ".ailo-kokoro.lock";
  if (model_size > policy.max_bytes)
    throw failure(AILO_OUT_OF_RANGE, "Prepared Kokoro model exceeds max_bytes");
  const auto location = cache_root(options) + "/derived/" + variant;
  fd cache;
  try {
    cache = directory(location, false);
  } catch (const failure &error) {
    if (error.status != AILO_DOWNLOAD_FAILED)
      throw;
    cache = directory(location, true);
  }
  notify(policy, 1, 0, model_size);
  // Writers publish atomically. Reuse an existing model even on a read-only
  // cache, and check again under the lock before preparing a replacement.
  if (verified_output(existing_file(cache.get(), model_file), policy))
    return location + "/" + model_file;
  const publication_lock guard(cache.get(), policy);
  const auto ready = existing_file(cache.get(), model_file);
  if (verified_output(ready, policy))
    return location + "/" + model_file;
  if (ready) {
    struct stat damaged{};
    if (fstat(ready.get(), &damaged))
      io_failure("Cannot inspect invalid prepared Kokoro model");
    if (damaged.st_uid != geteuid())
      throw failure(AILO_IO_FAILED,
                    "Invalid prepared Kokoro model belongs to another user");
  }

  const transport_policy hugging_face{"https://huggingface.co", nullptr};
  const auto checkpoint = open_weights(cache.get(), policy, hugging_face);
  const auto voice = open_asset(
      pinned(options, repo, revision, "voices/af_heart.pt", voice_digest),
      hugging_face);
  auto wheel = pinned(options, "hexgrad/misaki", "0.9.4-pypi",
                      "misaki-0.9.4-py3-none-any.whl", wheel_digest);
  wheel.bearer_token = nullptr;
  const auto dictionaries = open_asset(
      wheel, {"https://files.pythonhosted.org", nullptr, wheel_path});

  partial_file output(cache.get(), model_file);
  if (ftruncate(output.get(), static_cast<off_t>(model_size)) != 0)
    io_failure("Cannot size the prepared Kokoro model");
  const auto file_header = header();
  write(output.get(), file_header.data(), file_header.size(), 0);
  write(output.get(), manifest, manifest_size, file_header.size());
  // SHA-256 verification selects the exact layout generated at development
  // time. Conversion reads those tensor and lexicon ranges directly.
  buffers scratch;
  for (const auto &item : layout) {
    notify(policy, 1, data_start + item.offset, model_size);
    if (item.input == asset::lexicons)
      lexicon(dictionaries.get(), output.get(), item, scratch);
    else
      tensor(item.input == asset::voice ? voice.get() : checkpoint.get(),
             output.get(), item, scratch);
  }
  notify(policy, 1, model_size, model_size);
  verify_output(output.get(), policy);
  // Keep the original entry until a complete replacement is ready.
  output.publish(model_file, bool(ready));
  return location + "/" + model_file;
}
} // namespace

extern "C" __attribute__((visibility("default"))) ailo_status
ailo_tts_model_acquire(const ailo_tts_model_config *config, char **out,
                       ailo_error *error) {
  ailo_error_clear(error);
  if (out)
    *out = nullptr;
  if (!config || !out)
    return ailo_error_set(error, AILO_INVALID_ARGUMENT,
                          "Kokoro model source is required");
  const auto &source = config->source;
  if (source.local_path || source.repo || source.revision || source.filename ||
      source.sha256 || source.sha256_count)
    return ailo_artifact_acquire(&source, out, error);
  if (source.split_shards ||
      (config->speaker && std::strcmp(config->speaker, "af_heart")))
    return ailo_error_set(
        error, AILO_INVALID_ARGUMENT,
        "Use a supplied Kokoro .tmod for a different speaker");
  try {
    const auto model = prepare(source);
    *out = static_cast<char *>(std::malloc(model.size() + 1));
    if (!*out)
      throw std::bad_alloc();
    std::memcpy(*out, model.c_str(), model.size() + 1);
    return AILO_OK;
  } catch (const failure &e) {
    return ailo_error_set(error, e.status, e.what());
  } catch (const std::bad_alloc &) {
    return ailo_error_set(error, AILO_NO_MEMORY,
                          "Kokoro preparation allocation failed");
  } catch (...) {
    return ailo_error_set(error, AILO_INTERNAL_ERROR,
                          "Kokoro preparation failed");
  }
}
