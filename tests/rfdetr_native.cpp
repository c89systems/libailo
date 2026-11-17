#include "common.hpp"
#include "gguf.h"
#include "image_io.hpp"
#include "model_loader.hpp"
#include "postprocess.hpp"
#include "worker_stack.hpp"
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <stdexcept>
#include <string>

namespace {
bool fail_calloc = false;
void require(bool value) {
  if (!value)
    throw std::runtime_error("RF-DETR native contract failed");
}
void logger(rfdetr_log_level, const char *, void *p) {
  ++*static_cast<int *>(p);
}
void exercise(const char *path) {
  int outer = 0, inner = 0;
  {
    rfdetr::log_scope a(logger, &outer);
    rfdetr_logf(RFDETR_LOG_INFO, "outer");
    {
      rfdetr::log_scope b(logger, &inner);
      rfdetr_logf(RFDETR_LOG_INFO, "inner");
    }
    rfdetr_logf(RFDETR_LOG_INFO, "outer again");
  }
  rfdetr_logf(RFDETR_LOG_INFO, "no owner");
  require(outer == 2 && inner == 1);

  const float logits[] = {2.f, -2.f, 2.f, -2.f};
  const float boxes[] = {.25f, .5f, .5f, 1.f, .75f, .5f, .5f, 1.f};
  rfdetr_detection *detections = nullptr;
  size_t count = 0;
  require(rfdetr_select_detections(logits, boxes, 2, 2, .5f, 300, nullptr, 0, 8,
                                   4, 1024, &detections, &count) == RFDETR_OK);
  require(count == 2 && detections[0].class_id == 0 && detections[0].x1 == 0 &&
          detections[0].x2 == 4 && detections[1].x1 == 4);
  rfdetr_detections_free(detections, count);
  fail_calloc = true;
  const auto failed =
      rfdetr_select_detections(logits, boxes, 2, 2, .5f, 300, nullptr, 0, 8, 4,
                               1024, &detections, &count);
  fail_calloc = false;
  require(failed == RFDETR_ERR_OUT_OF_MEMORY && !detections && !count);
  require(rfdetr_select_detections(logits, boxes, 2, 2, .5f, 300, nullptr, 0, 8,
                                   4, 1, &detections,
                                   &count) == RFDETR_ERR_RESOURCE_LIMIT);
  require(!detections && !count);
  require(rfdetr_select_detections(logits, boxes, 2, 2, 1.f, 300, nullptr, 0, 8,
                                   4, 1024, &detections, &count) == RFDETR_OK &&
          !detections && !count);
  const uint32_t filter = 1;
  require(rfdetr_select_detections(logits, boxes, 2, 2, .5f, 300, &filter, 1, 8,
                                   4, 1024, &detections, &count) == RFDETR_OK &&
          !count);

  const float masks[] = {2.f, -2.f};
  require(rfdetr_select_detections_with_masks(
              logits, boxes, masks, 1, 1, .5f, 2, 2, .5f, 300, nullptr, 0, 8, 4,
              1024, &detections, &count) == RFDETR_OK);
  require(count == 2 && detections[0].mask_width == 8 &&
          detections[0].mask_height == 4 && detections[0].mask[0] == 255 &&
          detections[1].mask[31] == 0);
  rfdetr_detections_free(detections, count);
  const size_t tight = 2 * sizeof(rfdetr_detection) + 32;
  require(rfdetr_select_detections_with_masks(
              logits, boxes, masks, 1, 1, .5f, 2, 2, .5f, 300, nullptr, 0, 8, 4,
              tight, &detections, &count) == RFDETR_ERR_RESOURCE_LIMIT &&
          !detections && !count);

  rfdetr_image image;
  image.width = image.height = 1;
  image.rgb = {255, 127, 0};
  float *pixels = nullptr;
  int w = 0, h = 0;
  const float mean[] = {0, 0, 0}, deviation[] = {1, 1, 1};
  require(rfdetr_preprocess(&image, 2, 2, mean, deviation, true, &pixels, &w,
                            &h) == RFDETR_OK);
  require(w == 2 && h == 2 && pixels[0] == 1.f &&
          std::fabs(pixels[4] - 127.f / 255.f) < 1e-6f && pixels[8] == 0.f);
  std::free(pixels);
  require(rfdetr_preprocess(&image, 2, 2, mean, deviation, false, &pixels, &w,
                            &h) == RFDETR_OK);
  require(pixels[0] == 1.f && pixels[8] == 0.f);
  std::free(pixels);

  // Wrong metadata type must return a format error instead of a GGUF assertion.
  gguf_context *file = gguf_init_empty();
  require(file != nullptr);
  gguf_set_val_str(file, "rfdetr.format.version", "2");
  gguf_set_val_str(file, "rfdetr.variant", "nano");
  gguf_set_val_str(file, "rfdetr.image_size", "wrong type");
  require(gguf_write_to_file(file, path, false));
  gguf_free(file);
  rfdetr_status status = RFDETR_OK;
  auto *model = rfdetr::model_load(path, &status);
  require(!model && status == RFDETR_ERR_MODEL_FORMAT);
}
} // namespace
extern "C" void *__real_calloc(size_t, size_t);
extern "C" void *__wrap_calloc(size_t n, size_t size) {
  return fail_calloc ? nullptr : __real_calloc(n, size);
}
int main(int argc, char **argv) {
  if (argc != 2)
    return 2;
  try {
    ailo_test::on_small_worker([&] { exercise(argv[1]); });
    std::remove(argv[1]);
    return 0;
  } catch (const std::exception &error) {
    std::fprintf(stderr, "%s\n", error.what());
    return 1;
  }
}
