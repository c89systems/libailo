#include "ailo-cache-build.h"
#include "ailo_cache_internal.hpp"
#include "ailo_file_stat_internal.hpp"
#include "ailo_media_internal.hpp"
#include "ailo_model_internal.hpp"
#include "src/llama-model.h"
#include <cerrno>
#include <cstring>
#include <fcntl.h>
#include <openssl/evp.h>
#include <sys/stat.h>
#include <unistd.h>
#include <vector>

namespace ailo {
namespace client {
namespace {
std::string file_digest(state &self, const std::string &path) {
  model::fd file(
      open(path.c_str(), O_RDONLY | O_CLOEXEC | O_NOFOLLOW | O_NONBLOCK));
  struct stat before{}, after{};
  if (!file || fstat(file.get(), &before) || !S_ISREG(before.st_mode))
    throw failure(AILO_IO_FAILED, "Cannot hash a regular loaded model shard");
  std::unique_ptr<EVP_MD_CTX, decltype(&EVP_MD_CTX_free)> digest(
      EVP_MD_CTX_new(), EVP_MD_CTX_free);
  if (!digest)
    throw std::bad_alloc();
  if (EVP_DigestInit_ex(digest.get(), EVP_sha256(), nullptr) != 1)
    throw failure(AILO_INTERNAL_ERROR,
                  "Cannot initialize model cache identity");
  // Identity can be computed inside an HTTP worker with a default musl stack.
  std::vector<unsigned char> block(65536);
  off_t offset = 0;
  while (offset < before.st_size) {
    if (self.is_cancelled())
      throw failure(AILO_CANCELLED, "Model hashing cancelled");
    ssize_t size;
    do {
      size = pread(file.get(), block.data(), block.size(), offset);
    } while (size < 0 && errno == EINTR);
    if (size <= 0 || size > before.st_size - offset)
      throw failure(AILO_IO_FAILED,
                    "Loaded model changed during cache hashing");
    if (EVP_DigestUpdate(digest.get(), block.data(),
                         static_cast<size_t>(size)) != 1)
      throw failure(AILO_INTERNAL_ERROR, "Cannot update model cache identity");
    offset += size;
  }
  if (fstat(file.get(), &after) || !file_unchanged(before, after))
    throw failure(AILO_IO_FAILED, "Loaded model changed during cache hashing");
  unsigned char bytes[32];
  unsigned size = 0;
  if (EVP_DigestFinal_ex(digest.get(), bytes, &size) != 1 ||
      size != sizeof(bytes))
    throw failure(AILO_INTERNAL_ERROR, "Cannot finish model cache identity");
  static const char hex[] = "0123456789abcdef";
  std::string result;
  for (auto ch : bytes) {
    result += hex[ch >> 4];
    result += hex[ch & 15];
  }
  return result;
}
} // namespace

std::string loaded_file_digest(state &self, const std::string &path) {
  return file_digest(self, path);
}

void identify_cache(state &self, bool required) {
  if (!self.cache_identity.empty() ||
      (!required && (!self.cache || !self.cache->available())))
    return;
  try {
    auto lock = self.lock_shared_model();
    if (self.shared_model && !self.shared_model->cache_identity.empty()) {
      self.conversation_identity = self.shared_model->conversation_identity;
      self.cache_identity = self.shared_model->cache_identity;
      return;
    }
    std::string identity, canonical = "ailo-canonical-model-template:";
    auto add = [&](const std::string &value) {
      identity += std::to_string(value.size());
      identity += ':';
      identity += value;
    };
    add(AILO_CACHE_BUILD_ID);
    add(llama_print_system_info());
    add(self.source.repo);
    add(self.source.revision);
    add(self.source.filename);
    ailo_model_source source = self.source.value;
    // Use acquired paths, never a possibly changed cwd/XDG environment.
    source.local_path = self.path.c_str();
    source.repo = source.revision = source.filename = nullptr;
    source.sha256 = nullptr;
    source.sha256_count = 0;
    const auto split_count = metadata(self.model.get(), "split.count");
    if (!split_count.empty() && split_count != "1")
      source.split_shards = 1;
    auto paths = self.local_shards;
    if (paths.empty())
      for (const auto &file : model::make_plan(&source).files)
        paths.push_back(file.path);
    auto add_semantic = [&](const std::string &value) {
      canonical += std::to_string(value.size()) + ':' + value;
      add(value);
    };
    for (size_t i = 0; i < paths.size(); ++i) {
      const bool verified = paths.size() == self.source.digests.size() &&
                            !self.source.digests[i].empty();
      auto digest =
          verified ? self.source.digests[i] : file_digest(self, paths[i]);
      for (char &ch : digest)
        if (ch >= 'A' && ch <= 'F')
          ch = static_cast<char>(ch - 'A' + 'a');
      add_semantic(digest);
    }
    const char *tmpl =
        self.config.chat_template
            ? self.config.chat_template
            : llama_model_chat_template(self.model.get(), nullptr);
    add_semantic(tmpl ? tmpl : "");
    if (self.media) {
      add_semantic(self.media->digest);
      add_semantic("ailo-media-preprocessing:rgb-area512-f32mono");
      add(self.media->actual_device);
    }
    self.conversation_identity =
        model::digest_hex(canonical.data(), canonical.size());
    add(std::to_string(llama_n_ctx(self.context.get())));
    add(std::to_string(llama_n_batch(self.context.get())));
    add(std::to_string(llama_n_ubatch(self.context.get())));
    add(std::to_string(self.config.threads));
    add(std::to_string(self.actual));
    add(std::to_string(self.config.gpu_layers));
    for (const auto &device : self.selected_info) {
      add(device.id);
      add(device.driver_uuid);
      add(device.driver);
    }
    auto device_identity = [&](ggml_backend_dev_t device) {
      if (!device) {
        add("none");
        return;
      }
      ggml_backend_dev_props properties{};
      ggml_backend_dev_get_props(device, &properties);
      add(properties.name ? properties.name : "");
      add(properties.description ? properties.description : "");
      add(properties.device_id ? properties.device_id : "");
      add(ggml_backend_buft_name(ggml_backend_dev_buffer_type(device)));
    };
    for (auto device : self.selected)
      if (device)
        device_identity(device);
    // Automatic layer placement depends on available device memory at load.
    // Bind the actual placement, not only the requested device list.
    add(std::to_string(self.model->n_gpu_layers()));
    add(std::to_string(self.model->split_mode()));
    for (int i = 0; i < llama_model_n_layer(self.model.get()); ++i) {
      device_identity(self.model->dev_layer(i));
      add(ggml_backend_buft_name(self.model->select_buft(i)));
    }
    device_identity(self.model->dev_output());
    self.cache_identity = model::digest_hex(identity.data(), identity.size());
    if (self.shared_model) {
      self.shared_model->conversation_identity = self.conversation_identity;
      self.shared_model->cache_identity = self.cache_identity;
    }
  } catch (const model::failure &error) {
    throw failure(error.status, error.what());
  }
}
} // namespace client
} // namespace ailo
