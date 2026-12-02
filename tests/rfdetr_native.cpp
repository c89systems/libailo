#include "backend.hpp"
#include "common.hpp"
#include "gguf.h"
#include "image_io.hpp"
#include "model_loader.hpp"
#include "postprocess.hpp"
#include "transformer_ops.hpp"
#include "worker_stack.hpp"
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>

namespace {
bool fail_calloc = false;
void require(bool value) {
  if (!value)
    throw std::runtime_error("RF-DETR native contract failed");
}
void logger(rfdetr_log_level, const char *, void *p) {
  ++*static_cast<int *>(p);
}
bool abort_graph(void *p) { return *static_cast<bool *>(p); }
void loader_contract(const char *path) {
  std::unique_ptr<gguf_context, decltype(&gguf_free)> file(gguf_init_empty(),
                                                           gguf_free);
  require(bool(file));
  auto *g = file.get();
  gguf_set_val_str(g, "rfdetr.format.version", "2");
  gguf_set_val_str(g, "rfdetr.variant", "fixture");
  const struct {
    const char *key;
    uint32_t value;
  } dimensions[] = {{"image_size", 16},
                    {"patch_size", 4},
                    {"num_queries", 2},
                    {"group_detr", 1},
                    {"num_classes", 2},
                    {"backbone.dim", 32},
                    {"backbone.depth", 12},
                    {"backbone.heads", 4},
                    {"backbone.ffn_dim", 64},
                    {"backbone.num_windows", 2},
                    {"backbone.pos_embed_train_size", 4},
                    {"projector.in_dim", 128},
                    {"projector.out_dim", 32},
                    {"projector.bottleneck_dim", 16},
                    {"projector.n_bottlenecks", 1},
                    {"decoder.layers", 2},
                    {"decoder.model_dim", 32},
                    {"decoder.ffn_dim", 64},
                    {"decoder.self_attn_heads", 4},
                    {"decoder.cross_attn_heads", 4},
                    {"decoder.cross_attn_n_levels", 1},
                    {"decoder.cross_attn_n_points", 2},
                    {"two_stage.n_groups", 1}};
  for (const auto &item : dimensions)
    gguf_set_val_u32(g, ("rfdetr." + std::string(item.key)).c_str(),
                     item.value);
  const char *names[] = {"cat", "dog"};
  const float mean[] = {0, 0, 0}, deviation[] = {1, 1, 1};
  const int32_t attention[] = {3, 6, 9}, stages[] = {3, 6, 9, 12};
  gguf_set_arr_str(g, "rfdetr.class_names", names, 2);
  gguf_set_arr_data(g, "rfdetr.preprocess.mean", GGUF_TYPE_FLOAT32, mean, 3);
  gguf_set_arr_data(g, "rfdetr.preprocess.std", GGUF_TYPE_FLOAT32, deviation,
                    3);
  gguf_set_arr_data(g, "rfdetr.backbone.global_attn_indices", GGUF_TYPE_INT32,
                    attention, 3);
  gguf_set_arr_data(g, "rfdetr.backbone.out_feature_indices", GGUF_TYPE_INT32,
                    stages, 4);
  gguf_set_val_bool(g, "rfdetr.has_segmentation_head", true);
  gguf_set_val_u32(g, "rfdetr.mask_downsample_ratio", 4);
  auto load = [&] {
    require(gguf_write_to_file(g, path, false));
    rfdetr_status status = RFDETR_OK;
    auto *model = rfdetr::model_load(path, &status);
    require((model && status == RFDETR_OK) ||
            (!model && status == RFDETR_ERR_MODEL_FORMAT));
    return std::unique_ptr<rfdetr::Model, decltype(&rfdetr::model_free)>(
        model, rfdetr::model_free);
  };
  auto model = load();
  require(bool(model)); // Stage 12 is a valid HF stage, not an attention index.
  std::unique_ptr<ggml_context, decltype(&ggml_free)> arena(
      ggml_init({512 * 1024, nullptr, true}), ggml_free);
  require(bool(arena));
  for (const auto &spec : rfdetr::expected_tensor_specs(model->config))
    model->tensors[spec.name] =
        ggml_new_tensor(arena.get(), GGML_TYPE_F32, 4, spec.ne);
  require(rfdetr::model_validate_tensors(*model) == RFDETR_OK);
  // Exercise structural mismatches before any allocation/graph assertion.
  for (const char *name :
       {"backbone.patch_embed.weight", "backbone.pos_embed",
        "projector.cv2.conv.weight",
        "decoder.layers.0.cross_attn.sampling_offsets.weight",
        "heads.class_embed.weight",
        "segmentation_head.blocks.1.dwconv.weight"}) {
    auto *t = model->tensors.at(name);
    ++t->ne[3];
    require(rfdetr::model_validate_tensors(*model) == RFDETR_ERR_MODEL_FORMAT);
    --t->ne[3];
    t->type = GGML_TYPE_I32;
    require(rfdetr::model_validate_tensors(*model) == RFDETR_ERR_MODEL_FORMAT);
    t->type = GGML_TYPE_F16;
    require(rfdetr::model_validate_tensors(*model) == RFDETR_OK);
    t->type = GGML_TYPE_F32;
  }
  model->tensors.at("backbone.cls_token")->type = GGML_TYPE_F16;
  require(rfdetr::model_validate_tensors(*model) == RFDETR_ERR_MODEL_FORMAT);
  model->tensors.at("backbone.cls_token")->type = GGML_TYPE_F32;
  model->tensors.at("decoder.norm.bias")->type = GGML_TYPE_F16;
  require(rfdetr::model_validate_tensors(*model) == RFDETR_ERR_MODEL_FORMAT);
  model->tensors.at("decoder.norm.bias")->type = GGML_TYPE_F32;
  gguf_set_val_str(g, "rfdetr.has_segmentation_head", "true");
  require(!load());
  gguf_set_val_bool(g, "rfdetr.has_segmentation_head", true);
  gguf_set_val_u32(g, "rfdetr.mask_downsample_ratio", 32);
  require(!load());
  gguf_set_val_u32(g, "rfdetr.mask_downsample_ratio", 4);
  gguf_set_val_bool(g, "rfdetr.preprocess.resize_mode", true);
  require(!load());
  gguf_set_val_str(g, "rfdetr.preprocess.resize_mode", "bilinear_no_antialias");
  gguf_set_val_u32(g, "rfdetr.decoder.cross_attn_n_levels", 2);
  require(!load()); // The native deformable-attention operator is single-level.
  gguf_set_val_u32(g, "rfdetr.decoder.cross_attn_n_levels", 1);
  const int32_t invalid_stages[] = {0, 6, 9, 12};
  gguf_set_arr_data(g, "rfdetr.backbone.out_feature_indices", GGUF_TYPE_INT32,
                    invalid_stages, 4);
  require(!load());
  const int32_t duplicate_stages[] = {3, 6, 6, 12};
  gguf_set_arr_data(g, "rfdetr.backbone.out_feature_indices", GGUF_TYPE_INT32,
                    duplicate_stages, 4);
  require(!load());
  const int32_t excessive_stages[] = {2, 3, 6, 9, 12};
  gguf_set_arr_data(g, "rfdetr.backbone.out_feature_indices", GGUF_TYPE_INT32,
                    excessive_stages, 5);
  gguf_set_val_u32(g, "rfdetr.projector.in_dim", 160);
  require(!load()); // The backbone publishes at most four feature maps.
}
void conversion_contract(const std::string &root) {
  const auto read = [&](const char *name) {
    rfdetr_status status = RFDETR_OK;
    std::unique_ptr<rfdetr::Model, decltype(&rfdetr::model_free)> model(
        rfdetr::model_load(root + "/" + name + ".gguf", &status),
        rfdetr::model_free);
    require(model && status == RFDETR_OK);
    return model->config.class_names;
  };
  require(read("custom") == std::vector<std::string>({"cat", "猫", ""}));
  for (const auto *name : {"namespace", "lightning", "top-level"})
    require(read(name) == std::vector<std::string>({"cat", "dog"}));
  for (const auto *name : {"unnamed", "empty"})
    require(read(name) == std::vector<std::string>({"class_0", "class_1"}));
  require(read("single") == std::vector<std::string>({"cat", ""}));
  const auto coco = read("coco");
  require(coco.size() == 91 && coco[0].empty() && coco[12].empty() &&
          coco[1] == "person" && coco[18] == "dog" && coco[90] == "toothbrush");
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
  const float multiple[] = {4.f, 3.f, 2.f, 1.f};
  require(rfdetr::select_roboflow(multiple, boxes, masks, 1, 1, .5f, 2, 2, .5f,
                                  3, 3, 8, 4, 1024, &detections,
                                  &count) == RFDETR_OK);
  require(count == 3 && detections[0].class_id == 0 &&
          detections[1].class_id == 1 && detections[0].x1 == 0 &&
          detections[1].x1 == 0 && detections[2].x1 == 4 &&
          detections[0].mask[0] == 255 && detections[1].mask[0] == 255 &&
          detections[2].mask[0] == 0);
  rfdetr_detections_free(detections, count);
  require(rfdetr::select_roboflow(multiple, boxes, nullptr, 0, 0, .5f, 2, 2,
                                  .5f, 0, 3, 8, 4, 1024, &detections,
                                  &count) == RFDETR_OK &&
          !count && !detections);
  const float ties[] = {2.f, 2.f, 2.f, 2.f};
  const uint32_t only_second = 1;
  require(rfdetr::select_roboflow(multiple, boxes, masks, 1, 1, .5f, 2, 2, .5f,
                                  1, 1, 8, 4, 1024, &detections, &count,
                                  nullptr, nullptr, &only_second,
                                  1) == RFDETR_OK &&
          !detections && !count); // Filter after top-k; do not backfill.
  require(rfdetr::select_roboflow(multiple, boxes, masks, 1, 1, .5f, 2, 2, .5f,
                                  4, 1, 8, 4, 1024, &detections, &count,
                                  nullptr, nullptr, &only_second,
                                  1) == RFDETR_OK &&
          count == 1 && detections[0].class_id == 1 &&
          detections[0].mask[0] == 255);
  rfdetr_detections_free(detections, count);
  require(rfdetr::select_roboflow(ties, boxes, nullptr, 0, 0, .5f, 2, 2, .5f, 2,
                                  2, 8, 4, 1024, &detections,
                                  &count) == RFDETR_OK);
  require(count == 2 && detections[0].class_id == 0 &&
          detections[1].class_id == 1 && detections[1].x1 == 0);
  rfdetr_detections_free(detections, count);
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
  const unsigned char rgb[] = {255, 127, 0};
  image.data = rgb;
  image.bytes = image.stride = 3;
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

  bool aborted = true;
  image.cancelled = abort_graph;
  image.cancel_user = &aborted;
  require(rfdetr_preprocess(&image, 2, 2, mean, deviation, true, &pixels, &w,
                            &h) == RFDETR_ERR_CANCELLED &&
          !pixels);
  require(rfdetr_select_detections(logits, boxes, 2, 2, .5f, 300, nullptr, 0, 8,
                                   4, 1024, &detections, &count, abort_graph,
                                   &aborted) == RFDETR_ERR_CANCELLED &&
          !detections && !count);

  // Exercise admission/dispatch on a tiny arithmetic graph, not a model.
  rfdetr_status backend_status = RFDETR_OK;
  auto backend = rfdetr::init_backend_ctx(1, &backend_status);
  require(backend_status == RFDETR_OK && backend.cpu && !backend.gpu);
  auto *metadata = ggml_init({64 * 1024, nullptr, true});
  require(metadata != nullptr);
  auto *input = ggml_new_tensor_1d(metadata, GGML_TYPE_F32, 4);
  ggml_set_input(input);
  auto *output = ggml_scale(metadata, input, 2.f);
  ggml_set_output(output);
  auto *graph = ggml_new_graph_custom(metadata, 32, false);
  ggml_build_forward_expand(graph, output);
  backend.memory_limit = 1;
  require(!rfdetr::backend_ctx_graph_alloc(backend, graph, 0) &&
          backend.failure == RFDETR_ERR_RESOURCE_LIMIT);
  backend.memory_limit = 1024 * 1024;
  backend.failure = RFDETR_OK;
  require(rfdetr::backend_ctx_graph_alloc(backend, graph, 0));
  const float before[] = {1, 2, 3, 4};
  float after[4] = {};
  ggml_backend_tensor_set(input, before, 0, sizeof(before));
  require(rfdetr::backend_ctx_graph_compute(backend, graph, 0) ==
          GGML_STATUS_SUCCESS);
  ggml_backend_tensor_get(output, after, 0, sizeof(after));
  require(after[0] == 2 && after[3] == 8 && backend.peak_bytes > 0);
  backend.cancelled = abort_graph;
  backend.cancel_user = &aborted;
  require(rfdetr::backend_ctx_graph_compute(backend, graph, 0) ==
              GGML_STATUS_ABORTED &&
          backend.failure == RFDETR_ERR_CANCELLED);
  ggml_free(metadata);
  metadata = ggml_init({4096, nullptr, true});
  require(metadata != nullptr);
  auto *half = ggml_new_tensor_1d(metadata, GGML_TYPE_F16, 4);
  auto storage = ggml_backend_alloc_ctx_tensors(metadata, backend.cpu);
  require(storage != nullptr);
  const ggml_fp16_t values[] = {ggml_fp32_to_fp16(.25f),
                                ggml_fp32_to_fp16(-.5f), ggml_fp32_to_fp16(1.f),
                                ggml_fp32_to_fp16(2.f)};
  ggml_backend_tensor_set(half, values, 0, sizeof(values));
  require(rfdetr::tensor_read_f32(half, after, 4) == RFDETR_OK &&
          after[0] == .25f && after[1] == -.5f && after[3] == 2.f);
  require(rfdetr::tensor_read_f32(half, after, 3) == RFDETR_ERR_MODEL_FORMAT);
  ggml_backend_buffer_free(storage);
  ggml_free(metadata);
  metadata = ggml_init({128 * 1024, nullptr, true});
  require(metadata != nullptr);
  auto *kernel = ggml_new_tensor_4d(metadata, GGML_TYPE_F32, 1, 1, 1, 1);
  input = ggml_new_tensor_4d(metadata, GGML_TYPE_F32, 2, 2, 1, 1);
  ggml_set_input(kernel);
  ggml_set_input(input);
  output = rfdetr::ops::conv2d(metadata, kernel, input, 1, 1, 0, 0);
  ggml_set_output(output);
  graph = ggml_new_graph_custom(metadata, 64, false);
  ggml_build_forward_expand(graph, output);
  backend.cancelled = nullptr;
  backend.failure = RFDETR_OK;
  require(rfdetr::backend_ctx_graph_alloc(backend, graph, 0));
  const float coefficient = .123456789f;
  const float samples[] = {3.1415927f, 1.4142135f, -.3333333f, .7777777f};
  ggml_backend_tensor_set(kernel, &coefficient, 0, sizeof(coefficient));
  ggml_backend_tensor_set(input, samples, 0, sizeof(samples));
  require(rfdetr::backend_ctx_graph_compute(backend, graph, 0) ==
          GGML_STATUS_SUCCESS);
  ggml_backend_tensor_get(output, after, 0, sizeof(after));
  for (size_t i = 0; i < 4; ++i)
    require(std::fabs(after[i] - samples[i] * coefficient) < 1e-7f);
  ggml_free(metadata);
  // CPU F16 dot kernels round F32 activations to their F16 right-operand
  // representation. This is distinct from Raphael's F32 activation policy.
  metadata = ggml_init({128 * 1024, nullptr, true});
  require(metadata != nullptr);
  kernel = ggml_new_tensor_2d(metadata, GGML_TYPE_F16, 64, 1);
  input = ggml_new_tensor_2d(metadata, GGML_TYPE_F32, 64, 1);
  ggml_set_input(kernel);
  ggml_set_input(input);
  output = ggml_mul_mat(metadata, kernel, input);
  ggml_set_output(output);
  graph = ggml_new_graph_custom(metadata, 64, false);
  ggml_build_forward_expand(graph, output);
  require(rfdetr::backend_ctx_graph_alloc(backend, graph, 0));
  std::vector<ggml_fp16_t> half_weights(64, ggml_fp32_to_fp16(1));
  std::vector<float> fractional(64, 1.0003f);
  ggml_backend_tensor_set(kernel, half_weights.data(), 0,
                          half_weights.size() * sizeof(ggml_fp16_t));
  ggml_backend_tensor_set(input, fractional.data(), 0,
                          fractional.size() * sizeof(float));
  require(rfdetr::backend_ctx_graph_compute(backend, graph, 0) ==
          GGML_STATUS_SUCCESS);
  ggml_backend_tensor_get(output, after, 0, sizeof(float));
  require(std::fabs(after[0] - 64) < 1e-6f);
  ggml_free(metadata);
  auto *weight_metadata = ggml_init({4096, nullptr, true});
  require(weight_metadata != nullptr);
  kernel = ggml_new_tensor_2d(weight_metadata, GGML_TYPE_F16, 64, 1);
  storage = ggml_backend_alloc_ctx_tensors(weight_metadata, backend.cpu);
  require(storage != nullptr);
  ggml_backend_tensor_set(kernel, half_weights.data(), 0,
                          half_weights.size() * sizeof(ggml_fp16_t));
  metadata = ggml_init({128 * 1024, nullptr, true});
  require(metadata != nullptr);
  input = ggml_new_tensor_2d(metadata, GGML_TYPE_F32, 64, 1);
  ggml_set_input(input);
  output = rfdetr::ops::mul_mat(metadata, kernel, input);
  ggml_set_output(output);
  graph = ggml_new_graph_custom(metadata, 64, false);
  ggml_build_forward_expand(graph, output);
  require(rfdetr::backend_ctx_graph_alloc(backend, graph, 0));
  ggml_backend_tensor_set(input, fractional.data(), 0,
                          fractional.size() * sizeof(float));
  require(rfdetr::backend_ctx_graph_compute(backend, graph, 0) ==
          GGML_STATUS_SUCCESS);
  ggml_backend_tensor_get(output, after, 0, sizeof(float));
  require(std::fabs(after[0] - 64.f * 1.0003f) < 1e-4f);
  require(kernel->type == GGML_TYPE_F16 && ggml_nbytes(kernel) == 128);
  ggml_free(metadata);
  ggml_backend_buffer_free(storage);
  ggml_free(weight_metadata);
  rfdetr::free_backend_ctx(backend);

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
  loader_contract(path);
}
} // namespace
extern "C" void *__real_calloc(size_t, size_t);
extern "C" void *__wrap_calloc(size_t n, size_t size) {
  return fail_calloc ? nullptr : __real_calloc(n, size);
}
int main(int argc, char **argv) {
  if (argc != 2 && !(argc == 3 && std::string(argv[1]) == "--conversion"))
    return 2;
  try {
    ailo_test::on_small_worker([&] {
      if (argc == 3)
        conversion_contract(argv[2]);
      else
        exercise(argv[1]);
    });
    if (argc == 2)
      std::remove(argv[1]);
    return 0;
  } catch (const std::exception &error) {
    std::fprintf(stderr, "%s\n", error.what());
    return 1;
  }
}
