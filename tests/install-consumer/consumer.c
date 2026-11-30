#include "ailo/audio_capture.h"
#include "ailo/audio_ws.h"
#include "ailo/base.h"
#include "ailo/client.h"
#include "ailo/mnn.h"
#include "ailo/model.h"
#include "ailo/native.h"
#include "ailo/roboflow.h"
#include "ailo/speech.h"
#include "ailo/transcription.h"
#include "ailo/tts.h"
#include "ailo/tts_http.h"
#include "ailo/version.h"
#include "ailo/vision_rfdetr.h"
#include "ailo/vision_yolo26.h"
#include <stdio.h>
#include <string.h>

static int count_tokens(void *data, const ailo_event *event) {
  if (event->kind == AILO_EVENT_TEXT_DELTA)
    ++*(unsigned int *)data;
  return 1;
}
static int http_begin(void *data, const ailo_http_response *response) {
  int *counts = (int *)data;
  ++counts[0];
  return response->status == 200 && response->request_id &&
         strlen(response->request_id) == 36;
}
static int http_write(void *data, const void *bytes, size_t size) {
  int *counts = (int *)data;
  (void)bytes;
  counts[1] += (int)size;
  return 1;
}
static int http_finish(void *data) {
  ++((int *)data)[2];
  return 1;
}
static void http_abort(void *data) { ++((int *)data)[3]; }
static int roboflow_contract(ailo_vision_rfdetr *context) {
  ailo_roboflow_config config;
  ailo_roboflow_model binding;
  ailo_roboflow_yolo26_model yolo_binding;
  ailo_vision_yolo26_config yolo_config;
  ailo_vision_yolo26_info yolo_info;
  ailo_vision_yolo26 *yolo = NULL;
  ailo_roboflow_handler *handler = NULL;
  ailo_roboflow_info info;
  ailo_http_request request;
  ailo_http_transport transport;
  ailo_error error;
  int counts[4] = {0, 0, 0, 0};
  int failed;
  ailo_roboflow_config_init(&config);
  binding.model_id = "fixture/1";
  binding.context = context;
  config.models = &binding;
  config.model_count = 1;
  ailo_vision_yolo26_config_init(&yolo_config);
  yolo_config.source.local_path = "external-yolo26n.mnn";
  yolo_config.lazy = 1;
  if (ailo_vision_yolo26_create(&yolo_config, &yolo, &error) != AILO_OK)
    return 1;
  yolo_binding.model_id = "yolo/1";
  yolo_binding.context = yolo;
  if (yolo->info(yolo, &yolo_info, &error) != AILO_OK || yolo_info.loaded ||
      ailo_roboflow_handler_create_with_yolo26(&config, &yolo_binding, 1,
                                               &handler, &error) != AILO_OK) {
    ailo_vision_yolo26_destroy(yolo);
    return 1;
  }
  memset(&request, 0, sizeof(request));
  request.method = "GET";
  request.target = "/model/registry";
  transport.user_data = counts;
  transport.begin = http_begin;
  transport.write = http_write;
  transport.finish = http_finish;
  transport.abort = http_abort;
  failed = ailo_roboflow_handler_handle(handler, &request, &transport, &info,
                                        &error) != AILO_OK ||
           counts[0] != 1 || !counts[1] || counts[2] != 1 || counts[3] ||
           !info.completed || info.aborted;
  ailo_roboflow_handler_cancel(handler);
  handler->destroy(handler);
  ailo_vision_yolo26_destroy(yolo);
  return failed;
}

static int vision_contract(const char *path) {
  ailo_vision_rfdetr_config config;
  ailo_vision_rfdetr_options options;
  ailo_vision_image image;
  ailo_vision_rfdetr *context = NULL;
  ailo_vision_rfdetr_result *result = NULL;
  ailo_error error;
  unsigned char pixel[3] = {1, 2, 3};
  char *json = NULL;
  int failed = 0;
  ailo_vision_rfdetr_config_init(&config);
  ailo_vision_rfdetr_options_init(&options);
  config.source.local_path = path;
  config.backend = AILO_BACKEND_CPU;
  config.lazy = 1;
  if (options.score_threshold != 0.5f || options.max_results != 300 ||
      ailo_vision_rfdetr_create(&config, &context, &error) != AILO_OK)
    return 1;
  if (ailo_vision_rfdetr_capabilities(context, &json, &error) != AILO_OK ||
      !json || !strstr(json, "\"loaded\":false"))
    failed = 1;
  ailo_string_free(json);
  memset(&image, 0, sizeof(image));
  image.data = pixel;
  image.bytes = image.stride = 3;
  image.width = image.height = 1;
  image.format = AILO_VISION_IMAGE_RGB8;
  /* This is deliberately a language-model GGUF: the installed vision entry
   * point must return a model error and leave its result empty. */
  if (context->detect(context, &image, &options, &result, &error) !=
          AILO_MODEL_FAILED ||
      result)
    failed = 1;
  ailo_vision_rfdetr_result_free(result);
  if (roboflow_contract(context))
    failed = 1;
  ailo_vision_rfdetr_cancel(context);
  ailo_vision_rfdetr_destroy(context);
  return failed;
}

static int halide_long_contract(void) {
  ailo_mnn_halide_type_t *signed_type = NULL, *unsigned_type = NULL;
  ailo_mnn_halide_type_code_t signed_code, unsigned_code;
  int signed_bytes, unsigned_bytes;
  int failed =
      ailo_mnn_halide_type_of_long(&signed_type, NULL) != AILO_OK ||
      ailo_mnn_halide_type_of_unsigned_long(&unsigned_type, NULL) != AILO_OK ||
      ailo_mnn_halide_type_t_code_get(signed_type, &signed_code, NULL) !=
          AILO_OK ||
      ailo_mnn_halide_type_t_code_get(unsigned_type, &unsigned_code, NULL) !=
          AILO_OK ||
      ailo_mnn_halide_type_t_bytes(signed_type, &signed_bytes, NULL) !=
          AILO_OK ||
      ailo_mnn_halide_type_t_bytes(unsigned_type, &unsigned_bytes, NULL) !=
          AILO_OK ||
      signed_code != AILO_MNN_HALIDE_TYPE_CODE_T_HALIDE_TYPE_INT ||
      unsigned_code != AILO_MNN_HALIDE_TYPE_CODE_T_HALIDE_TYPE_UINT ||
      signed_bytes != (int)sizeof(long) ||
      unsigned_bytes != (int)sizeof(unsigned long);
  ailo_mnn_halide_type_t_free(signed_type, NULL);
  ailo_mnn_halide_type_t_free(unsigned_type, NULL);
  return failed;
}

int main(int argc, char **argv) {
  struct ailo_gguf_context *gguf = NULL;
  ailo_model_source source;
  ailo_error error;
  ailo_i64 key;
  ailo_u64 value, actual;
  char *path = NULL;
  ailo_client *client = NULL;
  ailo_client_config config;
  ailo_tts_model_config tts_config;
  ailo_tts_model *tts = NULL;
  ailo_request request;
  ailo_item item;
  ailo_content content;
  ailo_run_info info;
  unsigned int deltas = 0;
  const char *native_version = NULL;
  if (argc != 2)
    return 2;
  ailo_tts_http_handler_destroy(NULL);
  ailo_audio_ws_destroy(NULL);
  if (ailo_speech_stream_finish(NULL, &error) != AILO_INVALID_ARGUMENT ||
      ailo_transcription_finish(NULL, &error) != AILO_INVALID_ARGUMENT ||
      ailo_audio_capture_open(NULL, &error) != AILO_INVALID_ARGUMENT)
    return 1;
  memset(&tts_config, 0, sizeof(tts_config));
  tts_config.source.local_path = argv[1];
  if (ailo_tts_model_open(&tts_config, &tts, &error) != AILO_MODEL_FAILED ||
      tts) {
    ailo_tts_model_close(tts);
    fputs("Installed TTS runtime accepted a non-Kokoro model\n", stderr);
    return 1;
  }
  if (vision_contract(argv[1]) || halide_long_contract())
    return 1;
  if (ailo_mnn_get_version(&native_version, &error) != AILO_OK ||
      !native_version || strcmp(native_version, AILO_MNN_VERSION) != 0)
    return 1;
  if (strcmp(AILO_VERSION, EXPECTED_VERSION) != 0 || AILO_ABI_VERSION != 0)
    return 1;
  if (ailo_llama_version(&native_version, &error) != AILO_OK ||
      !native_version || strcmp(native_version, EXPECTED_LLAMA_VERSION) != 0 ||
      ailo_ggml_commit(&native_version, &error) != AILO_OK || !native_version ||
      strcmp(native_version, EXPECTED_LLAMA_REVISION) != 0) {
    fputs("Installed native dependency identity differs from the pin\n",
          stderr);
    return 1;
  }
  memset(&source, 0, sizeof(source));
  source.local_path = argv[1];
  if (ailo_model_acquire(&source, &path, &error) != AILO_OK) {
    fprintf(stderr, "%s\n", error.message);
    return 1;
  }
  ailo_string_free(path);
  config = ailo_client_default_config();
  config.source.local_path = argv[1];
  config.backend = AILO_BACKEND_CPU;
  if (ailo_client_new(&config, &client, &error) != AILO_OK)
    return 1;
  if (client->model_card(client, &path, &error) != AILO_OK) {
    client->destroy(client);
    return 1;
  }
  if (!strstr(path, "\"architecture\":\"llama\"")) {
    ailo_string_free(path);
    client->destroy(client);
    return 1;
  }
  ailo_string_free(path);
  memset(&item, 0, sizeof(item));
  content.kind = AILO_CONTENT_TEXT;
  content.media = NULL;
  content.data = "hello";
  content.size = 5;
  item.content = &content;
  item.content_count = 1;
  request = ailo_request_default();
  request.items = &item;
  request.item_count = 1;
  request.max_tokens = 4;
  request.temperature = 0;
  if (client->generate(client, &request, count_tokens, &deltas, &info,
                       &error) != AILO_OK ||
      deltas != 4) {
    client->destroy(client);
    return 1;
  }
  client->destroy(client);
  value.hi = 0xffffffffU;
  value.lo = 0xffffffffU;
  if (ailo_gguf_init_empty(&gguf, &error) != AILO_OK || !gguf ||
      ailo_gguf_set_val_u64(gguf, "full.width", value, &error) != AILO_OK ||
      ailo_gguf_find_key(gguf, "full.width", &key, &error) != AILO_OK ||
      ailo_gguf_get_val_u64(gguf, key, &actual, &error) != AILO_OK ||
      actual.hi != value.hi || actual.lo != value.lo ||
      ailo_gguf_free(gguf, &error) != AILO_OK)
    return 1;
  puts("Installed C89/C++ facade, full-width GGUF and model acquisition: "
       "passed");
  return 0;
}
