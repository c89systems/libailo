#include "ailo_cache_internal.hpp"
#include "ailo_client_internal.hpp"
#include "ailo_compaction_internal.hpp"
#include "ailo_continuation_internal.hpp"
#include "ailo_logging_internal.hpp"
#include "ailo_media_internal.hpp"
#include "ailo_model_defaults.hpp"
#include "ailo_model_internal.hpp"
#include "ailo_openai_internal.hpp"
#include "ailo_serving_internal.hpp"
#include "ailo_store_internal.hpp"
#include "src/llama-model.h"
#include <algorithm>
#include <chrono>
#include <climits>
#include <cstdlib>
#include <cstring>
#include <openssl/crypto.h>

#define AILO_PUBLIC extern "C" __attribute__((visibility("default")))

namespace ailo {
namespace client {
namespace {
thread_local operation *pending_operation = nullptr;
std::string copy_string(const char *input) {
  if (!input)
    return {};
  const size_t n = strnlen(input, 65537);
  if (n > 65536)
    throw failure(AILO_OUT_OF_RANGE, "Configuration string exceeds 64 KiB");
  return std::string(input, n);
}

state &get_state(ailo_client *client) {
  if (!client || !client->state)
    throw failure(AILO_INVALID_ARGUMENT, "A live client is required");
  return *static_cast<state *>(client->state);
}

bool abort_inference(void *data) {
  return static_cast<state *>(data)->is_cancelled();
}

bool load_progress(float, void *data) {
  return !static_cast<state *>(data)->is_cancelled();
}

int acquisition_progress(void *data, unsigned shard, unsigned shards,
                         ailo_u64 received, ailo_u64 total) {
  auto &self = *static_cast<state *>(data);
  if (self.is_cancelled())
    return 0;
  try {
    return !self.source.value.progress ||
           self.source.value.progress(self.source.value.user_data, shard,
                                      shards, received, total);
  } catch (...) {
    self.progress_failed = true;
    return 0;
  }
}

ailo_model_source default_client_source(const ailo_client_config &config) {
  using namespace ailo::model;
  if (!config.multimodal)
    return with_default(config.source, text_default);
  const auto &projector = config.multimodal->projector;
  if (!has_source(projector) ||
      matches_pin(projector, vision_projector_default))
    return with_default(config.source, vision_language_default);
  if (matches_pin(projector, audio_projector_default))
    return with_default(config.source, audio_language_default);
  return config.source;
}

unsigned gguf_shard_count(const std::string &path) {
  const std::unique_ptr<gguf_context, decltype(&gguf_free)> header(
      gguf_init_from_file(path.c_str(), {true, nullptr}), gguf_free);
  if (!header)
    throw failure(AILO_MODEL_FAILED, "Cannot read GGUF metadata");
  const auto key = gguf_find_key(header.get(), "split.count");
  if (key < 0)
    return 1;
  if (gguf_get_kv_type(header.get(), key) != GGUF_TYPE_UINT16)
    throw failure(AILO_MODEL_FAILED, "Invalid GGUF split count type");
  return std::max<unsigned>(1, gguf_get_val_u16(header.get(), key));
}

void acquire_model(state &self) {
  ailo_model_source options = self.source.value;
  options.progress = acquisition_progress;
  options.user_data = &self;
  const model::transport_policy transport{"https://huggingface.co", nullptr};
  try {
    auto plan = model::make_plan(&options);
    auto acquire_from = [&](size_t first) {
      // Resolve caller aliases individually. Their targets can use unrelated
      // filenames, while the aliases define the shard naming pattern.
      if (plan.local)
        for (size_t i = first; i < plan.files.size(); ++i)
          plan.files[i].path = resolve_local_path(plan.files[i].name);
      model::acquire_files(plan, transport, first);
    };
    acquire_from(0);
    const unsigned count = gguf_shard_count(plan.files.front().path);
    if (count != plan.files.size()) {
      if (options.split_shards)
        throw failure(AILO_MODEL_FAILED,
                      "GGUF split count differs from the requested files");
      model::append_implicit_shards(plan, count);
      // Implicit split loading has always used already available siblings.
      // Set split_shards explicitly when the sibling files need downloading.
      plan.allow_download = false;
      acquire_from(1);
    }
    self.path = plan.local ? plan.files.front().name : plan.files.front().path;
    self.model_files = std::move(plan.files);
  } catch (const model::failure &error) {
    if (self.progress_failed)
      throw failure(AILO_INTERNAL_ERROR,
                    "Acquisition progress callback raised an exception");
    throw failure(error.status, error.what());
  }
}
} // namespace

std::string resolve_local_path(const std::string &path) {
  std::unique_ptr<char, decltype(&std::free)> resolved(
      realpath(path.c_str(), nullptr), std::free);
  if (!resolved)
    throw failure(AILO_IO_FAILED, "Cannot resolve caller-owned local model");
  return resolved.get();
}

source_copy::source_copy(const ailo_model_source &input)
    : value(input), local(copy_string(input.local_path)),
      repo(copy_string(input.repo)), revision(copy_string(input.revision)),
      filename(copy_string(input.filename)),
      cache(copy_string(input.cache_root)),
      token(copy_string(input.bearer_token)) {
  if (input.sha256_count > 65535 || (input.sha256_count && !input.sha256))
    throw failure(AILO_INVALID_ARGUMENT, "Invalid source checksum array");
  value.local_path = input.local_path ? local.c_str() : nullptr;
  value.repo = input.repo ? repo.c_str() : nullptr;
  value.revision = input.revision ? revision.c_str() : nullptr;
  value.filename = input.filename ? filename.c_str() : nullptr;
  value.cache_root = input.cache_root ? cache.c_str() : nullptr;
  value.bearer_token = input.bearer_token ? token.c_str() : nullptr;
  digests.reserve(input.sha256_count);
  digest_views.reserve(input.sha256_count);
  for (size_t i = 0; i < input.sha256_count; ++i)
    digests.push_back(copy_string(input.sha256[i]));
  for (size_t i = 0; i < digests.size(); ++i)
    digest_views.push_back(input.sha256[i] ? digests[i].c_str() : nullptr);
  value.sha256 = input.sha256 ? digest_views.data() : nullptr;
}

source_copy::~source_copy() {
  if (!token.empty())
    OPENSSL_cleanse(&token[0], token.size());
}

state::state(const ailo_client_config &input, pslog_logger *logger)
    : source(default_client_source(input)), id(copy_string(input.model_id)),
      template_override(copy_string(input.chat_template)), config(input),
      gpu(input.gpu, input.backend) {
  supplemental = parse_supplemental_metadata(input.model_metadata);
  config.model_metadata = nullptr; // normalized owned claims, no borrowed JSON
  if (config.backend < AILO_BACKEND_AUTO ||
      config.backend > AILO_BACKEND_VULKAN || config.threads < 0 ||
      config.gpu_layers < -1 || config.context_tokens > INT_MAX ||
      config.batch_tokens > INT_MAX)
    throw failure(AILO_INVALID_ARGUMENT,
                  "Invalid client inference configuration");
  if (id.empty())
    id = "local-model";
  require_utf8(id.data(), id.size());
  if (std::any_of(id.begin(), id.end(), request_target_control))
    throw failure(AILO_INVALID_ARGUMENT,
                  "Served model ID contains a control character");
  if (id.size() > 256)
    throw failure(AILO_OUT_OF_RANGE, "Served model ID exceeds 256 bytes");
  config.source = source.value;
  config.model_id = id.c_str();
  config.chat_template =
      input.chat_template ? template_override.c_str() : nullptr;
  gpu_config = gpu.view();
  config.gpu = input.gpu ? &gpu_config : nullptr;
  char *validated = nullptr;
  ailo_error error{};
  const ailo_status status =
      ailo_model_cache_path(&source.value, &validated, &error);
  std::unique_ptr<char, decltype(&std::free)> owned(validated, std::free);
  if (status != AILO_OK)
    throw failure(status, error.message);
  if (logger)
    logging = std::make_unique<logging_state>(logger, id);
  if (input.cache && input.disable_prompt_cache)
    throw failure(AILO_INVALID_ARGUMENT,
                  "Choose an explicit cache or disable caching");
  if (input.cache)
    cache = retain_cache(input.cache);
  else if (!input.disable_prompt_cache) {
    auto options = ailo_cache_default_config();
    options.namespace_id = "private";
    cache = std::make_shared<cache_state>(options);
  }
  config.cache = nullptr; // the retained owner, not the caller's shell, is used
  compactor =
      input.compactor
          ? retain_compactor(input.compactor)
          : std::make_shared<compaction_state>(ailo_compactor_default_config());
  config.compactor = nullptr;
  openai = std::make_unique<openai_state>(input.openai);
  config.openai = nullptr;
  if (input.multimodal) {
    auto options = *input.multimodal;
    using namespace ailo::model;
    if (matches_pin(source.value, vision_language_default))
      options.projector =
          with_default(options.projector, vision_projector_default);
    if (matches_pin(source.value, audio_language_default))
      options.projector =
          with_default(options.projector, audio_projector_default);
    options.projector.offline =
        options.projector.offline || source.value.offline;
    if (!options.projector.cache_root || !*options.projector.cache_root)
      options.projector.cache_root = source.value.cache_root;
    media = std::make_unique<media_state>(options);
  }
  config.multimodal = media ? &media->config : nullptr;
}

state::~state() {
  destroying.store(true);
  log_scope logs(logging.get(), log_phase::destroy);
  logs.trace("Destroying inference receiver");
  context.reset();
  media.reset();
  model.reset();
  if (backend_owned)
    detail::backend_release();
}

void state::ensure_replay_compactor() {
  if (!replay_repository)
    return;
  compaction_secret key;
  repository_replay_key(replay_repository, key.bytes);
  auto config = ailo_compactor_default_config();
  config.namespace_id = openai->policy.namespace_id.c_str();
  config.current_key = {"server", key.bytes.data(), key.bytes.size()};
  compactor = std::make_shared<compaction_state>(config);
  replay_repository.reset();
}

ailo_status serving_resources::configure(const ailo_client_config &input,
                                         const char *directory, const char *key,
                                         ailo_error *error) {
  return boundary(error, [&] {
    model = input;
    model.backend = AILO_BACKEND_CPU;
    model.lazy = 1;
    auto config = ailo_openai_default_config();
    config.state_directory = directory;
    config.encryption_key_file = key;
    repository_owner = default_repository(config, repository);
    shared_model = std::make_shared<serving_model>();
    auto options = ailo_cache_default_config();
    options.namespace_id = "server";
    ailo_cache *raw = nullptr;
    ailo_error diagnostic{};
    api_check(ailo_cache_new(&options, &raw, &diagnostic), &diagnostic);
    cache.reset(raw);
  });
}

ailo_status
serving_resources::open_client(const char *namespace_id,
                               const std::atomic<bool> *disconnected,
                               ailo_client **out, ailo_error *error) const {
  auto config = model;
  auto api = ailo_openai_default_config();
  api.namespace_id = namespace_id;
  api.repository = &repository;
  config.openai = &api;
  config.cache = cache.get();
  const auto status = ailo_client_new(&config, out, error);
  if (status == AILO_OK) {
    auto &state = get_state(*out);
    state.replay_repository = repository_owner;
    state.openai->local_repository = repository_owner;
    state.shared_model = shared_model;
    state.request_cancelled = disconnected;
  }
  return status;
}

serving_model::~serving_model() {
  if (weights) {
    weights.reset();
    detail::backend_release();
  }
}

std::unique_lock<std::timed_mutex> state::lock_shared_model() {
  if (!shared_model)
    return {};
  std::unique_lock<std::timed_mutex> lock(shared_model->mutex, std::defer_lock);
  while (!is_cancelled())
    if (lock.try_lock_for(std::chrono::milliseconds(25)))
      return lock;
  throw failure(AILO_CANCELLED, "Model operation cancelled");
}

std::string state::generation_partition(const char *key) const {
  auto partition = cache_partition(key);
  // Public request keys are caller-owned. Only the authenticated namespace
  // may select which part of the server's bounded RAM cache is visible.
  return shared_model ? openai->policy.namespace_id + ':' + partition
                      : partition;
}

void state::initialize_context() {
  llama_context_params cp = llama_context_default_params();
  cp.n_ctx = config.context_tokens
                 ? config.context_tokens
                 : static_cast<uint32_t>(
                       std::min(4096, llama_model_n_ctx_train(model.get())));
  cp.n_batch =
      config.batch_tokens ? config.batch_tokens : std::min(cp.n_ctx, 512u);
  if (cp.n_batch > cp.n_ctx)
    throw failure(AILO_INVALID_ARGUMENT, "Batch tokens exceed context tokens");
  cp.n_ubatch = media ? cp.n_batch : std::min(cp.n_batch, 128u);
  cp.n_threads = cp.n_threads_batch = config.threads ? config.threads : 2;
  cp.abort_callback = abort_inference;
  cp.abort_callback_data = this;
  context_parameters = cp;
  context = new_context();
}

void state::ensure_loaded() {
  if (context) {
    if (media)
      media->load(*this);
    return;
  }
  log_scope logs(logging.get(), log_phase::load);
  logs.trace("Loading inference model");
  auto model_lock = lock_shared_model();
  if (is_cancelled())
    throw failure(AILO_CANCELLED, "Model loading cancelled");
  if (!backend_owned) {
    detail::backend_acquire();
    backend_owned = true;
  }
  selected.clear();
  selected_info.clear();
  if (config.backend != AILO_BACKEND_CPU) {
    selected_info = gpu.choose(gpu_devices());
    for (const auto &device : selected_info)
      selected.push_back(device.device);
    if (selected.empty() &&
        (config.backend == AILO_BACKEND_VULKAN || gpu.required()))
      throw failure(AILO_UNSUPPORTED,
                    "No eligible selected Vulkan device is available");
  }
  actual = selected.empty() ? AILO_BACKEND_CPU : AILO_BACKEND_VULKAN;
  selected.push_back(nullptr);
  if (shared_model && shared_model->weights) {
    path = shared_model->path;
    model_files = shared_model->model_files;
    model = shared_model->weights;
    model_lock.unlock();
    initialize_context();
    if (is_cancelled()) {
      context.reset();
      throw failure(AILO_CANCELLED, "Model loading cancelled");
    }
    if (!context)
      throw failure(AILO_MODEL_FAILED, "Native model context setup failed");
    logs.trace("Inference context ready with shared weights");
    return;
  }
  // A prior attempt may have resolved the paths without loading weights.
  // Recheck the files when another receiver operation needs to load weights.
  acquire_model(*this);
  // Even a single validated path is passed explicitly so llama cannot
  // discover siblings independently of the acquisition checks.
  std::vector<const char *> paths;
  paths.reserve(model_files.size());
  for (const auto &file : model_files)
    paths.push_back(file.path.c_str());
  for (;;) {
    llama_model_params mp = llama_model_default_params();
    mp.devices = selected.data();
    mp.n_gpu_layers = actual == AILO_BACKEND_CPU
                          ? 0
                          : (config.gpu_layers ? config.gpu_layers : -1);
    mp.split_mode = gpu.split == AILO_GPU_SPLIT_NONE ? LLAMA_SPLIT_MODE_NONE
                                                     : LLAMA_SPLIT_MODE_LAYER;
    mp.main_gpu = 0;
    mp.tensor_split =
        gpu.tensor_split.empty() ? nullptr : gpu.tensor_split.data();
    mp.progress_callback = load_progress;
    mp.progress_callback_user_data = this;
    llama_model *raw =
        llama_model_load_from_splits(paths.data(), paths.size(), mp);
    model = std::shared_ptr<llama_model>(raw, llama_model_free);
    if (model && !is_cancelled()) {
      try {
        std::vector<ggml_backend_dev_t> assignments;
        for (uint32_t layer = 0; layer < model->hparams.n_layer_all; ++layer)
          assignments.push_back(model->dev_layer(layer));
        std::vector<ggml_backend_dev_t> resident;
        for (const auto &entry : model->memory_breakdown())
          if (entry.second && !ggml_backend_buft_is_host(entry.first))
            resident.push_back(ggml_backend_buft_get_device(entry.first));
        gpu.verify(selected_info, assignments, model->dev_output(), resident);
        initialize_context();
      } catch (...) {
        model.reset();
        throw;
      }
    }
    if (is_cancelled()) {
      context.reset();
      model.reset();
      throw failure(AILO_CANCELLED, "Model loading cancelled");
    }
    if (context) {
      if (shared_model) {
        shared_model->path = path;
        shared_model->model_files = model_files;
        detail::backend_acquire();
        shared_model->weights = model;
      }
      if (media) {
        try {
          media->load(*this);
        } catch (...) {
          media->context.reset();
          context.reset();
          model.reset();
          throw;
        }
      }
      logs.trace("Inference model ready");
      return;
    }
    model.reset();
    if (config.backend != AILO_BACKEND_AUTO || actual == AILO_BACKEND_CPU ||
        gpu.required())
      throw failure(AILO_MODEL_FAILED, "Native model/context setup failed");
    actual = AILO_BACKEND_CPU;
    selected_info.clear();
    selected.assign(1, nullptr);
  }
}

void state::ensure_metadata() {
  if (publisher_requested)
    return;
  auto options = source.value;
  options.progress = acquisition_progress;
  options.user_data = this;
  try {
    publisher = load_publisher_metadata(options, path);
  } catch (...) {
    if (progress_failed)
      throw failure(AILO_INTERNAL_ERROR,
                    "Acquisition progress callback raised an exception");
    throw;
  }
  if (is_cancelled())
    throw failure(AILO_CANCELLED, "Publisher metadata acquisition cancelled");
  publisher_requested = true;
}

std::unique_ptr<llama_context, decltype(&llama_free)> state::new_context() {
  return {llama_init_from_model(model.get(), context_parameters), llama_free};
}

operation::operation(ailo_client *client)
    : self(get_state(client)), lock(self.mutex, std::defer_lock) {
  const bool inherited = pending_operation != nullptr;
  if (inherited) {
    if (&pending_operation->self != &self)
      throw failure(AILO_INTERNAL_ERROR,
                    "API operation handoff changed its receiver");
    lock = std::move(pending_operation->lock);
    pending_operation = nullptr;
  } else
    lock = std::unique_lock<receiver_mutex>(self.mutex, std::try_to_lock);
  if (!lock.owns_lock() || self.destroying.load())
    throw failure(AILO_BUSY, "The client is already executing an operation");
  if (!inherited) {
    self.cancelled.store(false);
    self.progress_failed = false;
  }
  if (self.is_cancelled())
    throw failure(AILO_CANCELLED, "Operation cancelled at admission");
}

operation_handoff::operation_handoff(operation &input) : source(&input) {
  if (pending_operation || !input.lock.owns_lock())
    throw failure(AILO_INTERNAL_ERROR,
                  "API operation cannot transfer its lock");
  pending_operation = source;
}
operation_handoff::~operation_handoff() {
  if (pending_operation == source)
    pending_operation = nullptr;
}

std::string metadata(const llama_model *model, const char *key) {
  const int32_t length = llama_model_meta_val_str(model, key, nullptr, 0);
  if (length < 0)
    return {};
  if (length > 1024 * 1024)
    throw failure(AILO_OUT_OF_RANGE, "Model metadata value exceeds 1 MiB");
  std::vector<char> value(static_cast<size_t>(length) + 1);
  if (llama_model_meta_val_str(model, key, value.data(), value.size()) !=
      length)
    throw failure(AILO_MODEL_FAILED, "Model metadata changed during read");
  return std::string(value.data(), static_cast<size_t>(length));
}

void owned_json(const std::string &value, char **output) {
  auto *data = static_cast<char *>(std::malloc(value.size() + 1));
  if (!data)
    throw std::bad_alloc();
  std::memcpy(data, value.c_str(), value.size() + 1);
  *output = data;
}
} // namespace client
} // namespace ailo

AILO_PUBLIC ailo_client_config ailo_client_default_config(void) { return {}; }

AILO_PUBLIC ailo_request ailo_request_default(void) {
  ailo_request result{};
  result.max_tokens = 128;
  result.candidates = 1;
  result.temperature = 0.8;
  result.top_p = 0.95;
  result.seed = LLAMA_DEFAULT_SEED;
  result.parallel_tool_calls = 1;
  return result;
}

AILO_PUBLIC ailo_status ailo_client_new(const ailo_client_config *config,
                                        ailo_client **output,
                                        ailo_error *error) {
  return ailo_client_new_with_logger(config, nullptr, output, error);
}

AILO_PUBLIC ailo_status ailo_client_new_with_logger(
    const ailo_client_config *config, pslog_logger *logger,
    ailo_client **output, ailo_error *error) {
  if (output)
    *output = nullptr;
  if (!config || !output)
    return ailo_error_set(error, AILO_INVALID_ARGUMENT,
                          "Client configuration and output are required");
  return ailo::client::boundary(error, [&]() {
    std::unique_ptr<ailo_client> shell(new ailo_client{});
    std::unique_ptr<ailo::client::state> state(
        new ailo::client::state(*config, logger));
    if (!config->lazy)
      state->ensure_loaded();
    shell->state = state.release();
    shell->generate = ailo_client_generate;
    shell->compact = ailo_client_compact;
    shell->model_card = ailo_client_model_card;
    shell->capabilities = ailo_client_capabilities;
    shell->devices = ailo_client_devices;
    shell->cache_stats = ailo_client_cache_stats;
    shell->cache_clear = ailo_client_cache_clear;
    shell->snapshot_export = ailo_client_snapshot_export;
    shell->snapshot_import = ailo_client_snapshot_import;
    shell->cancel = ailo_client_cancel;
    shell->destroy = ailo_client_destroy;
    shell->chat_completions = ailo_client_chat_completions;
    shell->chat_retrieve = ailo_client_chat_retrieve;
    shell->chat_delete = ailo_client_chat_delete;
    shell->responses = ailo_client_responses;
    shell->response_retrieve = ailo_client_response_retrieve;
    shell->response_delete = ailo_client_response_delete;
    shell->response_compact = ailo_client_response_compact;
    shell->conversation_create = ailo_client_conversation_create;
    shell->conversation_retrieve = ailo_client_conversation_retrieve;
    shell->conversation_update = ailo_client_conversation_update;
    shell->conversation_delete = ailo_client_conversation_delete;
    shell->conversation_items_create = ailo_client_conversation_items_create;
    shell->conversation_item_retrieve = ailo_client_conversation_item_retrieve;
    shell->conversation_item_delete = ailo_client_conversation_item_delete;
    shell->conversation_items_list = ailo_client_conversation_items_list;
    shell->chat_list = ailo_client_chat_list;
    shell->chat_update = ailo_client_chat_update;
    shell->chat_messages_list = ailo_client_chat_messages_list;
    shell->response_input_items_list = ailo_client_response_input_items_list;
    shell->handle = ailo_client_handle;
    *output = shell.release();
  });
}

AILO_PUBLIC ailo_status ailo_client_generate(ailo_client *client,
                                             const ailo_request *request,
                                             ailo_event_sink sink, void *user,
                                             ailo_run_info *output,
                                             ailo_error *error) {
  if (output)
    *output = {};
  if (!request || !sink || !output)
    return ailo_error_set(error, AILO_INVALID_ARGUMENT,
                          "Request, event sink and run info are required");
  return ailo::client::boundary(error, [&]() {
    ailo::client::operation call(client);
    ailo::client::log_scope logs(call.self.logging.get(),
                                 ailo::client::log_phase::generate);
    std::unique_ptr<ailo::client::continuation_transaction> history;
    auto normalized = ailo::client::resolve_media(call.self, *request);
    std::vector<ailo_item> normalized_items;
    auto input = *request;
    if (normalized) {
      normalized_items = normalized->views();
      input.items = normalized_items.data();
      input.item_count = normalized_items.size();
    }
    if (input.continuation) {
      history = std::make_unique<ailo::client::continuation_transaction>(
          call.self, input);
    }
    logs.trace("Starting generation");
    ailo::client::generate(call.self, history ? history->input : input, sink,
                           user, *output, history.get());
    if (history)
      history->commit();
    logs.trace("Generation complete");
  });
}

namespace {
template <typename Function>
ailo_status json_operation(ailo_client *client, char **output,
                           ailo_error *error, ailo::client::log_phase phase,
                           Function work) {
  if (output)
    *output = nullptr;
  if (!output)
    return ailo_error_set(error, AILO_INVALID_ARGUMENT,
                          "JSON output is required");
  return ailo::client::boundary(error, [&]() {
    ailo::client::operation call(client);
    ailo::client::log_scope logs(call.self.logging.get(), phase);
    ailo::client::owned_json(work(call.self), output);
  });
}
} // namespace

AILO_PUBLIC ailo_status ailo_client_cache_stats(ailo_client *client,
                                                ailo_cache_stats *output,
                                                ailo_error *error) {
  if (output)
    *output = {};
  if (!output)
    return ailo_error_set(error, AILO_INVALID_ARGUMENT,
                          "Cache statistics output is required");
  return ailo::client::boundary(error, [&]() {
    ailo::client::operation call(client);
    if (call.self.cache)
      call.self.cache->stats(*output);
  });
}
AILO_PUBLIC ailo_status ailo_client_cache_clear(ailo_client *client,
                                                ailo_error *error) {
  return ailo::client::boundary(error, [&]() {
    ailo::client::operation call(client);
    if (call.self.cache)
      call.self.cache->clear();
  });
}
AILO_PUBLIC ailo_status ailo_client_model_card(ailo_client *client,
                                               char **output,
                                               ailo_error *error) {
  return json_operation(client, output, error,
                        ailo::client::log_phase::metadata,
                        [](ailo::client::state &self) {
                          self.ensure_loaded();
                          return ailo::client::model_card(self);
                        });
}

AILO_PUBLIC ailo_status ailo_client_snapshot_export(ailo_client *client,
                                                    const char *slot,
                                                    ailo_error *error) {
  return ailo::client::boundary(error, [&]() {
    ailo::client::operation call(client);
    if (!call.self.cache)
      throw ailo::client::failure(AILO_UNSUPPORTED,
                                  "Prompt caching is disabled");
    call.self.cache->snapshot_export(call.self, slot);
  });
}
AILO_PUBLIC ailo_status ailo_client_snapshot_import(ailo_client *client,
                                                    const char *slot,
                                                    const char *key,
                                                    ailo_error *error) {
  return ailo::client::boundary(error, [&]() {
    ailo::client::operation call(client);
    if (!call.self.cache || !call.self.cache->disk)
      throw ailo::client::failure(AILO_UNSUPPORTED,
                                  "Encrypted snapshots are not configured");
    ailo::client::log_scope logs(call.self.logging.get(),
                                 ailo::client::log_phase::generate);
    call.self.ensure_loaded();
    ailo::client::identify_cache(call.self);
    call.self.cache->snapshot_import(call.self, slot, key);
  });
}

AILO_PUBLIC ailo_status ailo_client_capabilities(ailo_client *client,
                                                 char **output,
                                                 ailo_error *error) {
  return json_operation(client, output, error,
                        ailo::client::log_phase::metadata,
                        ailo::client::capabilities);
}

AILO_PUBLIC ailo_status ailo_client_devices(ailo_client *client, char **output,
                                            ailo_error *error) {
  return json_operation(client, output, error, ailo::client::log_phase::devices,
                        [](ailo::client::state &) {
                          ailo::detail::backend_acquire();
                          struct release {
                            ~release() { ailo::detail::backend_release(); }
                          } guard;
                          return ailo::client::devices();
                        });
}

AILO_PUBLIC void ailo_client_cancel(ailo_client *client) {
  if (client && client->state)
    static_cast<ailo::client::state *>(client->state)->cancelled.store(true);
}

AILO_PUBLIC void ailo_client_destroy(ailo_client *client) {
  if (client) {
    delete static_cast<ailo::client::state *>(client->state);
    delete client;
  }
}
