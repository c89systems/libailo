#include <ailo/vision_rfdetr.h>
#include <stdio.h>
#include <string.h>
#define CHECK(x)                                                               \
  do {                                                                         \
    if (!(x)) {                                                                \
      fprintf(stderr, "vision contract failed at line %d\n", __LINE__);        \
      return 1;                                                                \
    }                                                                          \
  } while (0)
struct callback_state {
  ailo_vision_rfdetr *context;
  int calls;
  int busy;
};
static int progress(void *user, unsigned shard, unsigned shards, ailo_u64 got,
                    ailo_u64 total) {
  struct callback_state *state = user;
  ailo_error error = {0};
  char *json = NULL;
  (void)shard;
  (void)shards;
  (void)got;
  (void)total;
  ++state->calls;
  state->busy = ailo_vision_rfdetr_capabilities(state->context, &json,
                                                &error) == AILO_BUSY &&
                json == NULL &&
                ailo_vision_rfdetr_unload(state->context, &error) == AILO_BUSY;
  ailo_string_free(json);
  ailo_vision_rfdetr_cancel(state->context);
  return 1;
}
#ifdef AILO_VISION_TEST_WORKER
int ailo_test_vision_rfdetr_main(int argc, char **argv) {
#else
int main(int argc, char **argv) {
#endif
  ailo_vision_rfdetr_config config;
  ailo_vision_rfdetr_options options;
  ailo_vision_image image = {0};
  ailo_vision_rfdetr_result *result = NULL;
  ailo_vision_rfdetr *context = NULL, *other = NULL;
  ailo_error error = {0};
  char *json = NULL;
  const unsigned char rgb[3] = {255, 0, 0};
  const unsigned char header[24] = {'G', 'G', 'U', 'F', 3};
  const char *hashes[] = {
      "a4e5e156ddec27e286f75328784d7106b60a4eb1d246e950a001a3f944fbda99"};
  FILE *file;
  struct callback_state callback = {0};
  if (argc != 2)
    return 2;
  ailo_vision_rfdetr_config_init(NULL);
  ailo_vision_rfdetr_options_init(NULL);
  ailo_vision_rfdetr_config_init(&config);
  ailo_vision_rfdetr_options_init(&options);
  CHECK(options.score_threshold == .5f && options.mask_threshold == .5f &&
        options.max_results == 300 && !options.masks);
  config.source.repo = "fixture/incomplete";
  CHECK(ailo_vision_rfdetr_create(&config, &context, &error) ==
            AILO_INVALID_ARGUMENT &&
        !context);
  config.source.repo = NULL;
  file = fopen(argv[1], "wb");
  CHECK(file && fwrite(header, 1, sizeof(header), file) == sizeof(header));
  CHECK(fclose(file) == 0);
  config.source.local_path = argv[1];
  config.source.sha256 = hashes;
  config.source.sha256_count = 1;
  config.source.progress = progress;
  config.source.user_data = &callback;
  config.lazy = 1;
  config.backend = AILO_BACKEND_CPU;
  config.threads = 1;
  CHECK(ailo_vision_rfdetr_create(&config, &context, &error) == AILO_OK &&
        context);
  CHECK(ailo_vision_rfdetr_unload(NULL, &error) == AILO_INVALID_ARGUMENT);
  CHECK(ailo_vision_rfdetr_unload(context, &error) == AILO_OK &&
        ailo_vision_rfdetr_unload(context, &error) == AILO_OK &&
        !callback.calls);
  callback.context = context;
  CHECK(ailo_vision_rfdetr_capabilities(context, &json, &error) == AILO_OK);
  CHECK(strstr(json, "\"loaded\":false") && strstr(json, "\"variant\":null") &&
        strstr(json, "\"requested_backend\":\"cpu\""));
  ailo_string_free(json);
  json = NULL;
  image.data = rgb;
  image.bytes = 2;
  image.format = AILO_VISION_IMAGE_RGB8;
  image.width = image.height = 1;
  image.stride = 3;
  CHECK(ailo_vision_rfdetr_detect(context, &image, NULL, &result, &error) ==
            AILO_INVALID_ARGUMENT &&
        !result && !callback.calls);
  image.bytes = 3;
  options.score_threshold = -1;
  CHECK(ailo_vision_rfdetr_detect(context, &image, &options, &result, &error) ==
            AILO_INVALID_ARGUMENT &&
        !result && !callback.calls);
  ailo_vision_rfdetr_options_init(&options);
  options.class_count = 1;
  CHECK(ailo_vision_rfdetr_detect(context, &image, &options, &result, &error) ==
            AILO_INVALID_ARGUMENT &&
        !result && !callback.calls);
  ailo_vision_rfdetr_options_init(&options);
  image.format = AILO_VISION_IMAGE_ENCODED;
  image.width = image.height = image.stride = 0;
  CHECK(ailo_vision_rfdetr_detect(context, &image, &options, &result, &error) ==
            AILO_UNSUPPORTED &&
        !result && !callback.calls);
  CHECK(ailo_vision_rfdetr_load(context, &error) == AILO_CANCELLED &&
        callback.calls && callback.busy);
  CHECK(ailo_vision_rfdetr_capabilities(context, &json, &error) == AILO_OK &&
        strstr(json, "\"loaded\":false"));
  ailo_string_free(json);
  json = NULL;
  config.source.progress = NULL;
  config.source.user_data = NULL;
  CHECK(ailo_vision_rfdetr_create(&config, &other, &error) == AILO_OK);
  ailo_vision_rfdetr_destroy(context);
  context = NULL;
  CHECK(ailo_vision_rfdetr_devices(other, &json, &error) == AILO_OK &&
        strstr(json, "CPU"));
  ailo_string_free(json);
  json = NULL;
  CHECK(ailo_vision_rfdetr_load(other, &error) == AILO_MODEL_FAILED);
  ailo_vision_rfdetr_cancel(other);
  CHECK(ailo_vision_rfdetr_capabilities(other, &json, &error) == AILO_OK &&
        strstr(json, "\"loaded\":false"));
  ailo_string_free(json);
  ailo_vision_rfdetr_destroy(other);
  ailo_vision_rfdetr_destroy(NULL);
  ailo_vision_rfdetr_result_free(NULL);
  CHECK(remove(argv[1]) == 0);
  config.device = "Vulkan0";
  CHECK(ailo_vision_rfdetr_create(&config, &context, &error) ==
            AILO_INVALID_ARGUMENT &&
        !context);
  return 0;
}
