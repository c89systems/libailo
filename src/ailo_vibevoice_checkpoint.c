/* Copyright 2026 C89 Systems AB. SPDX-License-Identifier: MIT.
 * GGUF model layout derived from LocalAI vibevoice.cpp, copyright (c) 2026
 * Ettore Di Giacinto. See NOTICES for the upstream revision and license. */
#define _POSIX_C_SOURCE 200809L
#include "ailo_vibevoice_internal.h"

#include "ailo_error_internal.h"

#include <stdio.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>

static int bind_weights(ailo_vv_file *file) {
  struct ggml_tensor *tensor;
  const size_t base = gguf_get_data_offset(file->metadata);
  const int64_t count = gguf_get_n_tensors(file->metadata);
  size_t offset, size;
  int64_t i;

  if (base > file->size)
    return 0;
  for (i = 0; i < count; ++i) {
    offset = gguf_get_tensor_offset(file->metadata, i);
    size = gguf_get_tensor_size(file->metadata, i);
    if (offset > file->size - base || size > file->size - base - offset)
      return 0;
    tensor =
        ggml_get_tensor(file->tensors, gguf_get_tensor_name(file->metadata, i));
    if (!tensor || ggml_nbytes(tensor) != size ||
        ggml_backend_tensor_alloc(file->buffer, tensor,
                                  (char *)file->map + base + offset) !=
            GGML_STATUS_SUCCESS)
      return 0;
  }
  return 1;
}

ailo_status ailo_vv_file_open(ailo_vv_file *file, const char *path,
                              ailo_error *error) {
  struct gguf_init_params params;
  struct stat info;
  FILE *input;
  int fd;
  ailo_status status;
  const char *message;

  input = fopen(path, "rb");
  if (!input)
    return ailo_error_set(error, AILO_IO_FAILED,
                          "Could not open VibeVoice GGUF");
  fd = fileno(input);
  status = AILO_IO_FAILED;
  message = "Could not map VibeVoice GGUF";
  if (fstat(fd, &info) || !S_ISREG(info.st_mode) || info.st_size <= 0 ||
      (off_t)(size_t)info.st_size != info.st_size)
    goto done;

  params.no_alloc = true;
  params.ctx = &file->tensors;
  status = AILO_MODEL_FAILED;
  message = "Invalid VibeVoice GGUF metadata or tensor range";
  file->metadata = gguf_init_from_file_ptr(input, params);
  if (!file->metadata)
    goto done;

  /* Binding weights to file-backed CPU pages avoids allocating and reading
   * a second copy of a multi-gigabyte checkpoint during startup. */
  file->size = (size_t)info.st_size;
  file->map = mmap(NULL, file->size, PROT_READ, MAP_PRIVATE, fd, 0);
  if (file->map == MAP_FAILED) {
    file->map = NULL;
    status = AILO_IO_FAILED;
    message = "Could not map VibeVoice GGUF";
    goto done;
  }
  file->buffer = ggml_backend_cpu_buffer_from_ptr(file->map, file->size);
  if (!file->buffer) {
    status = AILO_NO_MEMORY;
    message = "Could not allocate VibeVoice weight buffer metadata";
    goto done;
  }
  ggml_backend_buffer_set_usage(file->buffer,
                                GGML_BACKEND_BUFFER_USAGE_WEIGHTS);
  if (bind_weights(file))
    status = AILO_OK;

done:
  fclose(input);
  if (status != AILO_OK) {
    ailo_vv_file_close(file);
    return ailo_error_set(error, status, message);
  }
  ailo_error_clear(error);
  return AILO_OK;
}

void ailo_vv_file_close(ailo_vv_file *file) {
  if (file->buffer)
    ggml_backend_buffer_free(file->buffer);
  if (file->metadata)
    gguf_free(file->metadata);
  if (file->tensors)
    ggml_free(file->tensors);
  if (file->map)
    munmap(file->map, file->size);
  memset(file, 0, sizeof(*file));
}

int ailo_vv_file_i32(const ailo_vv_file *file, const char *key, int fallback) {
  const int64_t id = gguf_find_key(file->metadata, key);
  uint32_t value;
  if (id >= 0 && gguf_get_kv_type(file->metadata, id) == GGUF_TYPE_INT32)
    return gguf_get_val_i32(file->metadata, id);
  if (id >= 0 && gguf_get_kv_type(file->metadata, id) == GGUF_TYPE_UINT32) {
    value = gguf_get_val_u32(file->metadata, id);
    if (value <= INT_MAX)
      return (int)value;
  }
  return fallback;
}

float ailo_vv_file_f32(const ailo_vv_file *file, const char *key,
                       float fallback) {
  const int64_t id = gguf_find_key(file->metadata, key);
  if (id >= 0 && gguf_get_kv_type(file->metadata, id) == GGUF_TYPE_FLOAT32)
    return gguf_get_val_f32(file->metadata, id);
  return fallback;
}

const char *ailo_vv_file_str(const ailo_vv_file *file, const char *key) {
  const int64_t id = gguf_find_key(file->metadata, key);
  if (id >= 0 && gguf_get_kv_type(file->metadata, id) == GGUF_TYPE_STRING)
    return gguf_get_val_str(file->metadata, id);
  return NULL;
}

int ailo_vv_weights_vectors_init(ailo_vv_weights *weights) {
  struct ggml_init_params params;
  struct ggml_tensor *tensor;

  params.mem_size = 1024;
  params.mem_buffer = NULL;
  params.no_alloc = false;
  for (tensor = ggml_get_first_tensor(weights->file.tensors); tensor;
       tensor = ggml_get_next_tensor(weights->file.tensors, tensor))
    if (tensor->type == GGML_TYPE_F16 && ggml_is_vector(tensor))
      params.mem_size +=
          ggml_tensor_overhead() + ggml_nelements(tensor) * sizeof(float) + 64;
  weights->vectors = ggml_init(params);
  return weights->vectors != NULL;
}

struct ggml_tensor *ailo_vv_matrix(const ailo_vv_weights *weights,
                                   const char *name, int columns, int rows) {
  struct ggml_tensor *t = ggml_get_tensor(weights->file.tensors, name);
  if (!t || t->ne[0] != columns || t->ne[1] != rows || t->ne[2] != 1 ||
      t->ne[3] != 1 || !ggml_is_contiguous(t))
    return NULL;
  if (t->type != GGML_TYPE_F32 && t->type != GGML_TYPE_F16 &&
      t->type != GGML_TYPE_Q8_0)
    return NULL;
  return t;
}

struct ggml_tensor *ailo_vv_vector(const ailo_vv_weights *weights,
                                   const char *name, int columns) {
  struct ggml_tensor *t, *converted;
  t = ailo_vv_matrix(weights, name, columns, 1);
  if (!t || t->type == GGML_TYPE_F32)
    return t;
  if (t->type != GGML_TYPE_F16)
    return NULL;
  converted = ggml_get_tensor(weights->vectors, name);
  if (!converted) {
    converted = ggml_new_tensor_1d(weights->vectors, GGML_TYPE_F32, columns);
    ggml_set_name(converted, name);
    ggml_fp16_to_fp32_row(t->data, converted->data, columns);
  }
  return converted;
}
