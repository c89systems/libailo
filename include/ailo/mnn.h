/* Copyright 2026 C89 Systems AB. SPDX-License-Identifier: MIT. */
/* Generated from the MNN public declarations. Upstream copyright (c)
 * 2018 Alibaba Group Holding Limited. See vendor/licenses/mnn.txt. */
#ifndef AILO_MNN_H
#define AILO_MNN_H
#include "ailo/base.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Native status results are separate from bridge failures. Outputs supplied
 * by value are owned. Outputs from native references and session/tensor views
 * are borrowed from their original owner. Match constructors and factories
 * with the corresponding release operation. See the upstream native contract
 * for model trust, callback timing, and operation-specific preconditions. */
typedef struct ailo_mnn_auto_time ailo_mnn_auto_time;
typedef struct ailo_mnn_backend ailo_mnn_backend;
typedef struct ailo_mnn_backend_config ailo_mnn_backend_config;
typedef struct ailo_mnn_buffer_storage ailo_mnn_buffer_storage;
typedef struct ailo_mnn_cv_image_process ailo_mnn_cv_image_process;
typedef struct ailo_mnn_cv_image_process_config
    ailo_mnn_cv_image_process_config;
typedef struct ailo_mnn_cv_matrix ailo_mnn_cv_matrix;
typedef struct ailo_mnn_cv_point ailo_mnn_cv_point;
typedef struct ailo_mnn_cv_rect ailo_mnn_cv_rect;
typedef struct ailo_mnn_expr_callback ailo_mnn_expr_callback;
typedef struct ailo_mnn_expr_callback_index ailo_mnn_expr_callback_index;
typedef struct ailo_mnn_express_executor ailo_mnn_express_executor;
typedef struct ailo_mnn_express_executor_activation
    ailo_mnn_express_executor_activation;
typedef struct ailo_mnn_express_executor_attr ailo_mnn_express_executor_attr;
typedef struct ailo_mnn_express_executor_debug_tools
    ailo_mnn_express_executor_debug_tools;
typedef struct ailo_mnn_express_executor_requirement
    ailo_mnn_express_executor_requirement;
typedef struct ailo_mnn_express_executor_runtime_manager
    ailo_mnn_express_executor_runtime_manager;
typedef struct ailo_mnn_express_executor_scope ailo_mnn_express_executor_scope;
typedef struct ailo_mnn_express_executor_sub_graph
    ailo_mnn_express_executor_sub_graph;
typedef struct ailo_mnn_express_expr ailo_mnn_express_expr;
typedef struct ailo_mnn_express_expr_inside ailo_mnn_express_expr_inside;
typedef struct ailo_mnn_express_module ailo_mnn_express_module;
typedef struct ailo_mnn_express_module_backend_info
    ailo_mnn_express_module_backend_info;
typedef struct ailo_mnn_express_module_clone_context
    ailo_mnn_express_module_clone_context;
typedef struct ailo_mnn_express_module_config ailo_mnn_express_module_config;
typedef struct ailo_mnn_express_module_info ailo_mnn_express_module_info;
typedef struct ailo_mnn_express_optimizer ailo_mnn_express_optimizer;
typedef struct ailo_mnn_express_optimizer_config
    ailo_mnn_express_optimizer_config;
typedef struct ailo_mnn_express_optimizer_cost ailo_mnn_express_optimizer_cost;
typedef struct ailo_mnn_express_optimizer_parameters
    ailo_mnn_express_optimizer_parameters;
typedef struct ailo_mnn_express_runtime_attr ailo_mnn_express_runtime_attr;
typedef struct ailo_mnn_express_scope ailo_mnn_express_scope;
typedef struct ailo_mnn_express_scope_scoped_content
    ailo_mnn_express_scope_scoped_content;
typedef struct ailo_mnn_express_sub_graph ailo_mnn_express_sub_graph;
typedef struct ailo_mnn_express_variable ailo_mnn_express_variable;
typedef struct ailo_mnn_express_variable_info ailo_mnn_express_variable_info;
typedef struct ailo_mnn_express_varp ailo_mnn_express_varp;
typedef struct ailo_mnn_halide_buffer_t ailo_mnn_halide_buffer_t;
typedef struct ailo_mnn_halide_device_interface_impl_t
    ailo_mnn_halide_device_interface_impl_t;
typedef struct ailo_mnn_halide_device_interface_t
    ailo_mnn_halide_device_interface_t;
typedef struct ailo_mnn_halide_device_interface_t_buffer_copy_callback
    ailo_mnn_halide_device_interface_t_buffer_copy_callback;
typedef struct ailo_mnn_halide_device_interface_t_copy_to_device_callback
    ailo_mnn_halide_device_interface_t_copy_to_device_callback;
typedef struct ailo_mnn_halide_device_interface_t_copy_to_host_callback
    ailo_mnn_halide_device_interface_t_copy_to_host_callback;
typedef struct ailo_mnn_halide_device_interface_t_detach_native_callback
    ailo_mnn_halide_device_interface_t_detach_native_callback;
typedef struct ailo_mnn_halide_device_interface_t_device_and_host_free_callback
    ailo_mnn_halide_device_interface_t_device_and_host_free_callback;
typedef struct
    ailo_mnn_halide_device_interface_t_device_and_host_malloc_callback
        ailo_mnn_halide_device_interface_t_device_and_host_malloc_callback;
typedef struct ailo_mnn_halide_device_interface_t_device_crop_callback
    ailo_mnn_halide_device_interface_t_device_crop_callback;
typedef struct ailo_mnn_halide_device_interface_t_device_free_callback
    ailo_mnn_halide_device_interface_t_device_free_callback;
typedef struct ailo_mnn_halide_device_interface_t_device_malloc_callback
    ailo_mnn_halide_device_interface_t_device_malloc_callback;
typedef struct ailo_mnn_halide_device_interface_t_device_release_callback
    ailo_mnn_halide_device_interface_t_device_release_callback;
typedef struct ailo_mnn_halide_device_interface_t_device_release_crop_callback
    ailo_mnn_halide_device_interface_t_device_release_crop_callback;
typedef struct ailo_mnn_halide_device_interface_t_device_sync_callback
    ailo_mnn_halide_device_interface_t_device_sync_callback;
typedef struct ailo_mnn_halide_device_interface_t_wrap_native_callback
    ailo_mnn_halide_device_interface_t_wrap_native_callback;
typedef struct ailo_mnn_halide_dimension_t ailo_mnn_halide_dimension_t;
typedef struct ailo_mnn_halide_type_t ailo_mnn_halide_type_t;
typedef struct ailo_mnn_interpreter ailo_mnn_interpreter;
typedef struct ailo_mnn_map_mnn_forward_type_shared_ptr_runtime
    ailo_mnn_map_mnn_forward_type_shared_ptr_runtime;
typedef struct ailo_mnn_map_string_express_sub_graph
    ailo_mnn_map_string_express_sub_graph;
typedef struct ailo_mnn_map_string_express_varp
    ailo_mnn_map_string_express_varp;
typedef struct ailo_mnn_map_string_shared_ptr_express_executor_sub_graph
    ailo_mnn_map_string_shared_ptr_express_executor_sub_graph;
typedef struct ailo_mnn_map_string_string ailo_mnn_map_string_string;
typedef struct ailo_mnn_map_string_tensor_ptr ailo_mnn_map_string_tensor_ptr;
typedef struct ailo_mnn_net_t ailo_mnn_net_t;
typedef struct ailo_mnn_op ailo_mnn_op;
typedef struct ailo_mnn_op_t ailo_mnn_op_t;
typedef struct ailo_mnn_operator_info ailo_mnn_operator_info;
typedef struct
    ailo_mnn_pair_map_mnn_forward_type_shared_ptr_runtime_shared_ptr_runtime
        ailo_mnn_pair_map_mnn_forward_type_shared_ptr_runtime_shared_ptr_runtime;
typedef struct ailo_mnn_pair_map_string_express_varp_map_string_express_varp
    ailo_mnn_pair_map_string_express_varp_map_string_express_varp;
typedef struct ailo_mnn_pair_shared_ptr_express_expr_int
    ailo_mnn_pair_shared_ptr_express_expr_int;
typedef struct ailo_mnn_pair_void_const_ptr_size_t
    ailo_mnn_pair_void_const_ptr_size_t;
typedef struct ailo_mnn_runtime ailo_mnn_runtime;
typedef struct ailo_mnn_schedule_config ailo_mnn_schedule_config;
typedef struct ailo_mnn_schedule_config_path ailo_mnn_schedule_config_path;
typedef struct ailo_mnn_session ailo_mnn_session;
typedef struct ailo_mnn_shared_ptr_buffer_storage
    ailo_mnn_shared_ptr_buffer_storage;
typedef struct ailo_mnn_shared_ptr_express_executor
    ailo_mnn_shared_ptr_express_executor;
typedef struct ailo_mnn_shared_ptr_express_executor_activation
    ailo_mnn_shared_ptr_express_executor_activation;
typedef struct ailo_mnn_shared_ptr_express_executor_runtime_manager
    ailo_mnn_shared_ptr_express_executor_runtime_manager;
typedef struct ailo_mnn_shared_ptr_express_executor_sub_graph
    ailo_mnn_shared_ptr_express_executor_sub_graph;
typedef struct ailo_mnn_shared_ptr_express_expr
    ailo_mnn_shared_ptr_express_expr;
typedef struct ailo_mnn_shared_ptr_express_expr_inside
    ailo_mnn_shared_ptr_express_expr_inside;
typedef struct ailo_mnn_shared_ptr_express_module
    ailo_mnn_shared_ptr_express_module;
typedef struct ailo_mnn_shared_ptr_express_optimizer
    ailo_mnn_shared_ptr_express_optimizer;
typedef struct ailo_mnn_shared_ptr_express_optimizer_parameters
    ailo_mnn_shared_ptr_express_optimizer_parameters;
typedef struct ailo_mnn_shared_ptr_express_variable
    ailo_mnn_shared_ptr_express_variable;
typedef struct ailo_mnn_shared_ptr_runtime ailo_mnn_shared_ptr_runtime;
typedef struct ailo_mnn_string ailo_mnn_string;
typedef struct ailo_mnn_tensor ailo_mnn_tensor;
typedef struct ailo_mnn_tensor_callback_op_info
    ailo_mnn_tensor_callback_op_info;
typedef struct ailo_mnn_tensor_callback_op_name
    ailo_mnn_tensor_callback_op_name;
typedef struct ailo_mnn_timer ailo_mnn_timer;
typedef struct ailo_mnn_vector_ailo_bool ailo_mnn_vector_ailo_bool;
typedef struct ailo_mnn_vector_ailo_i32 ailo_mnn_vector_ailo_i32;
typedef struct ailo_mnn_vector_express_variable_info
    ailo_mnn_vector_express_variable_info;
typedef struct ailo_mnn_vector_express_varp ailo_mnn_vector_express_varp;
typedef struct ailo_mnn_vector_float ailo_mnn_vector_float;
typedef struct ailo_mnn_vector_int ailo_mnn_vector_int;
typedef struct ailo_mnn_vector_mnn_forward_type
    ailo_mnn_vector_mnn_forward_type;
typedef struct ailo_mnn_vector_schedule_config ailo_mnn_vector_schedule_config;
typedef struct ailo_mnn_vector_shared_ptr_express_expr
    ailo_mnn_vector_shared_ptr_express_expr;
typedef struct ailo_mnn_vector_shared_ptr_express_module
    ailo_mnn_vector_shared_ptr_express_module;
typedef struct ailo_mnn_vector_signed_char ailo_mnn_vector_signed_char;
typedef struct ailo_mnn_vector_string ailo_mnn_vector_string;
typedef struct ailo_mnn_vector_tensor_ptr ailo_mnn_vector_tensor_ptr;
typedef struct ailo_mnn_vector_weak_ptr_express_expr
    ailo_mnn_vector_weak_ptr_express_expr;
typedef struct ailo_mnn_vk_buffer ailo_mnn_vk_buffer;
typedef struct ailo_mnn_vk_device ailo_mnn_vk_device;
typedef struct ailo_mnn_vk_instance ailo_mnn_vk_instance;
typedef struct ailo_mnn_vk_physical_device ailo_mnn_vk_physical_device;
typedef struct ailo_mnn_vk_queue ailo_mnn_vk_queue;
typedef struct ailo_mnn_vulkan_context ailo_mnn_vulkan_context;
typedef struct ailo_mnn_vulkan_tensor_content ailo_mnn_vulkan_tensor_content;
typedef struct ailo_mnn_weak_ptr_express_expr ailo_mnn_weak_ptr_express_expr;
#define AILO_MNN_VERSION_MAJOR 3
#define AILO_MNN_VERSION_MINOR 6
#define AILO_MNN_VERSION_PATCH 2
#define AILO_MNN_VERSION "3.6.2"

typedef enum ailo_mnn_backend_config_memory_mode {
  AILO_MNN_BACKEND_CONFIG_MEMORY_MODE_MEMORY_NORMAL = 0,
  AILO_MNN_BACKEND_CONFIG_MEMORY_MODE_MEMORY_HIGH = 1,
  AILO_MNN_BACKEND_CONFIG_MEMORY_MODE_MEMORY_LOW = 2
} ailo_mnn_backend_config_memory_mode;

typedef enum ailo_mnn_backend_config_power_mode {
  AILO_MNN_BACKEND_CONFIG_POWER_MODE_POWER_NORMAL = 0,
  AILO_MNN_BACKEND_CONFIG_POWER_MODE_POWER_HIGH = 1,
  AILO_MNN_BACKEND_CONFIG_POWER_MODE_POWER_LOW = 2
} ailo_mnn_backend_config_power_mode;

typedef enum ailo_mnn_backend_config_precision_mode {
  AILO_MNN_BACKEND_CONFIG_PRECISION_MODE_PRECISION_NORMAL = 0,
  AILO_MNN_BACKEND_CONFIG_PRECISION_MODE_PRECISION_HIGH = 1,
  AILO_MNN_BACKEND_CONFIG_PRECISION_MODE_PRECISION_LOW = 2,
  AILO_MNN_BACKEND_CONFIG_PRECISION_MODE_PRECISION_LOW_BF16 = 3
} ailo_mnn_backend_config_precision_mode;

typedef enum ailo_mnn_cv_filter {
  AILO_MNN_CV_FILTER_NEAREST = 0,
  AILO_MNN_CV_FILTER_BILINEAR = 1,
  AILO_MNN_CV_FILTER_BICUBIC = 2
} ailo_mnn_cv_filter;

typedef enum ailo_mnn_cv_image_format {
  AILO_MNN_CV_IMAGE_FORMAT_RGBA = 0,
  AILO_MNN_CV_IMAGE_FORMAT_RGB = 1,
  AILO_MNN_CV_IMAGE_FORMAT_BGR = 2,
  AILO_MNN_CV_IMAGE_FORMAT_GRAY = 3,
  AILO_MNN_CV_IMAGE_FORMAT_BGRA = 4,
  AILO_MNN_CV_IMAGE_FORMAT_YCRCB = 5,
  AILO_MNN_CV_IMAGE_FORMAT_YUV = 6,
  AILO_MNN_CV_IMAGE_FORMAT_HSV = 7,
  AILO_MNN_CV_IMAGE_FORMAT_XYZ = 8,
  AILO_MNN_CV_IMAGE_FORMAT_BGR555 = 9,
  AILO_MNN_CV_IMAGE_FORMAT_BGR565 = 10,
  AILO_MNN_CV_IMAGE_FORMAT_YUV_NV21 = 11,
  AILO_MNN_CV_IMAGE_FORMAT_YUV_NV12 = 12,
  AILO_MNN_CV_IMAGE_FORMAT_YUV_I420 = 13,
  AILO_MNN_CV_IMAGE_FORMAT_HSV_FULL = 14
} ailo_mnn_cv_image_format;

typedef enum ailo_mnn_cv_matrix_scale_to_fit {
  AILO_MNN_CV_MATRIX_SCALE_TO_FIT_KFILL_SCALETOFIT = 0,
  AILO_MNN_CV_MATRIX_SCALE_TO_FIT_KSTART_SCALETOFIT = 1,
  AILO_MNN_CV_MATRIX_SCALE_TO_FIT_KCENTER_SCALETOFIT = 2,
  AILO_MNN_CV_MATRIX_SCALE_TO_FIT_KEND_SCALETOFIT = 3
} ailo_mnn_cv_matrix_scale_to_fit;

typedef enum ailo_mnn_cv_matrix_type_mask {
  AILO_MNN_CV_MATRIX_TYPE_MASK_KIDENTITY_MASK = 0,
  AILO_MNN_CV_MATRIX_TYPE_MASK_KTRANSLATE_MASK = 1,
  AILO_MNN_CV_MATRIX_TYPE_MASK_KSCALE_MASK = 2,
  AILO_MNN_CV_MATRIX_TYPE_MASK_KAFFINE_MASK = 4,
  AILO_MNN_CV_MATRIX_TYPE_MASK_KPERSPECTIVE_MASK = 8
} ailo_mnn_cv_matrix_type_mask;

typedef enum ailo_mnn_cv_wrap {
  AILO_MNN_CV_WRAP_CLAMP_TO_EDGE = 0,
  AILO_MNN_CV_WRAP_ZERO = 1,
  AILO_MNN_CV_WRAP_REPEAT = 2
} ailo_mnn_cv_wrap;

typedef enum ailo_mnn_error_code {
  AILO_MNN_ERROR_CODE_NO_ERROR = 0,
  AILO_MNN_ERROR_CODE_OUT_OF_MEMORY = 1,
  AILO_MNN_ERROR_CODE_NOT_SUPPORT = 2,
  AILO_MNN_ERROR_CODE_COMPUTE_SIZE_ERROR = 3,
  AILO_MNN_ERROR_CODE_NO_EXECUTION = 4,
  AILO_MNN_ERROR_CODE_INVALID_VALUE = 5,
  AILO_MNN_ERROR_CODE_INPUT_DATA_ERROR = 10,
  AILO_MNN_ERROR_CODE_CALL_BACK_STOP = 11,
  AILO_MNN_ERROR_CODE_TENSOR_NOT_SUPPORT = 20,
  AILO_MNN_ERROR_CODE_TENSOR_NEED_DIVIDE = 21,
  AILO_MNN_ERROR_CODE_FILE_CREATE_FAILED = 30,
  AILO_MNN_ERROR_CODE_FILE_REMOVE_FAILED = 31,
  AILO_MNN_ERROR_CODE_FILE_OPEN_FAILED = 32,
  AILO_MNN_ERROR_CODE_FILE_CLOSE_FAILED = 33,
  AILO_MNN_ERROR_CODE_FILE_RESIZE_FAILED = 34,
  AILO_MNN_ERROR_CODE_FILE_SEEK_FAILED = 35,
  AILO_MNN_ERROR_CODE_FILE_NOT_EXIST = 36,
  AILO_MNN_ERROR_CODE_FILE_UNMAP_FAILED = 37
} ailo_mnn_error_code;

typedef enum ailo_mnn_express_dimensionformat {
  AILO_MNN_EXPRESS_DIMENSIONFORMAT_NHWC = 0,
  AILO_MNN_EXPRESS_DIMENSIONFORMAT_NC4HW4 = 1,
  AILO_MNN_EXPRESS_DIMENSIONFORMAT_NCHW = 2
} ailo_mnn_express_dimensionformat;

typedef enum ailo_mnn_express_executor_gc_flag {
  AILO_MNN_EXPRESS_EXECUTOR_GC_FLAG_FULL = 0,
  AILO_MNN_EXPRESS_EXECUTOR_GC_FLAG_PART = 1
} ailo_mnn_express_executor_gc_flag;

typedef enum ailo_mnn_express_executor_lazy_mode {
  AILO_MNN_EXPRESS_EXECUTOR_LAZY_MODE_LAZY_FULL = 0,
  AILO_MNN_EXPRESS_EXECUTOR_LAZY_MODE_LAZY_CONTENT = 1,
  AILO_MNN_EXPRESS_EXECUTOR_LAZY_MODE_LAZY_COMPUTE_ONCE = 2
} ailo_mnn_express_executor_lazy_mode;

typedef enum ailo_mnn_express_expr_memory_type {
  AILO_MNN_EXPRESS_EXPR_MEMORY_TYPE_COPY = 0,
  AILO_MNN_EXPRESS_EXPR_MEMORY_TYPE_MOVE = 1,
  AILO_MNN_EXPRESS_EXPR_MEMORY_TYPE_REF = 2
} ailo_mnn_express_expr_memory_type;

typedef enum ailo_mnn_express_grid_sample_padding_mode {
  AILO_MNN_EXPRESS_GRID_SAMPLE_PADDING_MODE_GRID_SAMPLE_PADDING_ZEROS = 0,
  AILO_MNN_EXPRESS_GRID_SAMPLE_PADDING_MODE_GRID_SAMPLE_PADDING_BORDER = 1,
  AILO_MNN_EXPRESS_GRID_SAMPLE_PADDING_MODE_GRID_SAMPLE_PADDING_REFLECTION = 2
} ailo_mnn_express_grid_sample_padding_mode;

typedef enum ailo_mnn_express_interpolation_method {
  AILO_MNN_EXPRESS_INTERPOLATION_METHOD_BILINEAR = 0,
  AILO_MNN_EXPRESS_INTERPOLATION_METHOD_NEAREST = 1
} ailo_mnn_express_interpolation_method;

typedef enum ailo_mnn_express_optimizer_device {
  AILO_MNN_EXPRESS_OPTIMIZER_DEVICE_CPU = 0,
  AILO_MNN_EXPRESS_OPTIMIZER_DEVICE_GPU = 1,
  AILO_MNN_EXPRESS_OPTIMIZER_DEVICE_OTHER = 2,
  AILO_MNN_EXPRESS_OPTIMIZER_DEVICE_AUTO = 3
} ailo_mnn_express_optimizer_device;

typedef enum ailo_mnn_express_pad_value_mode {
  AILO_MNN_EXPRESS_PAD_VALUE_MODE_CONSTANT = 0,
  AILO_MNN_EXPRESS_PAD_VALUE_MODE_REFLECT = 1,
  AILO_MNN_EXPRESS_PAD_VALUE_MODE_SYMMETRIC = 2,
  AILO_MNN_EXPRESS_PAD_VALUE_MODE_EDGE = 3
} ailo_mnn_express_pad_value_mode;

typedef enum ailo_mnn_express_padding_mode {
  AILO_MNN_EXPRESS_PADDING_MODE_CAFFE = 0,
  AILO_MNN_EXPRESS_PADDING_MODE_VALID = 1,
  AILO_MNN_EXPRESS_PADDING_MODE_SAME = 2
} ailo_mnn_express_padding_mode;

typedef enum ailo_mnn_express_pooling_mode {
  AILO_MNN_EXPRESS_POOLING_MODE_MAXPOOL = 0,
  AILO_MNN_EXPRESS_POOLING_MODE_AVEPOOL = 1
} ailo_mnn_express_pooling_mode;

typedef enum ailo_mnn_express_varp_input_type {
  AILO_MNN_EXPRESS_VARP_INPUT_TYPE_INPUT = 0,
  AILO_MNN_EXPRESS_VARP_INPUT_TYPE_CONSTANT = 1,
  AILO_MNN_EXPRESS_VARP_INPUT_TYPE_TRAINABLE = 2
} ailo_mnn_express_varp_input_type;

typedef enum ailo_mnn_interpreter_external_path_type {
  AILO_MNN_INTERPRETER_EXTERNAL_PATH_TYPE_EXTERNAL_PATH_KVCACHE_DIR = 0,
  AILO_MNN_INTERPRETER_EXTERNAL_PATH_TYPE_EXTERNAL_FEATUREMAP_DIR = 1,
  AILO_MNN_INTERPRETER_EXTERNAL_PATH_TYPE_EXTERNAL_WEIGHT_DIR = 2,
  AILO_MNN_INTERPRETER_EXTERNAL_PATH_TYPE_EXTERNAL_NPU_FILE_DIR = 3,
  AILO_MNN_INTERPRETER_EXTERNAL_PATH_TYPE_EXTERNAL_PATH_PREFIXCACHE_DIR = 4
} ailo_mnn_interpreter_external_path_type;

typedef enum ailo_mnn_interpreter_geometry_compute_mask {
  AILO_MNN_INTERPRETER_GEOMETRY_COMPUTE_MASK_GEOMETRCOMPUTEMASK_FUSEREGION = 1,
  AILO_MNN_INTERPRETER_GEOMETRY_COMPUTE_MASK_GEOMETRCOMPUTEMASK_FUSEREGION_MULTI =
      2,
  AILO_MNN_INTERPRETER_GEOMETRY_COMPUTE_MASK_GEOMETRCOMPUTEMASK_USELOOP = 4,
  AILO_MNN_INTERPRETER_GEOMETRY_COMPUTE_MASK_GEOMETRCOMPUTEMASK_OPENCACHE = 8,
  AILO_MNN_INTERPRETER_GEOMETRY_COMPUTE_MASK_GEOMETRCOMPUTEMASK_ALL = 65535
} ailo_mnn_interpreter_geometry_compute_mask;

typedef enum ailo_mnn_interpreter_hint_mode {
  AILO_MNN_INTERPRETER_HINT_MODE_MAX_TUNING_NUMBER = 0,
  AILO_MNN_INTERPRETER_HINT_MODE_STRICT_CHECK_MODEL = 1,
  AILO_MNN_INTERPRETER_HINT_MODE_MEM_ALLOCATOR_TYPE = 2,
  AILO_MNN_INTERPRETER_HINT_MODE_WINOGRAD_MEMORY_LEVEL = 3,
  AILO_MNN_INTERPRETER_HINT_MODE_GEOMETRY_COMPUTE_MASK = 4,
  AILO_MNN_INTERPRETER_HINT_MODE_DYNAMIC_QUANT_OPTIONS = 5,
  AILO_MNN_INTERPRETER_HINT_MODE_CPU_LITTLECORE_DECREASE_RATE = 6,
  AILO_MNN_INTERPRETER_HINT_MODE_ATTENTION_OPTION = 7,
  AILO_MNN_INTERPRETER_HINT_MODE_KVCACHE_SIZE_LIMIT = 8,
  AILO_MNN_INTERPRETER_HINT_MODE_OP_ENCODER_NUMBER_FOR_COMMIT = 9,
  AILO_MNN_INTERPRETER_HINT_MODE_KVCACHE_INFO = 10,
  AILO_MNN_INTERPRETER_HINT_MODE_MMAP_FILE_SIZE = 11,
  AILO_MNN_INTERPRETER_HINT_MODE_USE_CACHED_MMAP = 12,
  AILO_MNN_INTERPRETER_HINT_MODE_INIT_THREAD_NUMBER = 13,
  AILO_MNN_INTERPRETER_HINT_MODE_CPU_CORE_IDS = 14,
  AILO_MNN_INTERPRETER_HINT_MODE_CPU_SME2_INSTRUCTIONS = 15,
  AILO_MNN_INTERPRETER_HINT_MODE_CPU_ENABLE_KLEIDIAI = 16,
  AILO_MNN_INTERPRETER_HINT_MODE_CPU_SME2_NEON_DIVISION_RATIO = 17
} ailo_mnn_interpreter_hint_mode;

typedef enum ailo_mnn_interpreter_session_info_code {
  AILO_MNN_INTERPRETER_SESSION_INFO_CODE_MEMORY = 0,
  AILO_MNN_INTERPRETER_SESSION_INFO_CODE_FLOPS = 1,
  AILO_MNN_INTERPRETER_SESSION_INFO_CODE_BACKENDS = 2,
  AILO_MNN_INTERPRETER_SESSION_INFO_CODE_RESIZE_STATUS = 3,
  AILO_MNN_INTERPRETER_SESSION_INFO_CODE_THREAD_NUMBER = 4,
  AILO_MNN_INTERPRETER_SESSION_INFO_CODE_ALL = 5
} ailo_mnn_interpreter_session_info_code;

typedef enum ailo_mnn_interpreter_session_mode {
  AILO_MNN_INTERPRETER_SESSION_MODE_SESSION_DEBUG = 0,
  AILO_MNN_INTERPRETER_SESSION_MODE_SESSION_RELEASE = 1,
  AILO_MNN_INTERPRETER_SESSION_MODE_SESSION_INPUT_INSIDE = 2,
  AILO_MNN_INTERPRETER_SESSION_MODE_SESSION_INPUT_USER = 3,
  AILO_MNN_INTERPRETER_SESSION_MODE_SESSION_OUTPUT_INSIDE = 4,
  AILO_MNN_INTERPRETER_SESSION_MODE_SESSION_OUTPUT_USER = 5,
  AILO_MNN_INTERPRETER_SESSION_MODE_SESSION_RESIZE_DIRECT = 6,
  AILO_MNN_INTERPRETER_SESSION_MODE_SESSION_RESIZE_DEFER = 7,
  AILO_MNN_INTERPRETER_SESSION_MODE_SESSION_BACKEND_FIX = 8,
  AILO_MNN_INTERPRETER_SESSION_MODE_SESSION_BACKEND_AUTO = 9,
  AILO_MNN_INTERPRETER_SESSION_MODE_SESSION_MEMORY_COLLECT = 10,
  AILO_MNN_INTERPRETER_SESSION_MODE_SESSION_MEMORY_CACHE = 11,
  AILO_MNN_INTERPRETER_SESSION_MODE_SESSION_CODEGEN_DISABLE = 12,
  AILO_MNN_INTERPRETER_SESSION_MODE_SESSION_CODEGEN_ENABLE = 13,
  AILO_MNN_INTERPRETER_SESSION_MODE_SESSION_RESIZE_CHECK = 14,
  AILO_MNN_INTERPRETER_SESSION_MODE_SESSION_RESIZE_FIX = 15,
  AILO_MNN_INTERPRETER_SESSION_MODE_MODULE_FORWARD_SEPARATE = 16,
  AILO_MNN_INTERPRETER_SESSION_MODE_MODULE_FORWARD_COMBINE = 17
} ailo_mnn_interpreter_session_mode;

typedef enum ailo_mnn_runtime_status {
  AILO_MNN_RUNTIME_STATUS_STATUS_SUPPORT_FP16 = 0,
  AILO_MNN_RUNTIME_STATUS_STATUS_SUPPORT_DOT_PRODUCT = 1,
  AILO_MNN_RUNTIME_STATUS_STATUS_SUPPORT_POWER_LOW = 2,
  AILO_MNN_RUNTIME_STATUS_STATUS_SUPPORT_SIMD_GROUP_REDUCE = 3,
  AILO_MNN_RUNTIME_STATUS_STATUS_SUPPORT_FUSED_PROJ = 4,
  AILO_MNN_RUNTIME_STATUS_STATUS_COUNT = 5
} ailo_mnn_runtime_status;

typedef enum ailo_mnn_schedule_config_path_mode {
  AILO_MNN_SCHEDULE_CONFIG_PATH_MODE_OP = 0,
  AILO_MNN_SCHEDULE_CONFIG_PATH_MODE_TENSOR = 1
} ailo_mnn_schedule_config_path_mode;

typedef enum ailo_mnn_tensor_dimension_type {
  AILO_MNN_TENSOR_DIMENSION_TYPE_TENSORFLOW = 0,
  AILO_MNN_TENSOR_DIMENSION_TYPE_CAFFE = 1,
  AILO_MNN_TENSOR_DIMENSION_TYPE_CAFFE_C4 = 2
} ailo_mnn_tensor_dimension_type;

typedef enum ailo_mnn_tensor_handle_data_type {
  AILO_MNN_TENSOR_HANDLE_DATA_TYPE_HANDLE_NONE = 0,
  AILO_MNN_TENSOR_HANDLE_DATA_TYPE_HANDLE_STRING = 1
} ailo_mnn_tensor_handle_data_type;

typedef enum ailo_mnn_tensor_map_type {
  AILO_MNN_TENSOR_MAP_TYPE_MAP_TENSOR_WRITE = 0,
  AILO_MNN_TENSOR_MAP_TYPE_MAP_TENSOR_READ = 1
} ailo_mnn_tensor_map_type;

typedef enum ailo_mnn_mnn_forward_type {
  AILO_MNN_MNN_FORWARD_TYPE_MNN_FORWARD_CPU = 0,
  AILO_MNN_MNN_FORWARD_TYPE_MNN_FORWARD_AUTO = 4,
  AILO_MNN_MNN_FORWARD_TYPE_MNN_FORWARD_METAL = 1,
  AILO_MNN_MNN_FORWARD_TYPE_MNN_FORWARD_CUDA = 2,
  AILO_MNN_MNN_FORWARD_TYPE_MNN_FORWARD_MUSA = 15,
  AILO_MNN_MNN_FORWARD_TYPE_MNN_FORWARD_OPENCL = 3,
  AILO_MNN_MNN_FORWARD_TYPE_MNN_FORWARD_OPENGL = 6,
  AILO_MNN_MNN_FORWARD_TYPE_MNN_FORWARD_VULKAN = 7,
  AILO_MNN_MNN_FORWARD_TYPE_MNN_FORWARD_NN = 5,
  AILO_MNN_MNN_FORWARD_TYPE_MNN_FORWARD_USER_0 = 8,
  AILO_MNN_MNN_FORWARD_TYPE_MNN_FORWARD_USER_1 = 9,
  AILO_MNN_MNN_FORWARD_TYPE_MNN_FORWARD_HEXAGON = 10,
  AILO_MNN_MNN_FORWARD_TYPE_MNN_FORWARD_USER_3 = 11,
  AILO_MNN_MNN_FORWARD_TYPE_MNN_FORWARD_ALL = 12,
  AILO_MNN_MNN_FORWARD_TYPE_MNN_FORWARD_CPU_EXTENSION = 13,
  AILO_MNN_MNN_FORWARD_TYPE_MNN_MEMORY_AHARDWAREBUFFER = 14,
  AILO_MNN_MNN_FORWARD_TYPE_MNN_FORWARD_QNN = 16,
  AILO_MNN_MNN_FORWARD_TYPE_MNN_CONVERT_QNN = 32,
  AILO_MNN_MNN_FORWARD_TYPE_MNN_CONVERT_NEUROPILOT = 33,
  AILO_MNN_MNN_FORWARD_TYPE_MNN_CONVERT_COREML = 34
} ailo_mnn_mnn_forward_type;

typedef enum ailo_mnn_mnn_gpu_mode {
  AILO_MNN_MNN_GPU_MODE_MNN_GPU_TUNING_NONE = 1,
  AILO_MNN_MNN_GPU_MODE_MNN_GPU_TUNING_HEAVY = 2,
  AILO_MNN_MNN_GPU_MODE_MNN_GPU_TUNING_WIDE = 4,
  AILO_MNN_MNN_GPU_MODE_MNN_GPU_TUNING_NORMAL = 8,
  AILO_MNN_MNN_GPU_MODE_MNN_GPU_TUNING_FAST = 16,
  AILO_MNN_MNN_GPU_MODE_MNN_GPU_MEMORY_BUFFER = 64,
  AILO_MNN_MNN_GPU_MODE_MNN_GPU_MEMORY_IMAGE = 128,
  AILO_MNN_MNN_GPU_MODE_MNN_GPU_RECORD_OP = 256,
  AILO_MNN_MNN_GPU_MODE_MNN_GPU_RECORD_BATCH = 512
} ailo_mnn_mnn_gpu_mode;

typedef enum ailo_mnn_mnn_qnn_mode {
  AILO_MNN_MNN_QNN_MODE_MNN_QNN_DUMP_INTERMEDIATE_OUTPUTS = 65536
} ailo_mnn_mnn_qnn_mode;

typedef enum ailo_mnn_halide_buffer_flags {
  AILO_MNN_HALIDE_BUFFER_FLAGS_HALIDE_BUFFER_FLAG_HOST_DIRTY = 1,
  AILO_MNN_HALIDE_BUFFER_FLAGS_HALIDE_BUFFER_FLAG_DEVICE_DIRTY = 2
} ailo_mnn_halide_buffer_flags;

typedef enum ailo_mnn_halide_type_code_t {
  AILO_MNN_HALIDE_TYPE_CODE_T_HALIDE_TYPE_INT = 0,
  AILO_MNN_HALIDE_TYPE_CODE_T_HALIDE_TYPE_UINT = 1,
  AILO_MNN_HALIDE_TYPE_CODE_T_HALIDE_TYPE_FLOAT = 2,
  AILO_MNN_HALIDE_TYPE_CODE_T_HALIDE_TYPE_HANDLE = 3,
  AILO_MNN_HALIDE_TYPE_CODE_T_HALIDE_TYPE_BFLOAT = 4
} ailo_mnn_halide_type_code_t;

typedef int (*ailo_mnn_halide_device_interface_t_buffer_copy_fn)(
    void *user, void *arg1, ailo_mnn_halide_buffer_t *arg2,
    const ailo_mnn_halide_device_interface_t *arg3,
    ailo_mnn_halide_buffer_t *arg4);
typedef int (*ailo_mnn_halide_device_interface_t_copy_to_device_fn)(
    void *user, void *arg1, ailo_mnn_halide_buffer_t *arg2,
    const ailo_mnn_halide_device_interface_t *arg3);
typedef int (*ailo_mnn_halide_device_interface_t_copy_to_host_fn)(
    void *user, void *arg1, ailo_mnn_halide_buffer_t *arg2);
typedef int (*ailo_mnn_halide_device_interface_t_detach_native_fn)(
    void *user, void *arg1, ailo_mnn_halide_buffer_t *arg2);
typedef int (*ailo_mnn_halide_device_interface_t_device_and_host_free_fn)(
    void *user, void *arg1, ailo_mnn_halide_buffer_t *arg2);
typedef int (*ailo_mnn_halide_device_interface_t_device_and_host_malloc_fn)(
    void *user, void *arg1, ailo_mnn_halide_buffer_t *arg2,
    const ailo_mnn_halide_device_interface_t *arg3);
typedef int (*ailo_mnn_halide_device_interface_t_device_crop_fn)(
    void *user, void *arg1, const ailo_mnn_halide_buffer_t *arg2,
    ailo_mnn_halide_buffer_t *arg3);
typedef int (*ailo_mnn_halide_device_interface_t_device_free_fn)(
    void *user, void *arg1, ailo_mnn_halide_buffer_t *arg2);
typedef int (*ailo_mnn_halide_device_interface_t_device_malloc_fn)(
    void *user, void *arg1, ailo_mnn_halide_buffer_t *arg2,
    const ailo_mnn_halide_device_interface_t *arg3);
typedef void (*ailo_mnn_halide_device_interface_t_device_release_fn)(
    void *user, void *arg1, const ailo_mnn_halide_device_interface_t *arg2);
typedef int (*ailo_mnn_halide_device_interface_t_device_release_crop_fn)(
    void *user, void *arg1, ailo_mnn_halide_buffer_t *arg2);
typedef int (*ailo_mnn_halide_device_interface_t_device_sync_fn)(
    void *user, void *arg1, ailo_mnn_halide_buffer_t *arg2);
typedef int (*ailo_mnn_halide_device_interface_t_wrap_native_fn)(
    void *user, void *arg1, ailo_mnn_halide_buffer_t *arg2, ailo_u64 arg3,
    const ailo_mnn_halide_device_interface_t *arg4);
typedef ailo_mnn_shared_ptr_express_expr ailo_mnn_express_exprp;
typedef ailo_mnn_vector_int ailo_mnn_express_ints;
typedef ailo_mnn_vector_express_varp ailo_mnn_express_varps;
typedef ailo_mnn_weak_ptr_express_expr ailo_mnn_express_weak_exprp;
typedef ailo_mnn_pair_map_mnn_forward_type_shared_ptr_runtime_shared_ptr_runtime
    ailo_mnn_runtime_info;
typedef ailo_mnn_tensor_callback_op_name ailo_mnn_tensor_call_back;
typedef ailo_mnn_tensor_callback_op_info ailo_mnn_tensor_call_back_with_info;
typedef ailo_bool (*ailo_mnn_tensor_callback_op_info_fn)(
    void *user, const ailo_mnn_vector_tensor_ptr *arg1,
    const ailo_mnn_operator_info *arg2);
typedef ailo_bool (*ailo_mnn_expr_callback_fn)(
    void *user, const ailo_mnn_shared_ptr_express_expr *arg1);
typedef ailo_bool (*ailo_mnn_expr_callback_index_fn)(
    void *user, const ailo_mnn_shared_ptr_express_expr *arg1, int arg2);
typedef ailo_bool (*ailo_mnn_tensor_callback_op_name_fn)(
    void *user, const ailo_mnn_vector_tensor_ptr *arg1,
    const ailo_mnn_string *arg2);

ailo_status ailo_mnn_auto_time_new(int line, const char *func,
                                   ailo_mnn_auto_time **out, ailo_error *error);
ailo_status ailo_mnn_auto_time_free(ailo_mnn_auto_time *self,
                                    ailo_error *error);
ailo_status ailo_mnn_cv_image_process_convert_const_uint8_t_int_int_int_tensor(
    ailo_mnn_cv_image_process *self, const unsigned char *source, int iw,
    int ih, int stride, ailo_mnn_tensor *dest, ailo_mnn_error_code *out,
    ailo_error *error);
ailo_status
ailo_mnn_cv_image_process_convert_const_uint8_t_int_int_int_void_int_int_int_int_halide_type_t(
    ailo_mnn_cv_image_process *self, const unsigned char *source, int iw,
    int ih, int stride, void *dest, int ow, int oh, int output_bpp,
    int output_stride, const ailo_mnn_halide_type_t *type,
    ailo_mnn_error_code *out, ailo_error *error);
ailo_status ailo_mnn_cv_image_process_create_const_config_const_tensor(
    const ailo_mnn_cv_image_process_config *config,
    const ailo_mnn_tensor *dst_tensor, ailo_mnn_cv_image_process **out,
    ailo_error *error);
ailo_status
ailo_mnn_cv_image_process_create_const_image_format_const_image_format_const_float_const_int_const_float_const_int_const_tensor(
    ailo_mnn_cv_image_format source_format,
    ailo_mnn_cv_image_format dest_format, const float *means, int mean_count,
    const float *normals, int normal_count, const ailo_mnn_tensor *dst_tensor,
    ailo_mnn_cv_image_process **out, ailo_error *error);
ailo_status
ailo_mnn_cv_image_process_create_image_tensor_halide_type_t_int_int_int_void(
    const ailo_mnn_halide_type_t *type, int w, int h, int bpp, void *p,
    ailo_mnn_tensor **out, ailo_error *error);
ailo_status
ailo_mnn_cv_image_process_destroy(ailo_mnn_cv_image_process *image_process,
                                  ailo_error *error);
ailo_status ailo_mnn_cv_image_process_draw(ailo_mnn_cv_image_process *self,
                                           unsigned char *img, int w, int h,
                                           int c, const int *regions, int num,
                                           const unsigned char *color,
                                           ailo_error *error);
ailo_status
ailo_mnn_cv_image_process_matrix(const ailo_mnn_cv_image_process *self,
                                 const ailo_mnn_cv_matrix **out,
                                 ailo_error *error);
ailo_status ailo_mnn_cv_image_process_set_draw(ailo_mnn_cv_image_process *self,
                                               ailo_error *error);
ailo_status
ailo_mnn_cv_image_process_set_matrix(ailo_mnn_cv_image_process *self,
                                     const ailo_mnn_cv_matrix *matrix,
                                     ailo_error *error);
ailo_status
ailo_mnn_cv_image_process_set_padding(ailo_mnn_cv_image_process *self,
                                      unsigned char value, ailo_error *error);
ailo_status ailo_mnn_cv_image_process_free(ailo_mnn_cv_image_process *self,
                                           ailo_error *error);
ailo_status ailo_mnn_cv_matrix_concat(const ailo_mnn_cv_matrix *a,
                                      const ailo_mnn_cv_matrix *b,
                                      ailo_mnn_cv_matrix **out,
                                      ailo_error *error);
ailo_status ailo_mnn_cv_matrix_i(const ailo_mnn_cv_matrix **out,
                                 ailo_error *error);
ailo_status ailo_mnn_cv_matrix_invalid_matrix(const ailo_mnn_cv_matrix **out,
                                              ailo_error *error);
ailo_status ailo_mnn_cv_matrix_make_all(float scale_x, float skew_x,
                                        float trans_x, float skew_y,
                                        float scale_y, float trans_y,
                                        float pers0, float pers1, float pers2,
                                        ailo_mnn_cv_matrix **out,
                                        ailo_error *error);
ailo_status ailo_mnn_cv_matrix_make_rect_to_rect(
    const ailo_mnn_cv_rect *src, const ailo_mnn_cv_rect *dst,
    ailo_mnn_cv_matrix_scale_to_fit stf, ailo_mnn_cv_matrix **out,
    ailo_error *error);
ailo_status ailo_mnn_cv_matrix_make_scale_float(float scale,
                                                ailo_mnn_cv_matrix **out,
                                                ailo_error *error);
ailo_status ailo_mnn_cv_matrix_make_scale_float_float(float sx, float sy,
                                                      ailo_mnn_cv_matrix **out,
                                                      ailo_error *error);
ailo_status ailo_mnn_cv_matrix_make_trans(float dx, float dy,
                                          ailo_mnn_cv_matrix **out,
                                          ailo_error *error);
ailo_status ailo_mnn_cv_matrix_new(ailo_mnn_cv_matrix **out, ailo_error *error);
ailo_status ailo_mnn_cv_matrix_set_affine_identity(float *affine,
                                                   ailo_error *error);
ailo_status ailo_mnn_cv_matrix_as_affine(const ailo_mnn_cv_matrix *self,
                                         float *affine, ailo_bool *out,
                                         ailo_error *error);
ailo_status ailo_mnn_cv_matrix_cheap_equal_to(const ailo_mnn_cv_matrix *self,
                                              const ailo_mnn_cv_matrix *m,
                                              ailo_bool *out,
                                              ailo_error *error);
ailo_status ailo_mnn_cv_matrix_dirty_matrix_type_cache(ailo_mnn_cv_matrix *self,
                                                       ailo_error *error);
ailo_status ailo_mnn_cv_matrix_dump(const ailo_mnn_cv_matrix *self,
                                    ailo_error *error);
ailo_status ailo_mnn_cv_matrix_get(const ailo_mnn_cv_matrix *self, int index,
                                   float *out, ailo_error *error);
ailo_status ailo_mnn_cv_matrix_get9(const ailo_mnn_cv_matrix *self,
                                    float *buffer, ailo_error *error);
ailo_status ailo_mnn_cv_matrix_get_max_scale(const ailo_mnn_cv_matrix *self,
                                             float *out, ailo_error *error);
ailo_status
ailo_mnn_cv_matrix_get_min_max_scales(const ailo_mnn_cv_matrix *self,
                                      float *scale_factors, ailo_bool *out,
                                      ailo_error *error);
ailo_status ailo_mnn_cv_matrix_get_min_scale(const ailo_mnn_cv_matrix *self,
                                             float *out, ailo_error *error);
ailo_status ailo_mnn_cv_matrix_get_persp_x(const ailo_mnn_cv_matrix *self,
                                           float *out, ailo_error *error);
ailo_status ailo_mnn_cv_matrix_get_persp_y(const ailo_mnn_cv_matrix *self,
                                           float *out, ailo_error *error);
ailo_status ailo_mnn_cv_matrix_get_scale_x(const ailo_mnn_cv_matrix *self,
                                           float *out, ailo_error *error);
ailo_status ailo_mnn_cv_matrix_get_scale_y(const ailo_mnn_cv_matrix *self,
                                           float *out, ailo_error *error);
ailo_status ailo_mnn_cv_matrix_get_skew_x(const ailo_mnn_cv_matrix *self,
                                          float *out, ailo_error *error);
ailo_status ailo_mnn_cv_matrix_get_skew_y(const ailo_mnn_cv_matrix *self,
                                          float *out, ailo_error *error);
ailo_status ailo_mnn_cv_matrix_get_translate_x(const ailo_mnn_cv_matrix *self,
                                               float *out, ailo_error *error);
ailo_status ailo_mnn_cv_matrix_get_translate_y(const ailo_mnn_cv_matrix *self,
                                               float *out, ailo_error *error);
ailo_status ailo_mnn_cv_matrix_get_type(const ailo_mnn_cv_matrix *self,
                                        ailo_mnn_cv_matrix_type_mask *out,
                                        ailo_error *error);
ailo_status ailo_mnn_cv_matrix_invert(const ailo_mnn_cv_matrix *self,
                                      ailo_mnn_cv_matrix *inverse,
                                      ailo_bool *out, ailo_error *error);
ailo_status ailo_mnn_cv_matrix_is_identity(const ailo_mnn_cv_matrix *self,
                                           ailo_bool *out, ailo_error *error);
ailo_status
ailo_mnn_cv_matrix_is_scale_translate(const ailo_mnn_cv_matrix *self,
                                      ailo_bool *out, ailo_error *error);
ailo_status ailo_mnn_cv_matrix_is_translate(const ailo_mnn_cv_matrix *self,
                                            ailo_bool *out, ailo_error *error);
ailo_status ailo_mnn_cv_matrix_map_points_point_const_point_int_const(
    const ailo_mnn_cv_matrix *self, ailo_mnn_cv_point *dst,
    const ailo_mnn_cv_point *src, int count, ailo_error *error);
ailo_status
ailo_mnn_cv_matrix_map_points_point_int_const(const ailo_mnn_cv_matrix *self,
                                              ailo_mnn_cv_point *pts, int count,
                                              ailo_error *error);
ailo_status ailo_mnn_cv_matrix_map_rect_const_rect_const(
    const ailo_mnn_cv_matrix *self, const ailo_mnn_cv_rect *src,
    ailo_mnn_cv_rect **out, ailo_error *error);
ailo_status
ailo_mnn_cv_matrix_map_rect_rect_const(const ailo_mnn_cv_matrix *self,
                                       ailo_mnn_cv_rect *rect, ailo_bool *out,
                                       ailo_error *error);
ailo_status ailo_mnn_cv_matrix_map_rect_rect_const_rect_const(
    const ailo_mnn_cv_matrix *self, ailo_mnn_cv_rect *dst,
    const ailo_mnn_cv_rect *src, ailo_bool *out, ailo_error *error);
ailo_status ailo_mnn_cv_matrix_map_rect_scale_translate(
    const ailo_mnn_cv_matrix *self, ailo_mnn_cv_rect *dst,
    const ailo_mnn_cv_rect *src, ailo_error *error);
ailo_status ailo_mnn_cv_matrix_map_xy_float_float_const(
    const ailo_mnn_cv_matrix *self, float x, float y, ailo_mnn_cv_point **out,
    ailo_error *error);
ailo_status ailo_mnn_cv_matrix_map_xy_float_float_point_const(
    const ailo_mnn_cv_matrix *self, float x, float y, ailo_mnn_cv_point *result,
    ailo_error *error);
ailo_status ailo_mnn_cv_matrix_not_equal(const ailo_mnn_cv_matrix *a,
                                         const ailo_mnn_cv_matrix *b,
                                         ailo_bool *out, ailo_error *error);
ailo_status ailo_mnn_cv_matrix_equal(const ailo_mnn_cv_matrix *a,
                                     const ailo_mnn_cv_matrix *b,
                                     ailo_bool *out, ailo_error *error);
ailo_status ailo_mnn_cv_matrix_at_int(ailo_mnn_cv_matrix *self, int index,
                                      float **out, ailo_error *error);
ailo_status ailo_mnn_cv_matrix_at_int_const(const ailo_mnn_cv_matrix *self,
                                            int index, float *out,
                                            ailo_error *error);
ailo_status ailo_mnn_cv_matrix_post_concat(ailo_mnn_cv_matrix *self,
                                           const ailo_mnn_cv_matrix *other,
                                           ailo_error *error);
ailo_status ailo_mnn_cv_matrix_post_i_div(ailo_mnn_cv_matrix *self, int divx,
                                          int divy, ailo_bool *out,
                                          ailo_error *error);
ailo_status ailo_mnn_cv_matrix_post_rotate_float(ailo_mnn_cv_matrix *self,
                                                 float degrees,
                                                 ailo_error *error);
ailo_status
ailo_mnn_cv_matrix_post_rotate_float_float_float(ailo_mnn_cv_matrix *self,
                                                 float degrees, float px,
                                                 float py, ailo_error *error);
ailo_status ailo_mnn_cv_matrix_post_scale_float_float(ailo_mnn_cv_matrix *self,
                                                      float sx, float sy,
                                                      ailo_error *error);
ailo_status ailo_mnn_cv_matrix_post_scale_float_float_float_float(
    ailo_mnn_cv_matrix *self, float sx, float sy, float px, float py,
    ailo_error *error);
ailo_status ailo_mnn_cv_matrix_post_skew_float_float(ailo_mnn_cv_matrix *self,
                                                     float kx, float ky,
                                                     ailo_error *error);
ailo_status ailo_mnn_cv_matrix_post_skew_float_float_float_float(
    ailo_mnn_cv_matrix *self, float kx, float ky, float px, float py,
    ailo_error *error);
ailo_status ailo_mnn_cv_matrix_post_translate(ailo_mnn_cv_matrix *self,
                                              float dx, float dy,
                                              ailo_error *error);
ailo_status ailo_mnn_cv_matrix_pre_concat(ailo_mnn_cv_matrix *self,
                                          const ailo_mnn_cv_matrix *other,
                                          ailo_error *error);
ailo_status ailo_mnn_cv_matrix_pre_rotate_float(ailo_mnn_cv_matrix *self,
                                                float degrees,
                                                ailo_error *error);
ailo_status
ailo_mnn_cv_matrix_pre_rotate_float_float_float(ailo_mnn_cv_matrix *self,
                                                float degrees, float px,
                                                float py, ailo_error *error);
ailo_status ailo_mnn_cv_matrix_pre_scale_float_float(ailo_mnn_cv_matrix *self,
                                                     float sx, float sy,
                                                     ailo_error *error);
ailo_status ailo_mnn_cv_matrix_pre_scale_float_float_float_float(
    ailo_mnn_cv_matrix *self, float sx, float sy, float px, float py,
    ailo_error *error);
ailo_status ailo_mnn_cv_matrix_pre_skew_float_float(ailo_mnn_cv_matrix *self,
                                                    float kx, float ky,
                                                    ailo_error *error);
ailo_status ailo_mnn_cv_matrix_pre_skew_float_float_float_float(
    ailo_mnn_cv_matrix *self, float kx, float ky, float px, float py,
    ailo_error *error);
ailo_status ailo_mnn_cv_matrix_pre_translate(ailo_mnn_cv_matrix *self, float dx,
                                             float dy, ailo_error *error);
ailo_status
ailo_mnn_cv_matrix_preserves_axis_alignment(const ailo_mnn_cv_matrix *self,
                                            ailo_bool *out, ailo_error *error);
ailo_status ailo_mnn_cv_matrix_rect_stays_rect(const ailo_mnn_cv_matrix *self,
                                               ailo_bool *out,
                                               ailo_error *error);
ailo_status ailo_mnn_cv_matrix_reset(ailo_mnn_cv_matrix *self,
                                     ailo_error *error);
ailo_status ailo_mnn_cv_matrix_set(ailo_mnn_cv_matrix *self, int index,
                                   float value, ailo_error *error);
ailo_status ailo_mnn_cv_matrix_set9(ailo_mnn_cv_matrix *self,
                                    const float *buffer, ailo_error *error);
ailo_status ailo_mnn_cv_matrix_set_affine(ailo_mnn_cv_matrix *self,
                                          const float *affine,
                                          ailo_error *error);
ailo_status ailo_mnn_cv_matrix_set_all(ailo_mnn_cv_matrix *self, float scale_x,
                                       float skew_x, float trans_x,
                                       float skew_y, float scale_y,
                                       float trans_y, float persp0,
                                       float persp1, float persp2,
                                       ailo_error *error);
ailo_status ailo_mnn_cv_matrix_set_concat(ailo_mnn_cv_matrix *self,
                                          const ailo_mnn_cv_matrix *a,
                                          const ailo_mnn_cv_matrix *b,
                                          ailo_error *error);
ailo_status ailo_mnn_cv_matrix_set_identity(ailo_mnn_cv_matrix *self,
                                            ailo_error *error);
ailo_status ailo_mnn_cv_matrix_set_persp_x(ailo_mnn_cv_matrix *self, float v,
                                           ailo_error *error);
ailo_status ailo_mnn_cv_matrix_set_persp_y(ailo_mnn_cv_matrix *self, float v,
                                           ailo_error *error);
ailo_status ailo_mnn_cv_matrix_set_poly_to_poly(ailo_mnn_cv_matrix *self,
                                                const ailo_mnn_cv_point *src,
                                                const ailo_mnn_cv_point *dst,
                                                int count, ailo_bool *out,
                                                ailo_error *error);
ailo_status ailo_mnn_cv_matrix_set_rect_to_rect(
    ailo_mnn_cv_matrix *self, const ailo_mnn_cv_rect *src,
    const ailo_mnn_cv_rect *dst, ailo_mnn_cv_matrix_scale_to_fit stf,
    ailo_bool *out, ailo_error *error);
ailo_status ailo_mnn_cv_matrix_set_rotate_float(ailo_mnn_cv_matrix *self,
                                                float degrees,
                                                ailo_error *error);
ailo_status
ailo_mnn_cv_matrix_set_rotate_float_float_float(ailo_mnn_cv_matrix *self,
                                                float degrees, float px,
                                                float py, ailo_error *error);
ailo_status ailo_mnn_cv_matrix_set_scale_float_float(ailo_mnn_cv_matrix *self,
                                                     float sx, float sy,
                                                     ailo_error *error);
ailo_status ailo_mnn_cv_matrix_set_scale_float_float_float_float(
    ailo_mnn_cv_matrix *self, float sx, float sy, float px, float py,
    ailo_error *error);
ailo_status ailo_mnn_cv_matrix_set_scale_translate(ailo_mnn_cv_matrix *self,
                                                   float sx, float sy, float tx,
                                                   float ty, ailo_error *error);
ailo_status ailo_mnn_cv_matrix_set_scale_x(ailo_mnn_cv_matrix *self, float v,
                                           ailo_error *error);
ailo_status ailo_mnn_cv_matrix_set_scale_y(ailo_mnn_cv_matrix *self, float v,
                                           ailo_error *error);
ailo_status ailo_mnn_cv_matrix_set_sin_cos_float_float(ailo_mnn_cv_matrix *self,
                                                       float sin_value,
                                                       float cos_value,
                                                       ailo_error *error);
ailo_status ailo_mnn_cv_matrix_set_sin_cos_float_float_float_float(
    ailo_mnn_cv_matrix *self, float sin_value, float cos_value, float px,
    float py, ailo_error *error);
ailo_status ailo_mnn_cv_matrix_set_skew_float_float(ailo_mnn_cv_matrix *self,
                                                    float kx, float ky,
                                                    ailo_error *error);
ailo_status ailo_mnn_cv_matrix_set_skew_float_float_float_float(
    ailo_mnn_cv_matrix *self, float kx, float ky, float px, float py,
    ailo_error *error);
ailo_status ailo_mnn_cv_matrix_set_skew_x(ailo_mnn_cv_matrix *self, float v,
                                          ailo_error *error);
ailo_status ailo_mnn_cv_matrix_set_skew_y(ailo_mnn_cv_matrix *self, float v,
                                          ailo_error *error);
ailo_status ailo_mnn_cv_matrix_set_translate(ailo_mnn_cv_matrix *self, float dx,
                                             float dy, ailo_error *error);
ailo_status ailo_mnn_cv_matrix_set_translate_x(ailo_mnn_cv_matrix *self,
                                               float v, ailo_error *error);
ailo_status ailo_mnn_cv_matrix_set_translate_y(ailo_mnn_cv_matrix *self,
                                               float v, ailo_error *error);
ailo_status ailo_mnn_cv_point_set(ailo_mnn_cv_point *self, float x, float y,
                                  ailo_error *error);
ailo_status ailo_mnn_cv_rect_intersects_const_rect_const_rect(
    const ailo_mnn_cv_rect *a, const ailo_mnn_cv_rect *b, ailo_bool *out,
    ailo_error *error);
ailo_status ailo_mnn_cv_rect_make_empty(ailo_mnn_cv_rect **out,
                                        ailo_error *error);
ailo_status ailo_mnn_cv_rect_make_iwh(int w, int h, ailo_mnn_cv_rect **out,
                                      ailo_error *error);
ailo_status ailo_mnn_cv_rect_make_ltrb(float l, float t, float r, float b,
                                       ailo_mnn_cv_rect **out,
                                       ailo_error *error);
ailo_status ailo_mnn_cv_rect_make_wh(float w, float h, ailo_mnn_cv_rect **out,
                                     ailo_error *error);
ailo_status ailo_mnn_cv_rect_make_xywh(float x, float y, float w, float h,
                                       ailo_mnn_cv_rect **out,
                                       ailo_error *error);
ailo_status ailo_mnn_cv_rect_as_scalars(const ailo_mnn_cv_rect *self,
                                        const float **out, ailo_error *error);
ailo_status ailo_mnn_cv_rect_bottom(const ailo_mnn_cv_rect *self, float *out,
                                    ailo_error *error);
ailo_status ailo_mnn_cv_rect_center_x(const ailo_mnn_cv_rect *self, float *out,
                                      ailo_error *error);
ailo_status ailo_mnn_cv_rect_center_y(const ailo_mnn_cv_rect *self, float *out,
                                      ailo_error *error);
ailo_status ailo_mnn_cv_rect_contains(const ailo_mnn_cv_rect *self, float x,
                                      float y, ailo_bool *out,
                                      ailo_error *error);
ailo_status ailo_mnn_cv_rect_height(const ailo_mnn_cv_rect *self, float *out,
                                    ailo_error *error);
ailo_status ailo_mnn_cv_rect_inset(ailo_mnn_cv_rect *self, float dx, float dy,
                                   ailo_error *error);
ailo_status
ailo_mnn_cv_rect_intersects_const_rect_const(const ailo_mnn_cv_rect *self,
                                             const ailo_mnn_cv_rect *r,
                                             ailo_bool *out, ailo_error *error);
ailo_status ailo_mnn_cv_rect_intersects_float_float_float_float_const(
    const ailo_mnn_cv_rect *self, float left, float top, float right,
    float bottom, ailo_bool *out, ailo_error *error);
ailo_status ailo_mnn_cv_rect_is_empty(const ailo_mnn_cv_rect *self,
                                      ailo_bool *out, ailo_error *error);
ailo_status ailo_mnn_cv_rect_is_sorted(const ailo_mnn_cv_rect *self,
                                       ailo_bool *out, ailo_error *error);
ailo_status ailo_mnn_cv_rect_iset(ailo_mnn_cv_rect *self, int left, int top,
                                  int right, int bottom, ailo_error *error);
ailo_status ailo_mnn_cv_rect_iset_wh(ailo_mnn_cv_rect *self, int width,
                                     int height, ailo_error *error);
ailo_status ailo_mnn_cv_rect_join_non_empty_arg(ailo_mnn_cv_rect *self,
                                                const ailo_mnn_cv_rect *r,
                                                ailo_error *error);
ailo_status ailo_mnn_cv_rect_join_possibly_empty_rect(ailo_mnn_cv_rect *self,
                                                      const ailo_mnn_cv_rect *r,
                                                      ailo_error *error);
ailo_status ailo_mnn_cv_rect_left(const ailo_mnn_cv_rect *self, float *out,
                                  ailo_error *error);
ailo_status ailo_mnn_cv_rect_make_inset(const ailo_mnn_cv_rect *self, float dx,
                                        float dy, ailo_mnn_cv_rect **out,
                                        ailo_error *error);
ailo_status ailo_mnn_cv_rect_make_offset(const ailo_mnn_cv_rect *self, float dx,
                                         float dy, ailo_mnn_cv_rect **out,
                                         ailo_error *error);
ailo_status ailo_mnn_cv_rect_make_outset(const ailo_mnn_cv_rect *self, float dx,
                                         float dy, ailo_mnn_cv_rect **out,
                                         ailo_error *error);
ailo_status ailo_mnn_cv_rect_make_sorted(const ailo_mnn_cv_rect *self,
                                         ailo_mnn_cv_rect **out,
                                         ailo_error *error);
ailo_status ailo_mnn_cv_rect_offset(ailo_mnn_cv_rect *self, float dx, float dy,
                                    ailo_error *error);
ailo_status ailo_mnn_cv_rect_offset_to(ailo_mnn_cv_rect *self, float new_x,
                                       float new_y, ailo_error *error);
ailo_status ailo_mnn_cv_rect_outset(ailo_mnn_cv_rect *self, float dx, float dy,
                                    ailo_error *error);
ailo_status ailo_mnn_cv_rect_right(const ailo_mnn_cv_rect *self, float *out,
                                   ailo_error *error);
ailo_status ailo_mnn_cv_rect_set(ailo_mnn_cv_rect *self, float left, float top,
                                 float right, float bottom, ailo_error *error);
ailo_status ailo_mnn_cv_rect_set_empty(ailo_mnn_cv_rect *self,
                                       ailo_error *error);
ailo_status ailo_mnn_cv_rect_set_ltrb(ailo_mnn_cv_rect *self, float left,
                                      float top, float right, float bottom,
                                      ailo_error *error);
ailo_status ailo_mnn_cv_rect_set_wh(ailo_mnn_cv_rect *self, float width,
                                    float height, ailo_error *error);
ailo_status ailo_mnn_cv_rect_set_xywh(ailo_mnn_cv_rect *self, float x, float y,
                                      float width, float height,
                                      ailo_error *error);
ailo_status ailo_mnn_cv_rect_sort(ailo_mnn_cv_rect *self, ailo_error *error);
ailo_status ailo_mnn_cv_rect_top(const ailo_mnn_cv_rect *self, float *out,
                                 ailo_error *error);
ailo_status ailo_mnn_cv_rect_width(const ailo_mnn_cv_rect *self, float *out,
                                   ailo_error *error);
ailo_status ailo_mnn_cv_rect_x(const ailo_mnn_cv_rect *self, float *out,
                               ailo_error *error);
ailo_status ailo_mnn_cv_rect_y(const ailo_mnn_cv_rect *self, float *out,
                               ailo_error *error);
ailo_status ailo_mnn_express_executor_activation_free(
    ailo_mnn_express_executor_activation *self, ailo_error *error);
ailo_status ailo_mnn_express_executor_runtime_manager_apply_meta_to_runtime(
    const ailo_mnn_express_executor_runtime_manager *self, ailo_error *error);
ailo_status
ailo_mnn_express_executor_runtime_manager_create_runtime_manager_const_schedule_config(
    const ailo_mnn_schedule_config *config,
    ailo_mnn_express_executor_runtime_manager **out, ailo_error *error);
ailo_status
ailo_mnn_express_executor_runtime_manager_create_runtime_manager_std_vector_schedule_config(
    ailo_mnn_vector_schedule_config *configs,
    ailo_mnn_express_executor_runtime_manager **out, ailo_error *error);
ailo_status ailo_mnn_express_executor_runtime_manager_destroy(
    ailo_mnn_express_executor_runtime_manager *rtmgr, ailo_error *error);
ailo_status ailo_mnn_express_executor_runtime_manager_get_bn_config(
    ailo_mnn_express_executor_runtime_manager *self,
    ailo_mnn_backend_config **out, ailo_error *error);
ailo_status ailo_mnn_express_executor_runtime_manager_get_device_info(
    const ailo_mnn_string *device_key, ailo_mnn_mnn_forward_type type,
    ailo_mnn_string *device_value, ailo_bool *out, ailo_error *error);
ailo_status ailo_mnn_express_executor_runtime_manager_get_info(
    ailo_mnn_express_executor_runtime_manager *self,
    ailo_mnn_interpreter_session_info_code code, void *ptr, ailo_bool *out,
    ailo_error *error);
ailo_status ailo_mnn_express_executor_runtime_manager_get_inside(
    const ailo_mnn_express_executor_runtime_manager *self,
    const ailo_mnn_express_runtime_attr **out, ailo_error *error);
ailo_status ailo_mnn_express_executor_runtime_manager_is_backend_support(
    ailo_mnn_express_executor_runtime_manager *self,
    const ailo_mnn_vector_mnn_forward_type *type,
    ailo_mnn_vector_ailo_bool **out, ailo_error *error);
ailo_status ailo_mnn_express_executor_runtime_manager_set_cache(
    ailo_mnn_express_executor_runtime_manager *self,
    const ailo_mnn_string *cache_name, ailo_error *error);
ailo_status ailo_mnn_express_executor_runtime_manager_set_external_file(
    ailo_mnn_express_executor_runtime_manager *self,
    const ailo_mnn_string *file_name, ailo_error *error);
ailo_status ailo_mnn_express_executor_runtime_manager_set_external_path(
    ailo_mnn_express_executor_runtime_manager *self,
    const ailo_mnn_string *path, int type, ailo_error *error);
ailo_status
ailo_mnn_express_executor_runtime_manager_set_hint_interpreter_hint_mode_int_size_t(
    ailo_mnn_express_executor_runtime_manager *self,
    ailo_mnn_interpreter_hint_mode mode, int *value, size_t size,
    ailo_error *error);
ailo_status
ailo_mnn_express_executor_runtime_manager_set_hint_interpreter_hint_mode_int(
    ailo_mnn_express_executor_runtime_manager *self,
    ailo_mnn_interpreter_hint_mode mode, int value, ailo_error *error);
ailo_status ailo_mnn_express_executor_runtime_manager_set_hint_ptr(
    ailo_mnn_express_executor_runtime_manager *self,
    ailo_mnn_interpreter_hint_mode mode, void *value, ailo_error *error);
ailo_status ailo_mnn_express_executor_runtime_manager_set_mode(
    ailo_mnn_express_executor_runtime_manager *self,
    ailo_mnn_interpreter_session_mode mode, ailo_error *error);
ailo_status ailo_mnn_express_executor_runtime_manager_update_cache(
    ailo_mnn_express_executor_runtime_manager *self, ailo_error *error);
ailo_status ailo_mnn_express_executor_runtime_manager_free(
    ailo_mnn_express_executor_runtime_manager *self, ailo_error *error);
ailo_status ailo_mnn_express_executor_activte(
    const ailo_mnn_express_executor *self,
    ailo_mnn_shared_ptr_express_executor_activation **out, ailo_error *error);
ailo_status ailo_mnn_express_executor_compute_info(
    ailo_mnn_express_executor *self, ailo_mnn_express_expr *expr,
    ailo_mnn_error_code *out, ailo_error *error);
ailo_status
ailo_mnn_express_executor_dump_profile(ailo_mnn_express_executor *self,
                                       ailo_error *error);
ailo_status ailo_mnn_express_executor_find_sub_graph(
    ailo_mnn_express_executor *self, const ailo_mnn_string *submodule_name,
    ailo_mnn_shared_ptr_express_executor_sub_graph **out, ailo_error *error);
ailo_status ailo_mnn_express_executor_gc(ailo_mnn_express_executor *self,
                                         ailo_mnn_express_executor_gc_flag flag,
                                         ailo_error *error);
ailo_status
ailo_mnn_express_executor_get_attr(const ailo_mnn_express_executor *self,
                                   ailo_mnn_express_executor_attr **out,
                                   ailo_error *error);
ailo_status ailo_mnn_express_executor_get_compute_info(
    const ailo_mnn_shared_ptr_express_expr *expr,
    ailo_mnn_interpreter_session_info_code code, void *ptr, ailo_bool *out,
    ailo_error *error);
ailo_status ailo_mnn_express_executor_get_current_runtime_status(
    ailo_mnn_express_executor *self, ailo_mnn_runtime_status status_enum,
    int *out, ailo_error *error);
ailo_status ailo_mnn_express_executor_get_debug_tools(
    const ailo_mnn_express_executor *self,
    const ailo_mnn_express_executor_debug_tools **out, ailo_error *error);
ailo_status ailo_mnn_express_executor_get_global_executor(
    ailo_mnn_shared_ptr_express_executor **out, ailo_error *error);
ailo_status ailo_mnn_express_executor_get_last_gpu_time_ms(
    const ailo_mnn_express_executor *self, float *out, ailo_error *error);
ailo_status
ailo_mnn_express_executor_get_lazy_mode(const ailo_mnn_express_executor *self,
                                        ailo_u32 *out, ailo_error *error);
ailo_status ailo_mnn_express_executor_get_requirement(
    const ailo_mnn_express_executor *self, ailo_mnn_express_expr *expr,
    ailo_mnn_express_executor_requirement **out, ailo_error *error);
ailo_status ailo_mnn_express_executor_get_runtime(
    ailo_mnn_pair_map_mnn_forward_type_shared_ptr_runtime_shared_ptr_runtime *
        *out,
    ailo_error *error);
ailo_status ailo_mnn_express_executor_make_cache(
    ailo_mnn_express_executor *self,
    const ailo_mnn_vector_shared_ptr_express_expr *expr, ailo_bool force_cpu,
    ailo_error *error);
ailo_status ailo_mnn_express_executor_new_executor(
    ailo_mnn_mnn_forward_type type, const ailo_mnn_backend_config *config,
    int number_thread, ailo_mnn_shared_ptr_express_executor **out,
    ailo_error *error);
ailo_status ailo_mnn_express_executor_register_sub_graph(
    ailo_mnn_express_executor *self, const ailo_mnn_string *submodule_name,
    const ailo_mnn_vector_express_varp *outputs,
    const ailo_mnn_vector_express_varp *inputs, ailo_bool *out,
    ailo_error *error);
ailo_status
ailo_mnn_express_executor_reset_profile(ailo_mnn_express_executor *self,
                                        ailo_error *error);
ailo_status ailo_mnn_express_executor_set_call_back(
    ailo_mnn_express_executor *self, ailo_mnn_tensor_callback_op_info *before,
    ailo_mnn_tensor_callback_op_info *after, ailo_error *error);
ailo_status ailo_mnn_express_executor_set_global_executor_config(
    ailo_mnn_express_executor *self, ailo_mnn_mnn_forward_type type,
    const ailo_mnn_backend_config *config, int number_thread,
    ailo_error *error);
ailo_status ailo_mnn_express_executor_set_lazy_compute_mode(
    ailo_mnn_express_executor *self, ailo_u32 mode, ailo_error *error);
ailo_status ailo_mnn_express_executor_subgraph(
    ailo_mnn_express_executor *self,
    ailo_mnn_map_string_shared_ptr_express_executor_sub_graph **out,
    ailo_error *error);
ailo_status ailo_mnn_express_executor_free(ailo_mnn_express_executor *self,
                                           ailo_error *error);
ailo_status ailo_mnn_express_executor_scope_current(
    const ailo_mnn_shared_ptr_express_executor **out, ailo_error *error);
ailo_status ailo_mnn_express_executor_scope_new_const_std_shared_ptr_executor(
    const ailo_mnn_shared_ptr_express_executor *current,
    ailo_mnn_express_executor_scope **out, ailo_error *error);
ailo_status
ailo_mnn_express_executor_scope_new_const_std_string_const_std_shared_ptr_executor(
    const ailo_mnn_string *scope_name,
    const ailo_mnn_shared_ptr_express_executor *current,
    ailo_mnn_express_executor_scope **out, ailo_error *error);
ailo_status
ailo_mnn_express_executor_scope_free(ailo_mnn_express_executor_scope *self,
                                     ailo_error *error);
ailo_status
ailo_mnn_express_expr_create_tensor_bool(ailo_mnn_tensor *tensor, ailo_bool own,
                                         ailo_mnn_shared_ptr_express_expr **out,
                                         ailo_error *error);
ailo_status
ailo_mnn_express_expr_create_variable_info_const_void_varp_input_type_memory_type(
    ailo_mnn_express_variable_info *info, const void *ptr,
    ailo_mnn_express_varp_input_type type,
    ailo_mnn_express_expr_memory_type copy,
    ailo_mnn_shared_ptr_express_expr **out, ailo_error *error);
ailo_status ailo_mnn_express_expr_create_const_op_t_std_vector_varp_int(
    const ailo_mnn_op_t *op, const ailo_mnn_vector_express_varp *inputs,
    int output_size, ailo_mnn_shared_ptr_express_expr **out, ailo_error *error);
ailo_status
ailo_mnn_express_expr_create_std_shared_ptr_buffer_storage_std_vector_varp_int(
    const ailo_mnn_shared_ptr_buffer_storage *extra,
    ailo_mnn_vector_express_varp *inputs, int output_size,
    ailo_mnn_shared_ptr_express_expr **out, ailo_error *error);
ailo_status
ailo_mnn_express_expr_extra(const ailo_mnn_express_expr *self,
                            ailo_mnn_shared_ptr_buffer_storage **out,
                            ailo_error *error);
ailo_status ailo_mnn_express_expr_get(const ailo_mnn_express_expr *self,
                                      const ailo_mnn_op **out,
                                      ailo_error *error);
ailo_status
ailo_mnn_express_expr_input_type(const ailo_mnn_express_expr *self,
                                 ailo_mnn_express_varp_input_type *out,
                                 ailo_error *error);
ailo_status
ailo_mnn_express_expr_inputs(const ailo_mnn_express_expr *self,
                             const ailo_mnn_vector_express_varp **out,
                             ailo_error *error);
ailo_status
ailo_mnn_express_expr_inside_view(const ailo_mnn_express_expr *self,
                                  ailo_mnn_shared_ptr_express_expr_inside **out,
                                  ailo_error *error);
ailo_status ailo_mnn_express_expr_name(const ailo_mnn_express_expr *self,
                                       const ailo_mnn_string **out,
                                       ailo_error *error);
ailo_status
ailo_mnn_express_expr_output_info(const ailo_mnn_express_expr *self, int index,
                                  ailo_mnn_express_variable_info **out,
                                  ailo_error *error);
ailo_status ailo_mnn_express_expr_output_name(ailo_mnn_express_expr *self,
                                              int index,
                                              const ailo_mnn_string **out,
                                              ailo_error *error);
ailo_status ailo_mnn_express_expr_output_size(const ailo_mnn_express_expr *self,
                                              int *out, ailo_error *error);
ailo_status
ailo_mnn_express_expr_outputs(const ailo_mnn_express_expr *self,
                              const ailo_mnn_vector_weak_ptr_express_expr **out,
                              ailo_error *error);
ailo_status
ailo_mnn_express_expr_replace(const ailo_mnn_shared_ptr_express_expr *old_expr,
                              const ailo_mnn_shared_ptr_express_expr *new_expr,
                              ailo_error *error);
ailo_status ailo_mnn_express_expr_require_info(ailo_mnn_express_expr *self,
                                               ailo_bool *out,
                                               ailo_error *error);
ailo_status ailo_mnn_express_expr_set_info_dirty(ailo_mnn_express_expr *self,
                                                 ailo_bool *out,
                                                 ailo_error *error);
ailo_status ailo_mnn_express_expr_set_name(ailo_mnn_express_expr *self,
                                           const ailo_mnn_string *name,
                                           ailo_error *error);
ailo_status ailo_mnn_express_expr_set_visited(ailo_mnn_express_expr *self,
                                              ailo_bool visited,
                                              ailo_error *error);
ailo_status ailo_mnn_express_expr_valid(const ailo_mnn_express_expr *self,
                                        ailo_bool *out, ailo_error *error);
ailo_status
ailo_mnn_express_expr_visit(const ailo_mnn_shared_ptr_express_expr *expr,
                            const ailo_mnn_expr_callback *before,
                            const ailo_mnn_expr_callback *after,
                            ailo_error *error);
ailo_status
ailo_mnn_express_expr_visit_outputs(ailo_mnn_express_expr *self,
                                    const ailo_mnn_expr_callback_index *visit,
                                    ailo_error *error);
ailo_status ailo_mnn_express_expr_visited(const ailo_mnn_express_expr *self,
                                          ailo_bool *out, ailo_error *error);
ailo_status ailo_mnn_express_expr_free(ailo_mnn_express_expr *self,
                                       ailo_error *error);
ailo_status
ailo_mnn_express_module_add_parameter(ailo_mnn_express_module *self,
                                      const ailo_mnn_express_varp *parameter,
                                      int *out, ailo_error *error);
ailo_status ailo_mnn_express_module_clear_cache(ailo_mnn_express_module *self,
                                                ailo_error *error);
ailo_status ailo_mnn_express_module_clone_clone_context_const(
    const ailo_mnn_express_module *self,
    ailo_mnn_express_module_clone_context *ctx, ailo_mnn_express_module **out,
    ailo_error *error);
ailo_status ailo_mnn_express_module_clone_const_module_const_bool(
    const ailo_mnn_express_module *module, ailo_bool share_params,
    ailo_mnn_express_module **out, ailo_error *error);
ailo_status ailo_mnn_express_module_create_empty(
    const ailo_mnn_vector_express_varp *parameters,
    ailo_mnn_express_module **out, ailo_error *error);
ailo_status ailo_mnn_express_module_destroy(ailo_mnn_express_module *m,
                                            ailo_error *error);
ailo_status ailo_mnn_express_module_extract(
    const ailo_mnn_vector_express_varp *inputs,
    const ailo_mnn_vector_express_varp *outputs, ailo_bool fortrain,
    const ailo_mnn_map_string_express_sub_graph *sub_graph,
    ailo_mnn_express_module **out, ailo_error *error);
ailo_status ailo_mnn_express_module_forward(ailo_mnn_express_module *self,
                                            const ailo_mnn_express_varp *input,
                                            ailo_mnn_express_varp **out,
                                            ailo_error *error);
ailo_status ailo_mnn_express_module_get_children(
    const ailo_mnn_express_module *self,
    ailo_mnn_vector_shared_ptr_express_module **out, ailo_error *error);
ailo_status
ailo_mnn_express_module_get_info(const ailo_mnn_express_module *self,
                                 const ailo_mnn_express_module_info **out,
                                 ailo_error *error);
ailo_status
ailo_mnn_express_module_get_is_training(ailo_mnn_express_module *self,
                                        ailo_bool *out, ailo_error *error);
ailo_status
ailo_mnn_express_module_load_const_std_vector_std_string_const_std_vector_std_string_const_char_const_config(
    const ailo_mnn_vector_string *inputs, const ailo_mnn_vector_string *outputs,
    const char *file_name, const ailo_mnn_express_module_config *config,
    ailo_mnn_express_module **out, ailo_error *error);
ailo_status
ailo_mnn_express_module_load_const_std_vector_std_string_const_std_vector_std_string_const_char_const_std_shared_ptr_mnn_express_executor_runtime_manager_const_config(
    const ailo_mnn_vector_string *inputs, const ailo_mnn_vector_string *outputs,
    const char *file_name,
    const ailo_mnn_shared_ptr_express_executor_runtime_manager *rt_mgr,
    const ailo_mnn_express_module_config *config, ailo_mnn_express_module **out,
    ailo_error *error);
ailo_status
ailo_mnn_express_module_load_const_std_vector_std_string_const_std_vector_std_string_const_uint8_t_size_t_const_config(
    const ailo_mnn_vector_string *inputs, const ailo_mnn_vector_string *outputs,
    const unsigned char *buffer, size_t length,
    const ailo_mnn_express_module_config *config, ailo_mnn_express_module **out,
    ailo_error *error);
ailo_status
ailo_mnn_express_module_load_const_std_vector_std_string_const_std_vector_std_string_const_uint8_t_size_t_const_std_shared_ptr_mnn_express_executor_runtime_manager_const_config(
    const ailo_mnn_vector_string *inputs, const ailo_mnn_vector_string *outputs,
    const unsigned char *buffer, size_t length,
    const ailo_mnn_shared_ptr_express_executor_runtime_manager *rt_mgr,
    const ailo_mnn_express_module_config *config, ailo_mnn_express_module **out,
    ailo_error *error);
ailo_status ailo_mnn_express_module_load_parameters(
    ailo_mnn_express_module *self,
    const ailo_mnn_vector_express_varp *parameters, ailo_bool *out,
    ailo_error *error);
ailo_status ailo_mnn_express_module_name(const ailo_mnn_express_module *self,
                                         const ailo_mnn_string **out,
                                         ailo_error *error);
ailo_status ailo_mnn_express_module_on_forward(
    ailo_mnn_express_module *self, const ailo_mnn_vector_express_varp *inputs,
    ailo_mnn_vector_express_varp **out, ailo_error *error);
ailo_status
ailo_mnn_express_module_parameters(const ailo_mnn_express_module *self,
                                   ailo_mnn_vector_express_varp **out,
                                   ailo_error *error);
ailo_status ailo_mnn_express_module_register_model(
    ailo_mnn_express_module *self,
    const ailo_mnn_vector_shared_ptr_express_module *children,
    ailo_error *error);
ailo_status ailo_mnn_express_module_set_is_training(
    ailo_mnn_express_module *self, ailo_bool is_training, ailo_error *error);
ailo_status ailo_mnn_express_module_set_name(ailo_mnn_express_module *self,
                                             const ailo_mnn_string *name,
                                             ailo_error *error);
ailo_status
ailo_mnn_express_module_set_parameter(ailo_mnn_express_module *self,
                                      const ailo_mnn_express_varp *parameter,
                                      int index, ailo_error *error);
ailo_status ailo_mnn_express_module_set_type(ailo_mnn_express_module *self,
                                             const ailo_mnn_string *type,
                                             ailo_error *error);
ailo_status ailo_mnn_express_module_trace_or_optimize(
    ailo_mnn_express_module *self, ailo_mnn_interpreter_session_mode stage,
    int *out, ailo_error *error);
ailo_status ailo_mnn_express_module_type(const ailo_mnn_express_module *self,
                                         const ailo_mnn_string **out,
                                         ailo_error *error);
ailo_status ailo_mnn_express_module_free(ailo_mnn_express_module *self,
                                         ailo_error *error);
ailo_status ailo_mnn_express_optimizer_parameters_new(
    int n, ailo_mnn_express_optimizer_parameters **out, ailo_error *error);
ailo_status ailo_mnn_express_optimizer_parameters_get(
    const ailo_mnn_express_optimizer_parameters *self, float **out,
    ailo_error *error);
ailo_status ailo_mnn_express_optimizer_parameters_size(
    const ailo_mnn_express_optimizer_parameters *self, int *out,
    ailo_error *error);
ailo_status ailo_mnn_express_optimizer_parameters_free(
    ailo_mnn_express_optimizer_parameters *self, ailo_error *error);
ailo_status ailo_mnn_express_optimizer_create(
    const ailo_mnn_express_optimizer_config *config,
    ailo_mnn_shared_ptr_express_optimizer **out, ailo_error *error);
ailo_status ailo_mnn_express_optimizer_on_execute(
    ailo_mnn_express_optimizer *self,
    const ailo_mnn_vector_express_varp *outputs,
    const ailo_mnn_shared_ptr_express_optimizer_parameters *parameters,
    ailo_bool *out, ailo_error *error);
ailo_status ailo_mnn_express_optimizer_on_get_parameters(
    ailo_mnn_express_optimizer *self,
    const ailo_mnn_vector_express_varp *outputs,
    ailo_mnn_shared_ptr_express_optimizer_parameters **out, ailo_error *error);
ailo_status ailo_mnn_express_optimizer_on_measure(
    ailo_mnn_express_optimizer *self,
    const ailo_mnn_vector_express_varp *outputs,
    const ailo_mnn_shared_ptr_express_optimizer_parameters *parameters,
    ailo_mnn_express_optimizer_cost **out, ailo_error *error);
ailo_status ailo_mnn_express_optimizer_free(ailo_mnn_express_optimizer *self,
                                            ailo_error *error);
ailo_status ailo_mnn_express_scope_content(const ailo_mnn_express_scope *self,
                                           void **out, ailo_error *error);
ailo_status ailo_mnn_express_scope_current(
    const ailo_mnn_express_scope *self,
    const ailo_mnn_express_scope_scoped_content **out, ailo_error *error);
ailo_status ailo_mnn_express_scope_enter_scope_const_scoped_content(
    ailo_mnn_express_scope *self,
    const ailo_mnn_express_scope_scoped_content *current, ailo_error *error);
ailo_status
ailo_mnn_express_scope_enter_scope_const_t(ailo_mnn_express_scope *self,
                                           void *current, ailo_error *error);
ailo_status ailo_mnn_express_scope_enter_scope_const_std_string_const_t(
    ailo_mnn_express_scope *self, const ailo_mnn_string *scope_name,
    void *current, ailo_error *error);
ailo_status ailo_mnn_express_scope_exit_scope(ailo_mnn_express_scope *self,
                                              ailo_error *error);
ailo_status ailo_mnn_express_scope_new(ailo_mnn_express_scope **out,
                                       ailo_error *error);
ailo_status
ailo_mnn_express_scope_scoped_level(const ailo_mnn_express_scope *self,
                                    int *out, ailo_error *error);
ailo_status ailo_mnn_express_scope_free(ailo_mnn_express_scope *self,
                                        ailo_error *error);
ailo_status ailo_mnn_express_varp_new_default(ailo_mnn_express_varp **out,
                                              ailo_error *error);
ailo_status ailo_mnn_express_varp_new_varp(ailo_mnn_express_varp *var,
                                           ailo_mnn_express_varp **out,
                                           ailo_error *error);
ailo_status ailo_mnn_express_varp_new_variable(ailo_mnn_express_variable *c,
                                               ailo_mnn_express_varp **out,
                                               ailo_error *error);
ailo_status
ailo_mnn_express_varp_new_const_varp(const ailo_mnn_express_varp *var,
                                     ailo_mnn_express_varp **out,
                                     ailo_error *error);
ailo_status ailo_mnn_express_varp_new_std_shared_ptr_variable(
    const ailo_mnn_shared_ptr_express_variable *c, ailo_mnn_express_varp **out,
    ailo_error *error);
ailo_status ailo_mnn_express_varp_fix(const ailo_mnn_express_varp *self,
                                      ailo_mnn_express_varp_input_type type,
                                      ailo_bool *out, ailo_error *error);
ailo_status ailo_mnn_express_varp_get(const ailo_mnn_express_varp *self,
                                      ailo_mnn_express_variable **out,
                                      ailo_error *error);
ailo_status ailo_mnn_express_varp_mean(const ailo_mnn_express_varp *self,
                                       const ailo_mnn_vector_int *dims,
                                       ailo_mnn_express_varp **out,
                                       ailo_error *error);
ailo_status ailo_mnn_express_varp_multiply(const ailo_mnn_express_varp *self,
                                           const ailo_mnn_express_varp *var,
                                           ailo_mnn_express_varp **out,
                                           ailo_error *error);
ailo_status ailo_mnn_express_varp_add(const ailo_mnn_express_varp *self,
                                      const ailo_mnn_express_varp *var,
                                      ailo_mnn_express_varp **out,
                                      ailo_error *error);
ailo_status ailo_mnn_express_varp_subtract(const ailo_mnn_express_varp *self,
                                           const ailo_mnn_express_varp *var,
                                           ailo_mnn_express_varp **out,
                                           ailo_error *error);
ailo_status ailo_mnn_express_varp_pointer(const ailo_mnn_express_varp *self,
                                          ailo_mnn_express_variable **out,
                                          ailo_error *error);
ailo_status ailo_mnn_express_varp_divide(const ailo_mnn_express_varp *self,
                                         const ailo_mnn_express_varp *var,
                                         ailo_mnn_express_varp **out,
                                         ailo_error *error);
ailo_status ailo_mnn_express_varp_less(const ailo_mnn_express_varp *self,
                                       const ailo_mnn_express_varp *var,
                                       ailo_bool *out, ailo_error *error);
ailo_status ailo_mnn_express_varp_less_equal(const ailo_mnn_express_varp *self,
                                             const ailo_mnn_express_varp *var,
                                             ailo_bool *out, ailo_error *error);
ailo_status ailo_mnn_express_varp_assign_variable(
    ailo_mnn_express_varp *self, ailo_mnn_express_variable *var,
    ailo_mnn_express_varp **out, ailo_error *error);
ailo_status ailo_mnn_express_varp_assign_const_varp(
    ailo_mnn_express_varp *self, const ailo_mnn_express_varp *var,
    ailo_mnn_express_varp **out, ailo_error *error);
ailo_status ailo_mnn_express_varp_equal(const ailo_mnn_express_varp *self,
                                        const ailo_mnn_express_varp *var,
                                        ailo_bool *out, ailo_error *error);
ailo_status
ailo_mnn_express_varp_set_order(ailo_mnn_express_varp *self,
                                ailo_mnn_express_dimensionformat format,
                                ailo_error *error);
ailo_status ailo_mnn_express_varp_sum(const ailo_mnn_express_varp *self,
                                      const ailo_mnn_vector_int *dims,
                                      ailo_mnn_express_varp **out,
                                      ailo_error *error);
ailo_status ailo_mnn_express_varp_free(ailo_mnn_express_varp *self,
                                       ailo_error *error);
ailo_status
ailo_mnn_express_variable_info_sync_size(ailo_mnn_express_variable_info *self,
                                         ailo_error *error);
ailo_status
ailo_mnn_express_variable_compute(const ailo_mnn_vector_express_varp *vars,
                                  ailo_bool force_cpu, ailo_error *error);
ailo_status
ailo_mnn_express_variable_copy_to_device_ptr(ailo_mnn_express_variable *self,
                                             void *device_ptr, int memory_type,
                                             ailo_bool *out, ailo_error *error);
ailo_status
ailo_mnn_express_variable_create(const ailo_mnn_shared_ptr_express_expr *expr,
                                 int index, ailo_mnn_express_varp **out,
                                 ailo_error *error);
ailo_status
ailo_mnn_express_variable_expr(const ailo_mnn_express_variable *self,
                               ailo_mnn_pair_shared_ptr_express_expr_int **out,
                               ailo_error *error);
ailo_status ailo_mnn_express_variable_get_execute_order(
    const ailo_mnn_vector_express_varp *output,
    ailo_mnn_vector_shared_ptr_express_expr **out, ailo_error *error);
ailo_status
ailo_mnn_express_variable_get_info(ailo_mnn_express_variable *self,
                                   const ailo_mnn_express_variable_info **out,
                                   ailo_error *error);
ailo_status ailo_mnn_express_variable_get_input_and_output(
    const ailo_mnn_map_string_express_varp *all_variable,
    ailo_mnn_pair_map_string_express_varp_map_string_express_varp **out,
    ailo_error *error);
ailo_status
ailo_mnn_express_variable_get_tensor(const ailo_mnn_express_variable *self,
                                     const ailo_mnn_tensor **out,
                                     ailo_error *error);
ailo_status ailo_mnn_express_variable_input(ailo_mnn_express_variable *self,
                                            const ailo_mnn_express_varp *src,
                                            ailo_bool *out, ailo_error *error);
ailo_status
ailo_mnn_express_variable_link_number(const ailo_mnn_express_variable *self,
                                      size_t *out, ailo_error *error);
ailo_status
ailo_mnn_express_variable_load_const_char(const char *file_name,
                                          ailo_mnn_vector_express_varp **out,
                                          ailo_error *error);
ailo_status ailo_mnn_express_variable_load_const_uint8_t_size_t(
    const unsigned char *buffer, size_t length,
    ailo_mnn_vector_express_varp **out, ailo_error *error);
ailo_status ailo_mnn_express_variable_load_map_const_char(
    const char *file_name, ailo_mnn_map_string_express_varp **out,
    ailo_error *error);
ailo_status ailo_mnn_express_variable_load_map_const_uint8_t_size_t(
    const unsigned char *buffer, size_t length,
    ailo_mnn_map_string_express_varp **out, ailo_error *error);
ailo_status ailo_mnn_express_variable_map_to_sequence(
    const ailo_mnn_map_string_express_varp *source,
    ailo_mnn_vector_express_varp **out, ailo_error *error);
ailo_status
ailo_mnn_express_variable_name(const ailo_mnn_express_variable *self,
                               const ailo_mnn_string **out, ailo_error *error);
ailo_status ailo_mnn_express_variable_prepare_compute(
    const ailo_mnn_vector_express_varp *vars, ailo_bool force_cpu,
    ailo_error *error);
ailo_status ailo_mnn_express_variable_read_map(ailo_mnn_express_variable *self,
                                               const void **out,
                                               ailo_error *error);
ailo_status ailo_mnn_express_variable_replace(const ailo_mnn_express_varp *dst,
                                              const ailo_mnn_express_varp *src,
                                              ailo_error *error);
ailo_status ailo_mnn_express_variable_resize(ailo_mnn_express_variable *self,
                                             const ailo_mnn_vector_int *dims,
                                             ailo_bool *out, ailo_error *error);
ailo_status ailo_mnn_express_variable_save_const_std_vector_varp(
    const ailo_mnn_vector_express_varp *vars, ailo_mnn_vector_signed_char **out,
    ailo_error *error);
ailo_status ailo_mnn_express_variable_save_const_std_vector_varp_net_t(
    const ailo_mnn_vector_express_varp *vars, ailo_mnn_net_t *dest,
    ailo_error *error);
ailo_status ailo_mnn_express_variable_save_const_std_vector_varp_const_char(
    const ailo_mnn_vector_express_varp *vars, const char *file_name,
    ailo_error *error);
ailo_status ailo_mnn_express_variable_set_device_ptr(
    ailo_mnn_express_variable *self, const void *device_ptr, int memory_type,
    ailo_bool *out, ailo_error *error);
ailo_status
ailo_mnn_express_variable_set_expr(ailo_mnn_express_variable *self,
                                   const ailo_mnn_shared_ptr_express_expr *expr,
                                   int index, ailo_error *error);
ailo_status ailo_mnn_express_variable_set_name(ailo_mnn_express_variable *self,
                                               const ailo_mnn_string *name,
                                               ailo_error *error);
ailo_status ailo_mnn_express_variable_to_exprs(
    const ailo_mnn_express_variable *self,
    const ailo_mnn_vector_weak_ptr_express_expr **out, ailo_error *error);
ailo_status ailo_mnn_express_variable_un_map(ailo_mnn_express_variable *self,
                                             ailo_error *error);
ailo_status ailo_mnn_express_variable_write_map(ailo_mnn_express_variable *self,
                                                void **out, ailo_error *error);
ailo_status
ailo_mnn_express_variable_write_scale_map(ailo_mnn_express_variable *self,
                                          float scale_value, float zero_point,
                                          ailo_error *error);
ailo_status ailo_mnn_express_abs(const ailo_mnn_express_varp *x,
                                 ailo_mnn_express_varp **out,
                                 ailo_error *error);
ailo_status ailo_mnn_express_acos(const ailo_mnn_express_varp *x,
                                  ailo_mnn_express_varp **out,
                                  ailo_error *error);
ailo_status ailo_mnn_express_acosh(const ailo_mnn_express_varp *x,
                                   ailo_mnn_express_varp **out,
                                   ailo_error *error);
ailo_status ailo_mnn_express_add(const ailo_mnn_express_varp *x,
                                 const ailo_mnn_express_varp *y,
                                 ailo_mnn_express_varp **out,
                                 ailo_error *error);
ailo_status ailo_mnn_express_arg_max(const ailo_mnn_express_varp *input,
                                     int axis, ailo_mnn_express_varp **out,
                                     ailo_error *error);
ailo_status ailo_mnn_express_arg_min(const ailo_mnn_express_varp *input,
                                     int axis, ailo_mnn_express_varp **out,
                                     ailo_error *error);
ailo_status ailo_mnn_express_asin(const ailo_mnn_express_varp *x,
                                  ailo_mnn_express_varp **out,
                                  ailo_error *error);
ailo_status ailo_mnn_express_asinh(const ailo_mnn_express_varp *x,
                                   ailo_mnn_express_varp **out,
                                   ailo_error *error);
ailo_status ailo_mnn_express_atan(const ailo_mnn_express_varp *x,
                                  ailo_mnn_express_varp **out,
                                  ailo_error *error);
ailo_status ailo_mnn_express_atan2(const ailo_mnn_express_varp *x,
                                   const ailo_mnn_express_varp *y,
                                   ailo_mnn_express_varp **out,
                                   ailo_error *error);
ailo_status ailo_mnn_express_atanh(const ailo_mnn_express_varp *x,
                                   ailo_mnn_express_varp **out,
                                   ailo_error *error);
ailo_status ailo_mnn_express_ave_pool(const ailo_mnn_express_varp *x,
                                      const ailo_mnn_vector_int *kernel,
                                      const ailo_mnn_vector_int *stride,
                                      ailo_mnn_express_padding_mode pad,
                                      const ailo_mnn_vector_int *pads,
                                      ailo_mnn_express_varp **out,
                                      ailo_error *error);
ailo_status ailo_mnn_express_batch_mat_mul(const ailo_mnn_express_varp *x,
                                           const ailo_mnn_express_varp *y,
                                           ailo_bool adj_x, ailo_bool adj_y,
                                           ailo_mnn_express_varp **out,
                                           ailo_error *error);
ailo_status
ailo_mnn_express_batch_to_space_nd(const ailo_mnn_express_varp *input,
                                   const ailo_mnn_express_varp *block_shape,
                                   const ailo_mnn_express_varp *crops,
                                   ailo_mnn_express_varp **out,
                                   ailo_error *error);
ailo_status ailo_mnn_express_bias_add(const ailo_mnn_express_varp *value,
                                      const ailo_mnn_express_varp *bias,
                                      ailo_mnn_express_varp **out,
                                      ailo_error *error);
ailo_status ailo_mnn_express_bitwise_and(const ailo_mnn_express_varp *x,
                                         const ailo_mnn_express_varp *y,
                                         ailo_mnn_express_varp **out,
                                         ailo_error *error);
ailo_status ailo_mnn_express_bitwise_or(const ailo_mnn_express_varp *x,
                                        const ailo_mnn_express_varp *y,
                                        ailo_mnn_express_varp **out,
                                        ailo_error *error);
ailo_status ailo_mnn_express_bitwise_xor(const ailo_mnn_express_varp *x,
                                         const ailo_mnn_express_varp *y,
                                         ailo_mnn_express_varp **out,
                                         ailo_error *error);
ailo_status ailo_mnn_express_broadcast_to(const ailo_mnn_express_varp *a,
                                          const ailo_mnn_express_varp *shape,
                                          ailo_mnn_express_varp **out,
                                          ailo_error *error);
ailo_status ailo_mnn_express_cast_varp_halide_type_t(
    const ailo_mnn_express_varp *x, const ailo_mnn_halide_type_t *dtype,
    ailo_mnn_express_varp **out, ailo_error *error);
ailo_status ailo_mnn_express_ceil(const ailo_mnn_express_varp *x,
                                  ailo_mnn_express_varp **out,
                                  ailo_error *error);
ailo_status ailo_mnn_express_change_input_format(
    const ailo_mnn_express_varp *input, ailo_mnn_express_dimensionformat format,
    ailo_mnn_express_varp **out, ailo_error *error);
ailo_status ailo_mnn_express_channel_shuffle(const ailo_mnn_express_varp *x,
                                             int group,
                                             ailo_mnn_express_varp **out,
                                             ailo_error *error);
ailo_status ailo_mnn_express_clone(const ailo_mnn_express_varp *source,
                                   ailo_bool deep_copy,
                                   ailo_mnn_express_varp **out,
                                   ailo_error *error);
ailo_status ailo_mnn_express_col2_im(
    const ailo_mnn_express_varp *x, const ailo_mnn_express_varp *output_shape,
    const ailo_mnn_vector_int *kernel_size, const ailo_mnn_vector_int *dilate,
    const ailo_mnn_vector_int *pads, const ailo_mnn_vector_int *stride,
    ailo_mnn_express_varp **out, ailo_error *error);
ailo_status ailo_mnn_express_concat(const ailo_mnn_vector_express_varp *values,
                                    int axis, ailo_mnn_express_varp **out,
                                    ailo_error *error);
ailo_status
ailo_mnn_express_const_const_void_ints_dimensionformat_halide_type_t(
    const void *ptr, const ailo_mnn_vector_int *shape,
    ailo_mnn_express_dimensionformat format, const ailo_mnn_halide_type_t *type,
    ailo_mnn_express_varp **out, ailo_error *error);
ailo_status ailo_mnn_express_const_float_ints_dimensionformat(
    float value, const ailo_mnn_vector_int *shape,
    ailo_mnn_express_dimensionformat format, ailo_mnn_express_varp **out,
    ailo_error *error);
ailo_status
ailo_mnn_express_conv_varp_varp_varp_padding_mode_ints_ints_int_ints(
    const ailo_mnn_express_varp *weight, const ailo_mnn_express_varp *bias,
    const ailo_mnn_express_varp *x, ailo_mnn_express_padding_mode pad,
    const ailo_mnn_vector_int *stride, const ailo_mnn_vector_int *dilate,
    int group, const ailo_mnn_vector_int *pads, ailo_mnn_express_varp **out,
    ailo_error *error);
ailo_status
ailo_mnn_express_conv_float_float_varp_ints_ints_padding_mode_ints_ints_int(
    float weight, float bias, const ailo_mnn_express_varp *x,
    const ailo_mnn_vector_int *channel, const ailo_mnn_vector_int *kernel_size,
    ailo_mnn_express_padding_mode pad, const ailo_mnn_vector_int *stride,
    const ailo_mnn_vector_int *dilate, int group, ailo_mnn_express_varp **out,
    ailo_error *error);
ailo_status
ailo_mnn_express_conv_std_vector_float_std_vector_float_varp_ints_ints_padding_mode_ints_ints_int_ints_bool_bool(
    ailo_mnn_vector_float *weight, ailo_mnn_vector_float *bias,
    const ailo_mnn_express_varp *x, const ailo_mnn_vector_int *channel,
    const ailo_mnn_vector_int *kernel_size, ailo_mnn_express_padding_mode pad,
    const ailo_mnn_vector_int *stride, const ailo_mnn_vector_int *dilate,
    int group, const ailo_mnn_vector_int *pads, ailo_bool relu, ailo_bool relu6,
    ailo_mnn_express_varp **out, ailo_error *error);
ailo_status
ailo_mnn_express_conv_std_vector_int8_t_std_vector_float_varp_ints_ints_padding_mode_ints_ints_int_ints_bool_bool_int(
    ailo_mnn_vector_signed_char *weight, ailo_mnn_vector_float *bias,
    const ailo_mnn_express_varp *x, const ailo_mnn_vector_int *channel,
    const ailo_mnn_vector_int *kernel_size, ailo_mnn_express_padding_mode pad,
    const ailo_mnn_vector_int *stride, const ailo_mnn_vector_int *dilate,
    int group, const ailo_mnn_vector_int *pads, ailo_bool relu, ailo_bool relu6,
    int nbits, ailo_mnn_express_varp **out, ailo_error *error);
ailo_status
ailo_mnn_express_conv_std_vector_int8_t_std_vector_float_std_vector_float_varp_ints_ints_padding_mode_ints_ints_int_ints_bool_float_float_int8_t_int8_t_int8_t_int8_t_float_bool(
    ailo_mnn_vector_signed_char *weight, ailo_mnn_vector_float *bias,
    ailo_mnn_vector_float *weight_scale, const ailo_mnn_express_varp *x,
    const ailo_mnn_vector_int *channel, const ailo_mnn_vector_int *kernel_size,
    ailo_mnn_express_padding_mode pad, const ailo_mnn_vector_int *stride,
    const ailo_mnn_vector_int *dilate, int group,
    const ailo_mnn_vector_int *pads, ailo_bool relu, float scale_in,
    float scale_out, signed char input_zero_point,
    signed char output_zero_point, signed char min_value, signed char max_value,
    float weight_clamp_value, ailo_bool accumulate_to_int16,
    ailo_mnn_express_varp **out, ailo_error *error);
ailo_status
ailo_mnn_express_conv_std_vector_int8_t_std_vector_int_std_vector_float_varp_ints_ints_padding_mode_ints_ints_int_ints_bool_int(
    ailo_mnn_vector_signed_char *weight, ailo_mnn_vector_int *bias,
    ailo_mnn_vector_float *scale, const ailo_mnn_express_varp *x,
    const ailo_mnn_vector_int *channel, const ailo_mnn_vector_int *kernel_size,
    ailo_mnn_express_padding_mode pad, const ailo_mnn_vector_int *stride,
    const ailo_mnn_vector_int *dilate, int group,
    const ailo_mnn_vector_int *pads, ailo_bool relu, int nbits,
    ailo_mnn_express_varp **out, ailo_error *error);
ailo_status
ailo_mnn_express_conv_std_vector_int8_t_std_vector_int_std_vector_float_varp_ints_ints_padding_mode_ints_ints_int_ints_bool_int8_t_int8_t_int8_t_int8_t_bool(
    ailo_mnn_vector_signed_char *weight, ailo_mnn_vector_int *bias,
    ailo_mnn_vector_float *scale, const ailo_mnn_express_varp *x,
    const ailo_mnn_vector_int *channel, const ailo_mnn_vector_int *kernel_size,
    ailo_mnn_express_padding_mode pad, const ailo_mnn_vector_int *stride,
    const ailo_mnn_vector_int *dilate, int group,
    const ailo_mnn_vector_int *pads, ailo_bool relu,
    signed char input_zero_point, signed char output_zero_point,
    signed char min_value, signed char max_value, ailo_bool accumulate_to_int16,
    ailo_mnn_express_varp **out, ailo_error *error);
ailo_status ailo_mnn_express_convert(const ailo_mnn_express_varp *input,
                                     ailo_mnn_express_dimensionformat format,
                                     ailo_mnn_express_varp **out,
                                     ailo_error *error);
ailo_status ailo_mnn_express_cos(const ailo_mnn_express_varp *x,
                                 ailo_mnn_express_varp **out,
                                 ailo_error *error);
ailo_status ailo_mnn_express_cosh(const ailo_mnn_express_varp *x,
                                  ailo_mnn_express_varp **out,
                                  ailo_error *error);
ailo_status ailo_mnn_express_cosine_similarity(
    const ailo_mnn_express_varp *input0, const ailo_mnn_express_varp *input1,
    const ailo_mnn_express_varp *input_dim, ailo_mnn_express_varp **out,
    ailo_error *error);
ailo_status ailo_mnn_express_crop(const ailo_mnn_express_varp *images,
                                  const ailo_mnn_express_varp *size, int axis,
                                  const ailo_mnn_vector_int *offset,
                                  ailo_mnn_express_varp **out,
                                  ailo_error *error);
ailo_status ailo_mnn_express_crop_and_resize(
    const ailo_mnn_express_varp *image, const ailo_mnn_express_varp *boxes,
    const ailo_mnn_express_varp *box_ind,
    const ailo_mnn_express_varp *crop_size,
    ailo_mnn_express_interpolation_method method, float extrapolation_value,
    ailo_mnn_express_varp **out, ailo_error *error);
ailo_status ailo_mnn_express_cum_prod(const ailo_mnn_express_varp *x, int axis,
                                      ailo_mnn_express_varp **out,
                                      ailo_error *error);
ailo_status ailo_mnn_express_cum_sum(const ailo_mnn_express_varp *x, int axis,
                                     ailo_bool exclusive, ailo_bool reverse,
                                     ailo_mnn_express_varp **out,
                                     ailo_error *error);
ailo_status
ailo_mnn_express_deconv_varp_varp_varp_padding_mode_ints_ints_int_ints(
    const ailo_mnn_express_varp *weight, const ailo_mnn_express_varp *bias,
    const ailo_mnn_express_varp *x, ailo_mnn_express_padding_mode pad,
    const ailo_mnn_vector_int *stride, const ailo_mnn_vector_int *dilate,
    int group, const ailo_mnn_vector_int *pads, ailo_mnn_express_varp **out,
    ailo_error *error);
ailo_status
ailo_mnn_express_deconv_std_vector_float_std_vector_float_varp_ints_ints_padding_mode_ints_ints_int_ints_bool_bool(
    ailo_mnn_vector_float *weight, ailo_mnn_vector_float *bias,
    const ailo_mnn_express_varp *x, const ailo_mnn_vector_int *channel,
    const ailo_mnn_vector_int *kernel_size, ailo_mnn_express_padding_mode pad,
    const ailo_mnn_vector_int *stride, const ailo_mnn_vector_int *dilate,
    int group, const ailo_mnn_vector_int *pads, ailo_bool relu, ailo_bool relu6,
    ailo_mnn_express_varp **out, ailo_error *error);
ailo_status ailo_mnn_express_depth_to_space(const ailo_mnn_express_varp *input,
                                            int block_size,
                                            ailo_mnn_express_varp **out,
                                            ailo_error *error);
ailo_status ailo_mnn_express_detection_output(
    const ailo_mnn_express_varp *location,
    const ailo_mnn_express_varp *confidence,
    const ailo_mnn_express_varp *priorbox, unsigned int num_classes,
    ailo_bool share_location, int background_label_id, float nms_threshhold,
    int nms_topk, int code_type, ailo_bool variance_encoded_in_target,
    int keep_top_k, float confidence_threshold, float visualize_threshold,
    ailo_mnn_express_varp **out, ailo_error *error);
ailo_status ailo_mnn_express_detection_post_process(
    const ailo_mnn_express_varp *encode_boxes,
    const ailo_mnn_express_varp *class_predictions,
    const ailo_mnn_express_varp *anchors, int num_classes, int max_detections,
    int max_class_per_detection, int detections_per_class, float nms_threshold,
    float iou_threshold, ailo_bool use_regular_nms,
    const ailo_mnn_vector_float *centersize_encoding,
    ailo_mnn_vector_express_varp **out, ailo_error *error);
ailo_status ailo_mnn_express_divide(const ailo_mnn_express_varp *x,
                                    const ailo_mnn_express_varp *y,
                                    ailo_mnn_express_varp **out,
                                    ailo_error *error);
ailo_status ailo_mnn_express_eltwise_max_int8(
    const ailo_mnn_express_varp *x, const ailo_mnn_express_varp *y,
    const ailo_mnn_vector_signed_char *x_weight,
    const ailo_mnn_vector_ailo_i32 *x_bias,
    const ailo_mnn_vector_float *x_scale,
    const ailo_mnn_vector_float *x_tensor_scale,
    const ailo_mnn_vector_signed_char *y_weight,
    const ailo_mnn_vector_ailo_i32 *y_bias,
    const ailo_mnn_vector_float *y_scale,
    const ailo_mnn_vector_float *y_tensor_scale,
    const ailo_mnn_vector_signed_char *output_weight,
    const ailo_mnn_vector_ailo_i32 *output_bias,
    const ailo_mnn_vector_float *output_scale,
    const ailo_mnn_vector_float *output_tensor_scale,
    ailo_mnn_express_varp **out, ailo_error *error);
ailo_status ailo_mnn_express_eltwise_prod_int8(
    const ailo_mnn_express_varp *x, const ailo_mnn_express_varp *y,
    const ailo_mnn_vector_signed_char *x_weight,
    const ailo_mnn_vector_ailo_i32 *x_bias,
    const ailo_mnn_vector_float *x_scale,
    const ailo_mnn_vector_float *x_tensor_scale,
    const ailo_mnn_vector_signed_char *y_weight,
    const ailo_mnn_vector_ailo_i32 *y_bias,
    const ailo_mnn_vector_float *y_scale,
    const ailo_mnn_vector_float *y_tensor_scale,
    const ailo_mnn_vector_signed_char *output_weight,
    const ailo_mnn_vector_ailo_i32 *output_bias,
    const ailo_mnn_vector_float *output_scale,
    const ailo_mnn_vector_float *output_tensor_scale,
    ailo_mnn_express_varp **out, ailo_error *error);
ailo_status ailo_mnn_express_eltwise_sub_int8(
    const ailo_mnn_express_varp *x, const ailo_mnn_express_varp *y,
    const ailo_mnn_vector_signed_char *x_weight,
    const ailo_mnn_vector_ailo_i32 *x_bias,
    const ailo_mnn_vector_float *x_scale,
    const ailo_mnn_vector_float *x_tensor_scale,
    const ailo_mnn_vector_signed_char *y_weight,
    const ailo_mnn_vector_ailo_i32 *y_bias,
    const ailo_mnn_vector_float *y_scale,
    const ailo_mnn_vector_float *y_tensor_scale,
    const ailo_mnn_vector_signed_char *output_weight,
    const ailo_mnn_vector_ailo_i32 *output_bias,
    const ailo_mnn_vector_float *output_scale,
    const ailo_mnn_vector_float *output_tensor_scale,
    ailo_mnn_express_varp **out, ailo_error *error);
ailo_status ailo_mnn_express_eltwise_sum_int8(
    const ailo_mnn_express_varp *x, const ailo_mnn_express_varp *y,
    const ailo_mnn_vector_signed_char *x_weight,
    const ailo_mnn_vector_ailo_i32 *x_bias,
    const ailo_mnn_vector_float *x_scale,
    const ailo_mnn_vector_float *x_tensor_scale,
    const ailo_mnn_vector_signed_char *y_weight,
    const ailo_mnn_vector_ailo_i32 *y_bias,
    const ailo_mnn_vector_float *y_scale,
    const ailo_mnn_vector_float *y_tensor_scale,
    const ailo_mnn_vector_signed_char *output_weight,
    const ailo_mnn_vector_ailo_i32 *output_bias,
    const ailo_mnn_vector_float *output_scale,
    const ailo_mnn_vector_float *output_tensor_scale,
    ailo_mnn_express_varp **out, ailo_error *error);
ailo_status ailo_mnn_express_elu(const ailo_mnn_express_varp *features,
                                 float alpha, ailo_mnn_express_varp **out,
                                 ailo_error *error);
ailo_status ailo_mnn_express_equal_varp_varp(const ailo_mnn_express_varp *x,
                                             const ailo_mnn_express_varp *y,
                                             ailo_mnn_express_varp **out,
                                             ailo_error *error);
ailo_status ailo_mnn_express_erf(const ailo_mnn_express_varp *x,
                                 ailo_mnn_express_varp **out,
                                 ailo_error *error);
ailo_status ailo_mnn_express_erfc(const ailo_mnn_express_varp *x,
                                  ailo_mnn_express_varp **out,
                                  ailo_error *error);
ailo_status ailo_mnn_express_erfinv(const ailo_mnn_express_varp *x,
                                    ailo_mnn_express_varp **out,
                                    ailo_error *error);
ailo_status ailo_mnn_express_exp(const ailo_mnn_express_varp *x,
                                 ailo_mnn_express_varp **out,
                                 ailo_error *error);
ailo_status ailo_mnn_express_expand_dims_varp_varp(
    const ailo_mnn_express_varp *input, const ailo_mnn_express_varp *axis,
    ailo_mnn_express_varp **out, ailo_error *error);
ailo_status
ailo_mnn_express_expand_dims_varp_int(const ailo_mnn_express_varp *input,
                                      int axis, ailo_mnn_express_varp **out,
                                      ailo_error *error);
ailo_status ailo_mnn_express_expm1(const ailo_mnn_express_varp *x,
                                   ailo_mnn_express_varp **out,
                                   ailo_error *error);
ailo_status ailo_mnn_express_fill(const ailo_mnn_express_varp *dims,
                                  const ailo_mnn_express_varp *value,
                                  ailo_mnn_express_varp **out,
                                  ailo_error *error);
ailo_status ailo_mnn_express_float_to_int8_varp_varp_char_char(
    const ailo_mnn_express_varp *x, const ailo_mnn_express_varp *scale,
    char min_value, char max_value, ailo_mnn_express_varp **out,
    ailo_error *error);
ailo_status ailo_mnn_express_float_to_int8_varp_varp_int8_t_int8_t_int8_t(
    const ailo_mnn_express_varp *x, const ailo_mnn_express_varp *scale,
    signed char min_value, signed char max_value, signed char zero_point,
    ailo_mnn_express_varp **out, ailo_error *error);
ailo_status ailo_mnn_express_floor(const ailo_mnn_express_varp *x,
                                   ailo_mnn_express_varp **out,
                                   ailo_error *error);
ailo_status ailo_mnn_express_floor_div(const ailo_mnn_express_varp *x,
                                       const ailo_mnn_express_varp *y,
                                       ailo_mnn_express_varp **out,
                                       ailo_error *error);
ailo_status ailo_mnn_express_floor_mod(const ailo_mnn_express_varp *x,
                                       const ailo_mnn_express_varp *y,
                                       ailo_mnn_express_varp **out,
                                       ailo_error *error);
ailo_status ailo_mnn_express_gather(const ailo_mnn_express_varp *params,
                                    const ailo_mnn_express_varp *indices,
                                    ailo_mnn_express_varp **out,
                                    ailo_error *error);
ailo_status ailo_mnn_express_gather_elements_varp_varp(
    const ailo_mnn_express_varp *params, const ailo_mnn_express_varp *indices,
    ailo_mnn_express_varp **out, ailo_error *error);
ailo_status ailo_mnn_express_gather_elements_varp_varp_varp(
    const ailo_mnn_express_varp *params, const ailo_mnn_express_varp *indices,
    const ailo_mnn_express_varp *axis, ailo_mnn_express_varp **out,
    ailo_error *error);
ailo_status ailo_mnn_express_gather_nd(const ailo_mnn_express_varp *params,
                                       const ailo_mnn_express_varp *indices,
                                       ailo_mnn_express_varp **out,
                                       ailo_error *error);
ailo_status ailo_mnn_express_gather_v2(const ailo_mnn_express_varp *params,
                                       const ailo_mnn_express_varp *indices,
                                       const ailo_mnn_express_varp *axis,
                                       ailo_mnn_express_varp **out,
                                       ailo_error *error);
ailo_status ailo_mnn_express_gelu(const ailo_mnn_express_varp *x,
                                  ailo_mnn_express_varp **out,
                                  ailo_error *error);
ailo_status ailo_mnn_express_greater(const ailo_mnn_express_varp *x,
                                     const ailo_mnn_express_varp *y,
                                     ailo_mnn_express_varp **out,
                                     ailo_error *error);
ailo_status ailo_mnn_express_greater_equal(const ailo_mnn_express_varp *x,
                                           const ailo_mnn_express_varp *y,
                                           ailo_mnn_express_varp **out,
                                           ailo_error *error);
ailo_status ailo_mnn_express_grid_sample(
    const ailo_mnn_express_varp *input, const ailo_mnn_express_varp *grid,
    ailo_mnn_express_interpolation_method mode,
    ailo_mnn_express_grid_sample_padding_mode padding_mode,
    ailo_bool align_corners, ailo_mnn_express_varp **out, ailo_error *error);
ailo_status ailo_mnn_express_hardswish(const ailo_mnn_express_varp *x,
                                       ailo_mnn_express_varp **out,
                                       ailo_error *error);
ailo_status ailo_mnn_express_histogram(const ailo_mnn_express_varp *x, int bin,
                                       int min, int max, int channel,
                                       ailo_mnn_express_varp **out,
                                       ailo_error *error);
ailo_status ailo_mnn_express_im2_col(const ailo_mnn_express_varp *x,
                                     const ailo_mnn_vector_int *kernel_size,
                                     const ailo_mnn_vector_int *dilate,
                                     const ailo_mnn_vector_int *pads,
                                     const ailo_mnn_vector_int *stride,
                                     ailo_mnn_express_varp **out,
                                     ailo_error *error);
ailo_status
ailo_mnn_express_image_process(const ailo_mnn_express_varp *input,
                               const ailo_mnn_cv_image_process_config *config,
                               const ailo_mnn_cv_matrix *matrix, int oh, int ow,
                               int oc, int dtype, unsigned char pad_val,
                               ailo_mnn_express_varp **out, ailo_error *error);
ailo_status ailo_mnn_express_inner_product(
    ailo_mnn_vector_float *weight, ailo_mnn_vector_float *bias,
    const ailo_mnn_express_varp *x, const ailo_mnn_vector_int *output_shape,
    ailo_mnn_express_varp **out, ailo_error *error);
ailo_status ailo_mnn_express_input(const ailo_mnn_vector_int *shape,
                                   ailo_mnn_express_dimensionformat data_format,
                                   const ailo_mnn_halide_type_t *dtype,
                                   ailo_mnn_express_varp **out,
                                   ailo_error *error);
ailo_status ailo_mnn_express_int8_to_float_varp_varp(
    const ailo_mnn_express_varp *x, const ailo_mnn_express_varp *scale,
    ailo_mnn_express_varp **out, ailo_error *error);
ailo_status ailo_mnn_express_int8_to_float_varp_varp_int8_t(
    const ailo_mnn_express_varp *x, const ailo_mnn_express_varp *scale,
    signed char zero_point, ailo_mnn_express_varp **out, ailo_error *error);
ailo_status ailo_mnn_express_interp(const ailo_mnn_vector_express_varp *xs,
                                    float width_scale, float height_scale,
                                    int output_width, int output_height,
                                    int resize_type, ailo_bool align_corners,
                                    ailo_mnn_express_varp **out,
                                    ailo_error *error);
ailo_status ailo_mnn_express_json_op(const ailo_mnn_vector_express_varp *x,
                                     const char *op_describe, int output_number,
                                     ailo_mnn_vector_express_varp **out,
                                     ailo_error *error);
ailo_status ailo_mnn_express_less(const ailo_mnn_express_varp *x,
                                  const ailo_mnn_express_varp *y,
                                  ailo_mnn_express_varp **out,
                                  ailo_error *error);
ailo_status ailo_mnn_express_less_equal(const ailo_mnn_express_varp *x,
                                        const ailo_mnn_express_varp *y,
                                        ailo_mnn_express_varp **out,
                                        ailo_error *error);
ailo_status ailo_mnn_express_lin_space(const ailo_mnn_express_varp *start,
                                       const ailo_mnn_express_varp *stop,
                                       const ailo_mnn_express_varp *num,
                                       ailo_mnn_express_varp **out,
                                       ailo_error *error);
ailo_status ailo_mnn_express_log(const ailo_mnn_express_varp *x,
                                 ailo_mnn_express_varp **out,
                                 ailo_error *error);
ailo_status ailo_mnn_express_log1p(const ailo_mnn_express_varp *x,
                                   ailo_mnn_express_varp **out,
                                   ailo_error *error);
ailo_status ailo_mnn_express_logical_or(const ailo_mnn_express_varp *x,
                                        const ailo_mnn_express_varp *y,
                                        ailo_mnn_express_varp **out,
                                        ailo_error *error);
ailo_status ailo_mnn_express_loop(const ailo_mnn_vector_express_varp *x,
                                  const ailo_mnn_string *submodule_name,
                                  ailo_mnn_vector_express_varp **out,
                                  ailo_error *error);
ailo_status ailo_mnn_express_mat_mul(const ailo_mnn_express_varp *a,
                                     const ailo_mnn_express_varp *b,
                                     ailo_bool tranpose_a, ailo_bool tranpose_b,
                                     ailo_mnn_express_varp **out,
                                     ailo_error *error);
ailo_status ailo_mnn_express_matrix_band_part(
    const ailo_mnn_express_varp *input, const ailo_mnn_express_varp *num_lower,
    const ailo_mnn_express_varp *num_upper, ailo_mnn_express_varp **out,
    ailo_error *error);
ailo_status ailo_mnn_express_max(const ailo_mnn_express_varp *a,
                                 const ailo_mnn_express_varp *b,
                                 const ailo_mnn_vector_float *coeff,
                                 ailo_mnn_express_varp **out,
                                 ailo_error *error);
ailo_status ailo_mnn_express_max_pool(const ailo_mnn_express_varp *x,
                                      const ailo_mnn_vector_int *kernel,
                                      const ailo_mnn_vector_int *stride,
                                      ailo_mnn_express_padding_mode pad,
                                      const ailo_mnn_vector_int *pads,
                                      ailo_mnn_express_varp **out,
                                      ailo_error *error);
ailo_status ailo_mnn_express_maximum(const ailo_mnn_express_varp *x,
                                     const ailo_mnn_express_varp *y,
                                     ailo_mnn_express_varp **out,
                                     ailo_error *error);
ailo_status ailo_mnn_express_minimum(const ailo_mnn_express_varp *x,
                                     const ailo_mnn_express_varp *y,
                                     ailo_mnn_express_varp **out,
                                     ailo_error *error);
ailo_status ailo_mnn_express_mod(const ailo_mnn_express_varp *x,
                                 const ailo_mnn_express_varp *y,
                                 ailo_mnn_express_varp **out,
                                 ailo_error *error);
ailo_status ailo_mnn_express_moments(const ailo_mnn_express_varp *x,
                                     const ailo_mnn_vector_int *axis,
                                     const ailo_mnn_express_varp *shift,
                                     ailo_bool keep_dims,
                                     ailo_mnn_vector_express_varp **out,
                                     ailo_error *error);
ailo_status ailo_mnn_express_mul_silu(const ailo_mnn_express_varp *x,
                                      const ailo_mnn_express_varp *y,
                                      ailo_mnn_express_varp **out,
                                      ailo_error *error);
ailo_status ailo_mnn_express_multiply(const ailo_mnn_express_varp *x,
                                      const ailo_mnn_express_varp *y,
                                      ailo_mnn_express_varp **out,
                                      ailo_error *error);
ailo_status ailo_mnn_express_negative(const ailo_mnn_express_varp *x,
                                      ailo_mnn_express_varp **out,
                                      ailo_error *error);
ailo_status ailo_mnn_express_nms(const ailo_mnn_express_varp *boxes,
                                 const ailo_mnn_express_varp *scores,
                                 int max_detections, float iou_threshold,
                                 float score_threshold,
                                 ailo_mnn_express_varp **out,
                                 ailo_error *error);
ailo_status ailo_mnn_express_normalize(const ailo_mnn_express_varp *x,
                                       ailo_i32 across_spatial,
                                       ailo_i32 channel_shared, float eps,
                                       const ailo_mnn_vector_float *scale,
                                       ailo_mnn_express_varp **out,
                                       ailo_error *error);
ailo_status ailo_mnn_express_not_equal_varp_varp(const ailo_mnn_express_varp *x,
                                                 const ailo_mnn_express_varp *y,
                                                 ailo_mnn_express_varp **out,
                                                 ailo_error *error);
ailo_status ailo_mnn_express_one_hot(const ailo_mnn_express_varp *indices,
                                     const ailo_mnn_express_varp *depth,
                                     const ailo_mnn_express_varp *on_value,
                                     const ailo_mnn_express_varp *off_value,
                                     int axis, ailo_mnn_express_varp **out,
                                     ailo_error *error);
ailo_status ailo_mnn_express_p_relu(const ailo_mnn_express_varp *x,
                                    ailo_mnn_vector_float *slopes,
                                    ailo_mnn_express_varp **out,
                                    ailo_error *error);
ailo_status ailo_mnn_express_pad(const ailo_mnn_express_varp *x,
                                 const ailo_mnn_express_varp *paddings,
                                 ailo_mnn_express_pad_value_mode mode,
                                 ailo_mnn_express_varp **out,
                                 ailo_error *error);
ailo_status ailo_mnn_express_permute(const ailo_mnn_express_varp *input,
                                     const ailo_mnn_vector_int *dims,
                                     ailo_mnn_express_varp **out,
                                     ailo_error *error);
ailo_status ailo_mnn_express_pow(const ailo_mnn_express_varp *x,
                                 const ailo_mnn_express_varp *y,
                                 ailo_mnn_express_varp **out,
                                 ailo_error *error);
ailo_status ailo_mnn_express_prior_box(
    const ailo_mnn_express_varp *feature, const ailo_mnn_express_varp *image,
    const ailo_mnn_vector_float *min_size,
    const ailo_mnn_vector_float *max_size,
    const ailo_mnn_vector_float *aspect_ratio, ailo_bool flip, ailo_bool clip,
    const ailo_mnn_vector_float *variance, unsigned int img_h,
    unsigned int img_w, float step_h, float step_w, float offset,
    ailo_mnn_express_varp **out, ailo_error *error);
ailo_status ailo_mnn_express_prod(const ailo_mnn_express_varp *a,
                                  const ailo_mnn_express_varp *b,
                                  const ailo_mnn_vector_float *coeff,
                                  ailo_mnn_express_varp **out,
                                  ailo_error *error);
ailo_status ailo_mnn_express_roi_align(
    const ailo_mnn_express_varp *input, const ailo_mnn_express_varp *roi,
    int pooled_height, int pooled_width, float spatial_scale,
    int sampling_ratio, ailo_bool aligned,
    ailo_mnn_express_pooling_mode pool_type, ailo_bool output_grad,
    const ailo_mnn_express_varp *backward_diff, ailo_mnn_express_varp **out,
    ailo_error *error);
ailo_status ailo_mnn_express_roi_pooling(
    const ailo_mnn_express_varp *input, const ailo_mnn_express_varp *roi,
    int pooled_height, int pooled_width, float spatial_scale,
    ailo_bool output_grad, const ailo_mnn_express_varp *backward_diff,
    ailo_mnn_express_varp **out, ailo_error *error);
ailo_status ailo_mnn_express_random_unifom(const ailo_mnn_express_varp *shape,
                                           const ailo_mnn_halide_type_t *dtype,
                                           float low, float high, int seed0,
                                           int seed1,
                                           ailo_mnn_express_varp **out,
                                           ailo_error *error);
ailo_status ailo_mnn_express_range(const ailo_mnn_express_varp *start,
                                   const ailo_mnn_express_varp *limit,
                                   const ailo_mnn_express_varp *delta,
                                   ailo_mnn_express_varp **out,
                                   ailo_error *error);
ailo_status ailo_mnn_express_rank(const ailo_mnn_express_varp *input,
                                  ailo_mnn_express_varp **out,
                                  ailo_error *error);
ailo_status ailo_mnn_express_raster(const ailo_mnn_vector_express_varp *vars,
                                    const ailo_mnn_vector_int *regions,
                                    const ailo_mnn_vector_int *shape,
                                    ailo_mnn_express_varp **out,
                                    ailo_error *error);
ailo_status ailo_mnn_express_raster_raw(
    const ailo_mnn_vector_express_varp *vars, const ailo_mnn_vector_int *region,
    const ailo_mnn_vector_int *shape, const ailo_mnn_halide_type_t *data_type,
    ailo_mnn_express_dimensionformat format, ailo_mnn_express_varp **out,
    ailo_error *error);
ailo_status ailo_mnn_express_reciprocal(const ailo_mnn_express_varp *x,
                                        ailo_mnn_express_varp **out,
                                        ailo_error *error);
ailo_status
ailo_mnn_express_reduce_all(const ailo_mnn_express_varp *input_variable,
                            const ailo_mnn_vector_int *axis,
                            ailo_bool keep_dims, ailo_mnn_express_varp **out,
                            ailo_error *error);
ailo_status ailo_mnn_express_reduce_all_mutable(
    const ailo_mnn_express_varp *input_variable,
    const ailo_mnn_express_varp *axis, ailo_bool keep_dims,
    ailo_mnn_express_varp **out, ailo_error *error);
ailo_status
ailo_mnn_express_reduce_any(const ailo_mnn_express_varp *input_variable,
                            const ailo_mnn_vector_int *axis,
                            ailo_bool keep_dims, ailo_mnn_express_varp **out,
                            ailo_error *error);
ailo_status ailo_mnn_express_reduce_any_mutable(
    const ailo_mnn_express_varp *input_variable,
    const ailo_mnn_express_varp *axis, ailo_bool keep_dims,
    ailo_mnn_express_varp **out, ailo_error *error);
ailo_status
ailo_mnn_express_reduce_max(const ailo_mnn_express_varp *input_variable,
                            const ailo_mnn_vector_int *axis,
                            ailo_bool keep_dims, ailo_mnn_express_varp **out,
                            ailo_error *error);
ailo_status ailo_mnn_express_reduce_max_mutable(
    const ailo_mnn_express_varp *input_variable,
    const ailo_mnn_express_varp *axis, ailo_bool keep_dims,
    ailo_mnn_express_varp **out, ailo_error *error);
ailo_status
ailo_mnn_express_reduce_mean(const ailo_mnn_express_varp *input_variable,
                             const ailo_mnn_vector_int *axis,
                             ailo_bool keep_dims, ailo_mnn_express_varp **out,
                             ailo_error *error);
ailo_status ailo_mnn_express_reduce_mean_mutable(
    const ailo_mnn_express_varp *input_variable,
    const ailo_mnn_express_varp *axis, ailo_bool keep_dims,
    ailo_mnn_express_varp **out, ailo_error *error);
ailo_status
ailo_mnn_express_reduce_min(const ailo_mnn_express_varp *input_variable,
                            const ailo_mnn_vector_int *axis,
                            ailo_bool keep_dims, ailo_mnn_express_varp **out,
                            ailo_error *error);
ailo_status ailo_mnn_express_reduce_min_mutable(
    const ailo_mnn_express_varp *input_variable,
    const ailo_mnn_express_varp *axis, ailo_bool keep_dims,
    ailo_mnn_express_varp **out, ailo_error *error);
ailo_status
ailo_mnn_express_reduce_prod(const ailo_mnn_express_varp *input_variable,
                             const ailo_mnn_vector_int *axis,
                             ailo_bool keep_dims, ailo_mnn_express_varp **out,
                             ailo_error *error);
ailo_status ailo_mnn_express_reduce_prod_mutable(
    const ailo_mnn_express_varp *input_variable,
    const ailo_mnn_express_varp *axis, ailo_bool keep_dims,
    ailo_mnn_express_varp **out, ailo_error *error);
ailo_status
ailo_mnn_express_reduce_sum(const ailo_mnn_express_varp *input_variable,
                            const ailo_mnn_vector_int *axis,
                            ailo_bool keep_dims, ailo_mnn_express_varp **out,
                            ailo_error *error);
ailo_status ailo_mnn_express_reduce_sum_mutable(
    const ailo_mnn_express_varp *input_variable,
    const ailo_mnn_express_varp *axis, ailo_bool keep_dims,
    ailo_mnn_express_varp **out, ailo_error *error);
ailo_status ailo_mnn_express_relu(const ailo_mnn_express_varp *x, float slope,
                                  ailo_mnn_express_varp **out,
                                  ailo_error *error);
ailo_status ailo_mnn_express_relu6(const ailo_mnn_express_varp *x,
                                   float min_value, float max_value,
                                   ailo_mnn_express_varp **out,
                                   ailo_error *error);
ailo_status ailo_mnn_express_reshape_varp_ints_dimensionformat(
    const ailo_mnn_express_varp *x, const ailo_mnn_vector_int *shape,
    ailo_mnn_express_dimensionformat original_format,
    ailo_mnn_express_varp **out, ailo_error *error);
ailo_status ailo_mnn_express_reshape_varp_varp(
    const ailo_mnn_express_varp *x, const ailo_mnn_express_varp *shape,
    ailo_mnn_express_varp **out, ailo_error *error);
ailo_status ailo_mnn_express_resize(const ailo_mnn_express_varp *images,
                                    float x_scale, float y_scale,
                                    ailo_mnn_express_varp **out,
                                    ailo_error *error);
ailo_status ailo_mnn_express_reverse(const ailo_mnn_express_varp *x,
                                     const ailo_mnn_express_varp *axis,
                                     ailo_mnn_express_varp **out,
                                     ailo_error *error);
ailo_status ailo_mnn_express_reverse_sequence(const ailo_mnn_express_varp *x,
                                              const ailo_mnn_express_varp *y,
                                              int batch_dim, int seq_dim,
                                              ailo_mnn_express_varp **out,
                                              ailo_error *error);
ailo_status ailo_mnn_express_round(const ailo_mnn_express_varp *x,
                                   ailo_mnn_express_varp **out,
                                   ailo_error *error);
ailo_status ailo_mnn_express_rsqrt(const ailo_mnn_express_varp *x,
                                   ailo_mnn_express_varp **out,
                                   ailo_error *error);
ailo_status ailo_mnn_express_scalar_const_void_halide_type_t(
    const void *ptr, const ailo_mnn_halide_type_t *type,
    ailo_mnn_express_varp **out, ailo_error *error);
ailo_status ailo_mnn_express_scale(const ailo_mnn_express_varp *x, int channels,
                                   ailo_mnn_vector_float *scales,
                                   ailo_mnn_vector_float *bias,
                                   ailo_mnn_express_varp **out,
                                   ailo_error *error);
ailo_status ailo_mnn_express_scatter_elements_varp_varp_varp_varp_int(
    const ailo_mnn_express_varp *data, const ailo_mnn_express_varp *indices,
    const ailo_mnn_express_varp *updates, const ailo_mnn_express_varp *axis,
    int reduction, ailo_mnn_express_varp **out, ailo_error *error);
ailo_status ailo_mnn_express_scatter_elements_varp_varp_varp_int(
    const ailo_mnn_express_varp *data, const ailo_mnn_express_varp *indices,
    const ailo_mnn_express_varp *updates, int reduction,
    ailo_mnn_express_varp **out, ailo_error *error);
ailo_status ailo_mnn_express_scatter_nd_varp_varp_varp(
    const ailo_mnn_express_varp *indices, const ailo_mnn_express_varp *updates,
    const ailo_mnn_express_varp *shape, ailo_mnn_express_varp **out,
    ailo_error *error);
ailo_status ailo_mnn_express_scatter_nd_varp_varp_varp_varp(
    const ailo_mnn_express_varp *indices, const ailo_mnn_express_varp *updates,
    const ailo_mnn_express_varp *shape, const ailo_mnn_express_varp *input,
    ailo_mnn_express_varp **out, ailo_error *error);
ailo_status ailo_mnn_express_scatter_nd_varp_varp_varp_varp_int(
    const ailo_mnn_express_varp *indices, const ailo_mnn_express_varp *updates,
    const ailo_mnn_express_varp *shape, const ailo_mnn_express_varp *input,
    int reduction, ailo_mnn_express_varp **out, ailo_error *error);
ailo_status ailo_mnn_express_scatter_nd_varp_varp_varp_int(
    const ailo_mnn_express_varp *indices, const ailo_mnn_express_varp *updates,
    const ailo_mnn_express_varp *shape, int reduction,
    ailo_mnn_express_varp **out, ailo_error *error);
ailo_status ailo_mnn_express_select(const ailo_mnn_express_varp *select,
                                    const ailo_mnn_express_varp *input0,
                                    const ailo_mnn_express_varp *input1,
                                    ailo_mnn_express_varp **out,
                                    ailo_error *error);
ailo_status ailo_mnn_express_selu(const ailo_mnn_express_varp *features,
                                  float scale, float alpha,
                                  ailo_mnn_express_varp **out,
                                  ailo_error *error);
ailo_status ailo_mnn_express_set_diff1_d(const ailo_mnn_express_varp *x,
                                         const ailo_mnn_express_varp *y,
                                         ailo_mnn_express_varp **out,
                                         ailo_error *error);
ailo_status ailo_mnn_express_shape(const ailo_mnn_express_varp *input,
                                   ailo_bool nchw, ailo_mnn_express_varp **out,
                                   ailo_error *error);
ailo_status ailo_mnn_express_sigmoid(const ailo_mnn_express_varp *x,
                                     ailo_mnn_express_varp **out,
                                     ailo_error *error);
ailo_status ailo_mnn_express_sign(const ailo_mnn_express_varp *a,
                                  ailo_mnn_express_varp **out,
                                  ailo_error *error);
ailo_status ailo_mnn_express_silu(const ailo_mnn_express_varp *x,
                                  ailo_mnn_express_varp **out,
                                  ailo_error *error);
ailo_status ailo_mnn_express_sin(const ailo_mnn_express_varp *x,
                                 ailo_mnn_express_varp **out,
                                 ailo_error *error);
ailo_status ailo_mnn_express_sinh(const ailo_mnn_express_varp *x,
                                  ailo_mnn_express_varp **out,
                                  ailo_error *error);
ailo_status ailo_mnn_express_size(const ailo_mnn_express_varp *input,
                                  ailo_mnn_express_varp **out,
                                  ailo_error *error);
ailo_status ailo_mnn_express_slice(const ailo_mnn_express_varp *x,
                                   const ailo_mnn_express_varp *starts,
                                   const ailo_mnn_express_varp *sizes,
                                   ailo_mnn_express_varp **out,
                                   ailo_error *error);
ailo_status ailo_mnn_express_softmax(const ailo_mnn_express_varp *logits,
                                     int axis, ailo_mnn_express_varp **out,
                                     ailo_error *error);
ailo_status ailo_mnn_express_softplus(const ailo_mnn_express_varp *features,
                                      ailo_mnn_express_varp **out,
                                      ailo_error *error);
ailo_status ailo_mnn_express_softsign(const ailo_mnn_express_varp *features,
                                      ailo_mnn_express_varp **out,
                                      ailo_error *error);
ailo_status ailo_mnn_express_sort(const ailo_mnn_express_varp *x, int axis,
                                  ailo_bool arg, ailo_bool descend,
                                  ailo_mnn_express_varp **out,
                                  ailo_error *error);
ailo_status
ailo_mnn_express_space_to_batch_nd(const ailo_mnn_express_varp *input,
                                   const ailo_mnn_express_varp *block_shape,
                                   const ailo_mnn_express_varp *paddings,
                                   ailo_mnn_express_varp **out,
                                   ailo_error *error);
ailo_status ailo_mnn_express_space_to_depth(const ailo_mnn_express_varp *input,
                                            int block_size,
                                            ailo_mnn_express_varp **out,
                                            ailo_error *error);
ailo_status ailo_mnn_express_split(const ailo_mnn_express_varp *value,
                                   const ailo_mnn_vector_int *size_splits,
                                   int axis, ailo_mnn_vector_express_varp **out,
                                   ailo_error *error);
ailo_status ailo_mnn_express_sqrt(const ailo_mnn_express_varp *x,
                                  ailo_mnn_express_varp **out,
                                  ailo_error *error);
ailo_status ailo_mnn_express_square(const ailo_mnn_express_varp *x,
                                    ailo_mnn_express_varp **out,
                                    ailo_error *error);
ailo_status ailo_mnn_express_squared_difference(const ailo_mnn_express_varp *x,
                                                const ailo_mnn_express_varp *y,
                                                ailo_mnn_express_varp **out,
                                                ailo_error *error);
ailo_status ailo_mnn_express_squeeze(const ailo_mnn_express_varp *input,
                                     const ailo_mnn_vector_int *axis,
                                     ailo_mnn_express_varp **out,
                                     ailo_error *error);
ailo_status ailo_mnn_express_stack(const ailo_mnn_vector_express_varp *values,
                                   int axis, ailo_mnn_express_varp **out,
                                   ailo_error *error);
ailo_status ailo_mnn_express_strided_slice(
    const ailo_mnn_express_varp *input, const ailo_mnn_express_varp *begin,
    const ailo_mnn_express_varp *end, const ailo_mnn_express_varp *strided,
    ailo_i32 begin_mask, ailo_i32 end_mask, ailo_i32 ellipsis_mask,
    ailo_i32 new_axis_mask, ailo_i32 shrink_axis_mask,
    ailo_mnn_express_varp **out, ailo_error *error);
ailo_status ailo_mnn_express_strided_slice_write(
    const ailo_mnn_express_varp *input, const ailo_mnn_express_varp *begin,
    const ailo_mnn_express_varp *end, const ailo_mnn_express_varp *strided,
    const ailo_mnn_express_varp *write, ailo_i32 begin_mask, ailo_i32 end_mask,
    ailo_i32 ellipsis_mask, ailo_i32 new_axis_mask, ailo_i32 shrink_axis_mask,
    ailo_mnn_express_varp **out, ailo_error *error);
ailo_status ailo_mnn_express_sub(const ailo_mnn_express_varp *a,
                                 const ailo_mnn_express_varp *b,
                                 const ailo_mnn_vector_float *coeff,
                                 ailo_mnn_express_varp **out,
                                 ailo_error *error);
ailo_status ailo_mnn_express_subtract(const ailo_mnn_express_varp *x,
                                      const ailo_mnn_express_varp *y,
                                      ailo_mnn_express_varp **out,
                                      ailo_error *error);
ailo_status ailo_mnn_express_sum(const ailo_mnn_express_varp *a,
                                 const ailo_mnn_express_varp *b,
                                 const ailo_mnn_vector_float *coeff,
                                 ailo_mnn_express_varp **out,
                                 ailo_error *error);
ailo_status ailo_mnn_express_svd(const ailo_mnn_express_varp *x,
                                 ailo_mnn_vector_express_varp **out,
                                 ailo_error *error);
ailo_status ailo_mnn_express_tan(const ailo_mnn_express_varp *x,
                                 ailo_mnn_express_varp **out,
                                 ailo_error *error);
ailo_status ailo_mnn_express_tanh(const ailo_mnn_express_varp *x,
                                  ailo_mnn_express_varp **out,
                                  ailo_error *error);
ailo_status ailo_mnn_express_threshold(const ailo_mnn_express_varp *features,
                                       float alpha, ailo_mnn_express_varp **out,
                                       ailo_error *error);
ailo_status ailo_mnn_express_tile(const ailo_mnn_express_varp *input,
                                  const ailo_mnn_express_varp *multiples,
                                  ailo_mnn_express_varp **out,
                                  ailo_error *error);
ailo_status ailo_mnn_express_top_kv2(const ailo_mnn_express_varp *input0,
                                     const ailo_mnn_express_varp *input1,
                                     ailo_mnn_vector_express_varp **out,
                                     ailo_error *error);
ailo_status
ailo_mnn_express_trainable_param_const_void_ints_dimensionformat_halide_type_t(
    const void *ptr, const ailo_mnn_vector_int *dims,
    ailo_mnn_express_dimensionformat format, const ailo_mnn_halide_type_t *type,
    ailo_mnn_express_varp **out, ailo_error *error);
ailo_status ailo_mnn_express_trainable_param_float_ints_dimensionformat(
    float value, const ailo_mnn_vector_int *dims,
    ailo_mnn_express_dimensionformat format, ailo_mnn_express_varp **out,
    ailo_error *error);
ailo_status ailo_mnn_express_transpose_varp_ints(
    const ailo_mnn_express_varp *x, const ailo_mnn_vector_int *perm,
    ailo_mnn_express_varp **out, ailo_error *error);
ailo_status ailo_mnn_express_transpose_varp_varp(
    const ailo_mnn_express_varp *x, const ailo_mnn_express_varp *perm,
    ailo_mnn_express_varp **out, ailo_error *error);
ailo_status ailo_mnn_express_unravel_index(const ailo_mnn_express_varp *indices,
                                           const ailo_mnn_express_varp *dims,
                                           ailo_mnn_express_varp **out,
                                           ailo_error *error);
ailo_status ailo_mnn_express_unsqueeze(const ailo_mnn_express_varp *input,
                                       const ailo_mnn_vector_int *axis,
                                       ailo_mnn_express_varp **out,
                                       ailo_error *error);
ailo_status ailo_mnn_express_unstack(const ailo_mnn_express_varp *value,
                                     int axis,
                                     ailo_mnn_vector_express_varp **out,
                                     ailo_error *error);
ailo_status ailo_mnn_express_where(const ailo_mnn_express_varp *x,
                                   ailo_mnn_express_varp **out,
                                   ailo_error *error);
ailo_status ailo_mnn_express_zero_grad(const ailo_mnn_express_varp *x,
                                       ailo_mnn_express_varp **out,
                                       ailo_error *error);
ailo_status ailo_mnn_express_zeros_like(const ailo_mnn_express_varp *input,
                                        ailo_mnn_express_varp **out,
                                        ailo_error *error);
ailo_status
ailo_mnn_express_not_equal_variable_varp(ailo_mnn_express_variable *src,
                                         const ailo_mnn_express_varp *dst,
                                         ailo_bool *out, ailo_error *error);
ailo_status
ailo_mnn_express_equal_variable_varp(ailo_mnn_express_variable *src,
                                     const ailo_mnn_express_varp *dst,
                                     ailo_bool *out, ailo_error *error);
ailo_status ailo_mnn_interpreter_biz_code(const ailo_mnn_interpreter *self,
                                          const char **out, ailo_error *error);
ailo_status ailo_mnn_interpreter_create_from_buffer(const void *buffer,
                                                    size_t size,
                                                    ailo_mnn_interpreter **out,
                                                    ailo_error *error);
ailo_status ailo_mnn_interpreter_create_from_file(const char *file,
                                                  ailo_mnn_interpreter **out,
                                                  ailo_error *error);
ailo_status
ailo_mnn_interpreter_create_multi_path_session_const_std_vector_schedule_config(
    ailo_mnn_interpreter *self, const ailo_mnn_vector_schedule_config *configs,
    ailo_mnn_session **out, ailo_error *error);
ailo_status
ailo_mnn_interpreter_create_multi_path_session_const_std_vector_schedule_config_const_runtime_info(
    ailo_mnn_interpreter *self, const ailo_mnn_vector_schedule_config *configs,
    const ailo_mnn_pair_map_mnn_forward_type_shared_ptr_runtime_shared_ptr_runtime
        *runtime,
    ailo_mnn_session **out, ailo_error *error);
ailo_status ailo_mnn_interpreter_create_runtime(
    const ailo_mnn_vector_schedule_config *configs,
    ailo_mnn_pair_map_mnn_forward_type_shared_ptr_runtime_shared_ptr_runtime *
        *out,
    ailo_error *error);
ailo_status ailo_mnn_interpreter_create_session_const_schedule_config(
    ailo_mnn_interpreter *self, const ailo_mnn_schedule_config *config,
    ailo_mnn_session **out, ailo_error *error);
ailo_status
ailo_mnn_interpreter_create_session_const_schedule_config_const_runtime_info(
    ailo_mnn_interpreter *self, const ailo_mnn_schedule_config *config,
    const ailo_mnn_pair_map_mnn_forward_type_shared_ptr_runtime_shared_ptr_runtime
        *runtime,
    ailo_mnn_session **out, ailo_error *error);
ailo_status ailo_mnn_interpreter_destroy(ailo_mnn_interpreter *net,
                                         ailo_error *error);
ailo_status ailo_mnn_interpreter_get_backend(const ailo_mnn_interpreter *self,
                                             const ailo_mnn_session *session,
                                             const ailo_mnn_tensor *tensor,
                                             const ailo_mnn_backend **out,
                                             ailo_error *error);
ailo_status
ailo_mnn_interpreter_get_model_buffer(const ailo_mnn_interpreter *self,
                                      ailo_mnn_pair_void_const_ptr_size_t **out,
                                      ailo_error *error);
ailo_status
ailo_mnn_interpreter_get_model_version(const ailo_mnn_interpreter *self,
                                       const char **out, ailo_error *error);
ailo_status ailo_mnn_interpreter_get_session_info(
    ailo_mnn_interpreter *self, const ailo_mnn_session *session,
    ailo_mnn_interpreter_session_info_code code, void *ptr, ailo_bool *out,
    ailo_error *error);
ailo_status ailo_mnn_interpreter_get_session_input(
    ailo_mnn_interpreter *self, const ailo_mnn_session *session,
    const char *name, ailo_mnn_tensor **out, ailo_error *error);
ailo_status ailo_mnn_interpreter_get_session_input_all(
    const ailo_mnn_interpreter *self, const ailo_mnn_session *session,
    const ailo_mnn_map_string_tensor_ptr **out, ailo_error *error);
ailo_status ailo_mnn_interpreter_get_session_output(
    ailo_mnn_interpreter *self, const ailo_mnn_session *session,
    const char *name, ailo_mnn_tensor **out, ailo_error *error);
ailo_status ailo_mnn_interpreter_get_session_output_all(
    const ailo_mnn_interpreter *self, const ailo_mnn_session *session,
    const ailo_mnn_map_string_tensor_ptr **out, ailo_error *error);
ailo_status ailo_mnn_interpreter_release_model(ailo_mnn_interpreter *self,
                                               ailo_error *error);
ailo_status ailo_mnn_interpreter_release_session(ailo_mnn_interpreter *self,
                                                 ailo_mnn_session *session,
                                                 ailo_bool *out,
                                                 ailo_error *error);
ailo_status ailo_mnn_interpreter_resize_session_session(
    ailo_mnn_interpreter *self, ailo_mnn_session *session, ailo_error *error);
ailo_status ailo_mnn_interpreter_resize_session_session_int(
    ailo_mnn_interpreter *self, ailo_mnn_session *session, int need_relloc,
    ailo_error *error);
ailo_status ailo_mnn_interpreter_resize_tensor_tensor_const_std_vector_int(
    ailo_mnn_interpreter *self, ailo_mnn_tensor *tensor,
    const ailo_mnn_vector_int *dims, ailo_error *error);
ailo_status ailo_mnn_interpreter_resize_tensor_tensor_int_int_int_int(
    ailo_mnn_interpreter *self, ailo_mnn_tensor *tensor, int batch, int channel,
    int height, int width, ailo_error *error);
ailo_status ailo_mnn_interpreter_run_session(const ailo_mnn_interpreter *self,
                                             ailo_mnn_session *session,
                                             ailo_mnn_error_code *out,
                                             ailo_error *error);
ailo_status ailo_mnn_interpreter_run_session_with_call_back(
    const ailo_mnn_interpreter *self, const ailo_mnn_session *session,
    const ailo_mnn_tensor_callback_op_name *before,
    const ailo_mnn_tensor_callback_op_name *end, ailo_bool sync,
    ailo_mnn_error_code *out, ailo_error *error);
ailo_status ailo_mnn_interpreter_run_session_with_call_back_info(
    const ailo_mnn_interpreter *self, const ailo_mnn_session *session,
    const ailo_mnn_tensor_callback_op_info *before,
    const ailo_mnn_tensor_callback_op_info *end, ailo_bool sync,
    ailo_mnn_error_code *out, ailo_error *error);
ailo_status ailo_mnn_interpreter_set_cache_file(ailo_mnn_interpreter *self,
                                                const char *cache_file,
                                                size_t key_size,
                                                ailo_error *error);
ailo_status ailo_mnn_interpreter_set_external_file(ailo_mnn_interpreter *self,
                                                   const char *file,
                                                   size_t flag,
                                                   ailo_error *error);
ailo_status ailo_mnn_interpreter_set_session_hint_hint_mode_int_size_t(
    ailo_mnn_interpreter *self, ailo_mnn_interpreter_hint_mode hint, int *value,
    size_t size, ailo_error *error);
ailo_status ailo_mnn_interpreter_set_session_hint_hint_mode_int(
    ailo_mnn_interpreter *self, ailo_mnn_interpreter_hint_mode hint, int value,
    ailo_error *error);
ailo_status
ailo_mnn_interpreter_set_session_mode(ailo_mnn_interpreter *self,
                                      ailo_mnn_interpreter_session_mode mode,
                                      ailo_error *error);
ailo_status ailo_mnn_interpreter_update_cache_file(ailo_mnn_interpreter *self,
                                                   ailo_mnn_session *session,
                                                   int flag,
                                                   ailo_mnn_error_code *out,
                                                   ailo_error *error);
ailo_status ailo_mnn_interpreter_update_session_to_model(
    ailo_mnn_interpreter *self, ailo_mnn_session *session,
    ailo_mnn_error_code *out, ailo_error *error);
ailo_status ailo_mnn_interpreter_uuid(const ailo_mnn_interpreter *self,
                                      const char **out, ailo_error *error);
ailo_status ailo_mnn_interpreter_free(ailo_mnn_interpreter *self,
                                      ailo_error *error);
ailo_status ailo_mnn_operator_info_flops(const ailo_mnn_operator_info *self,
                                         float *out, ailo_error *error);
ailo_status ailo_mnn_operator_info_name(const ailo_mnn_operator_info *self,
                                        const ailo_mnn_string **out,
                                        ailo_error *error);
ailo_status ailo_mnn_operator_info_type(const ailo_mnn_operator_info *self,
                                        const ailo_mnn_string **out,
                                        ailo_error *error);
ailo_status ailo_mnn_tensor_new_const_tensor_dimension_type_bool(
    const ailo_mnn_tensor *tensor, ailo_mnn_tensor_dimension_type type,
    ailo_bool alloc_memory, ailo_mnn_tensor **out, ailo_error *error);
ailo_status ailo_mnn_tensor_new_int_dimension_type(
    int dim_size, ailo_mnn_tensor_dimension_type type, ailo_mnn_tensor **out,
    ailo_error *error);
ailo_status ailo_mnn_tensor_batch(const ailo_mnn_tensor *self, int *out,
                                  ailo_error *error);
ailo_status ailo_mnn_tensor_buffer_const(const ailo_mnn_tensor *self,
                                         const ailo_mnn_halide_buffer_t **out,
                                         ailo_error *error);
ailo_status ailo_mnn_tensor_buffer_default(ailo_mnn_tensor *self,
                                           ailo_mnn_halide_buffer_t **out,
                                           ailo_error *error);
ailo_status ailo_mnn_tensor_channel(const ailo_mnn_tensor *self, int *out,
                                    ailo_error *error);
ailo_status ailo_mnn_tensor_clone(const ailo_mnn_tensor *src,
                                  ailo_bool deep_copy, ailo_mnn_tensor **out,
                                  ailo_error *error);
ailo_status
ailo_mnn_tensor_copy_from_host_tensor(ailo_mnn_tensor *self,
                                      const ailo_mnn_tensor *host_tensor,
                                      ailo_bool *out, ailo_error *error);
ailo_status ailo_mnn_tensor_copy_to_host_tensor(const ailo_mnn_tensor *self,
                                                ailo_mnn_tensor *host_tensor,
                                                ailo_bool *out,
                                                ailo_error *error);
ailo_status
ailo_mnn_tensor_create_const_std_vector_int_halide_type_t_void_dimension_type(
    const ailo_mnn_vector_int *shape, const ailo_mnn_halide_type_t *type,
    void *data, ailo_mnn_tensor_dimension_type dim_type, ailo_mnn_tensor **out,
    ailo_error *error);
ailo_status
ailo_mnn_tensor_create_device_const_std_vector_int_halide_type_t_dimension_type(
    const ailo_mnn_vector_int *shape, const ailo_mnn_halide_type_t *type,
    ailo_mnn_tensor_dimension_type dim_type, ailo_mnn_tensor **out,
    ailo_error *error);
ailo_status ailo_mnn_tensor_create_host_tensor_from_device(
    const ailo_mnn_tensor *device_tensor, ailo_bool copy_data,
    ailo_mnn_tensor **out, ailo_error *error);
ailo_status ailo_mnn_tensor_destroy(ailo_mnn_tensor *tensor, ailo_error *error);
ailo_status ailo_mnn_tensor_device_id(const ailo_mnn_tensor *self,
                                      ailo_u64 *out, ailo_error *error);
ailo_status ailo_mnn_tensor_dimensions(const ailo_mnn_tensor *self, int *out,
                                       ailo_error *error);
ailo_status ailo_mnn_tensor_element_size(const ailo_mnn_tensor *self, int *out,
                                         ailo_error *error);
ailo_status ailo_mnn_tensor_get_device_info(const ailo_mnn_tensor *self,
                                            void *dst, int forward_type,
                                            ailo_bool *out, ailo_error *error);
ailo_status
ailo_mnn_tensor_get_dimension_type(const ailo_mnn_tensor *self,
                                   ailo_mnn_tensor_dimension_type *out,
                                   ailo_error *error);
ailo_status
ailo_mnn_tensor_get_handle_data_type(const ailo_mnn_tensor *self,
                                     ailo_mnn_tensor_handle_data_type *out,
                                     ailo_error *error);
ailo_status ailo_mnn_tensor_get_type(const ailo_mnn_tensor *self,
                                     ailo_mnn_halide_type_t **out,
                                     ailo_error *error);
ailo_status ailo_mnn_tensor_height(const ailo_mnn_tensor *self, int *out,
                                   ailo_error *error);
ailo_status ailo_mnn_tensor_host(const ailo_mnn_tensor *self, void **out,
                                 ailo_error *error);
ailo_status ailo_mnn_tensor_length(const ailo_mnn_tensor *self, int index,
                                   int *out, ailo_error *error);
ailo_status ailo_mnn_tensor_map(ailo_mnn_tensor *self,
                                ailo_mnn_tensor_map_type mtype,
                                ailo_mnn_tensor_dimension_type dtype,
                                void **out, ailo_error *error);
ailo_status ailo_mnn_tensor_print(const ailo_mnn_tensor *self,
                                  ailo_error *error);
ailo_status ailo_mnn_tensor_print_shape(const ailo_mnn_tensor *self,
                                        ailo_error *error);
ailo_status ailo_mnn_tensor_set_device_ptr(ailo_mnn_tensor *self,
                                           const void *device_ptr,
                                           int memory_type, ailo_bool *out,
                                           ailo_error *error);
ailo_status ailo_mnn_tensor_set_length(ailo_mnn_tensor *self, int index,
                                       int length, ailo_error *error);
ailo_status ailo_mnn_tensor_set_stride(ailo_mnn_tensor *self, int index,
                                       int stride, ailo_error *error);
ailo_status ailo_mnn_tensor_set_type(ailo_mnn_tensor *self, int type,
                                     ailo_error *error);
ailo_status ailo_mnn_tensor_shape(const ailo_mnn_tensor *self,
                                  ailo_mnn_vector_int **out, ailo_error *error);
ailo_status ailo_mnn_tensor_size(const ailo_mnn_tensor *self, int *out,
                                 ailo_error *error);
ailo_status ailo_mnn_tensor_stride(const ailo_mnn_tensor *self, int index,
                                   int *out, ailo_error *error);
ailo_status ailo_mnn_tensor_unmap(ailo_mnn_tensor *self,
                                  ailo_mnn_tensor_map_type mtype,
                                  ailo_mnn_tensor_dimension_type dtype,
                                  void *map_ptr, ailo_error *error);
ailo_status ailo_mnn_tensor_usize(const ailo_mnn_tensor *self, size_t *out,
                                  ailo_error *error);
ailo_status ailo_mnn_tensor_wait(ailo_mnn_tensor *self,
                                 ailo_mnn_tensor_map_type mtype,
                                 ailo_bool finish, int *out, ailo_error *error);
ailo_status ailo_mnn_tensor_width(const ailo_mnn_tensor *self, int *out,
                                  ailo_error *error);
ailo_status ailo_mnn_tensor_free(ailo_mnn_tensor *self, ailo_error *error);
ailo_status ailo_mnn_timer_new(ailo_mnn_timer **out, ailo_error *error);
ailo_status ailo_mnn_timer_current(const ailo_mnn_timer *self, ailo_u64 *out,
                                   ailo_error *error);
ailo_status ailo_mnn_timer_duration_in_us(ailo_mnn_timer *self, ailo_u64 *out,
                                          ailo_error *error);
ailo_status ailo_mnn_timer_reset(ailo_mnn_timer *self, ailo_error *error);
ailo_status ailo_mnn_timer_free(ailo_mnn_timer *self, ailo_error *error);
ailo_status ailo_mnn_get_version(const char **out, ailo_error *error);
ailo_status
ailo_mnn_halide_dimension_t_new_default(ailo_mnn_halide_dimension_t **out,
                                        ailo_error *error);
ailo_status ailo_mnn_halide_dimension_t_new_int32_t_int32_t_int32_t_uint32_t(
    ailo_i32 m, ailo_i32 e, ailo_i32 s, ailo_u32 f,
    ailo_mnn_halide_dimension_t **out, ailo_error *error);
ailo_status
ailo_mnn_halide_dimension_t_not_equal(const ailo_mnn_halide_dimension_t *self,
                                      const ailo_mnn_halide_dimension_t *other,
                                      ailo_bool *out, ailo_error *error);
ailo_status
ailo_mnn_halide_dimension_t_equal(const ailo_mnn_halide_dimension_t *self,
                                  const ailo_mnn_halide_dimension_t *other,
                                  ailo_bool *out, ailo_error *error);
ailo_status ailo_mnn_halide_type_of_bool(ailo_mnn_halide_type_t **out,
                                         ailo_error *error);
ailo_status ailo_mnn_halide_type_of_double(ailo_mnn_halide_type_t **out,
                                           ailo_error *error);
ailo_status ailo_mnn_halide_type_of_float(ailo_mnn_halide_type_t **out,
                                          ailo_error *error);
ailo_status ailo_mnn_halide_type_of_int(ailo_mnn_halide_type_t **out,
                                        ailo_error *error);
ailo_status ailo_mnn_halide_type_of_long(ailo_mnn_halide_type_t **out,
                                         ailo_error *error);
ailo_status ailo_mnn_halide_type_of_short(ailo_mnn_halide_type_t **out,
                                          ailo_error *error);
ailo_status ailo_mnn_halide_type_of_signed_char(ailo_mnn_halide_type_t **out,
                                                ailo_error *error);
ailo_status ailo_mnn_halide_type_of_unsigned_char(ailo_mnn_halide_type_t **out,
                                                  ailo_error *error);
ailo_status ailo_mnn_halide_type_of_unsigned_int(ailo_mnn_halide_type_t **out,
                                                 ailo_error *error);
ailo_status ailo_mnn_halide_type_of_unsigned_long(ailo_mnn_halide_type_t **out,
                                                  ailo_error *error);
ailo_status ailo_mnn_halide_type_of_unsigned_short(ailo_mnn_halide_type_t **out,
                                                   ailo_error *error);
ailo_status ailo_mnn_halide_type_of_pointer(ailo_mnn_halide_type_t **out,
                                            ailo_error *error);
ailo_status ailo_mnn_halide_type_t_bytes(const ailo_mnn_halide_type_t *self,
                                         int *out, ailo_error *error);
ailo_status ailo_mnn_halide_type_t_new_default(ailo_mnn_halide_type_t **out,
                                               ailo_error *error);
ailo_status ailo_mnn_halide_type_t_new_halide_type_code_t_uint8_t_uint16_t(
    ailo_mnn_halide_type_code_t code, unsigned char bits, unsigned short lanes,
    ailo_mnn_halide_type_t **out, ailo_error *error);
ailo_status
ailo_mnn_halide_type_t_not_equal(const ailo_mnn_halide_type_t *self,
                                 const ailo_mnn_halide_type_t *other,
                                 ailo_bool *out, ailo_error *error);
ailo_status ailo_mnn_halide_type_t_equal(const ailo_mnn_halide_type_t *self,
                                         const ailo_mnn_halide_type_t *other,
                                         ailo_bool *out, ailo_error *error);
ailo_status
ailo_mnn_backend_config_flags_get(const ailo_mnn_backend_config *self,
                                  size_t *out, ailo_error *error);
ailo_status ailo_mnn_backend_config_flags_set(ailo_mnn_backend_config *self,
                                              size_t value, ailo_error *error);
ailo_status
ailo_mnn_backend_config_memory_get(const ailo_mnn_backend_config *self,
                                   ailo_mnn_backend_config_memory_mode *out,
                                   ailo_error *error);
ailo_status
ailo_mnn_backend_config_memory_set(ailo_mnn_backend_config *self,
                                   ailo_mnn_backend_config_memory_mode value,
                                   ailo_error *error);
ailo_status
ailo_mnn_backend_config_power_get(const ailo_mnn_backend_config *self,
                                  ailo_mnn_backend_config_power_mode *out,
                                  ailo_error *error);
ailo_status
ailo_mnn_backend_config_power_set(ailo_mnn_backend_config *self,
                                  ailo_mnn_backend_config_power_mode value,
                                  ailo_error *error);
ailo_status ailo_mnn_backend_config_precision_get(
    const ailo_mnn_backend_config *self,
    ailo_mnn_backend_config_precision_mode *out, ailo_error *error);
ailo_status ailo_mnn_backend_config_precision_set(
    ailo_mnn_backend_config *self, ailo_mnn_backend_config_precision_mode value,
    ailo_error *error);
ailo_status
ailo_mnn_backend_config_shared_context_get(const ailo_mnn_backend_config *self,
                                           void **out, ailo_error *error);
ailo_status
ailo_mnn_backend_config_shared_context_set(ailo_mnn_backend_config *self,
                                           void *value, ailo_error *error);
ailo_status ailo_mnn_cv_image_process_config_dest_format_get(
    const ailo_mnn_cv_image_process_config *self, ailo_mnn_cv_image_format *out,
    ailo_error *error);
ailo_status ailo_mnn_cv_image_process_config_dest_format_set(
    ailo_mnn_cv_image_process_config *self, ailo_mnn_cv_image_format value,
    ailo_error *error);
ailo_status ailo_mnn_cv_image_process_config_filter_type_get(
    const ailo_mnn_cv_image_process_config *self, ailo_mnn_cv_filter *out,
    ailo_error *error);
ailo_status ailo_mnn_cv_image_process_config_filter_type_set(
    ailo_mnn_cv_image_process_config *self, ailo_mnn_cv_filter value,
    ailo_error *error);
ailo_status ailo_mnn_cv_image_process_config_mean_get(
    const ailo_mnn_cv_image_process_config *self, size_t index, float *out,
    ailo_error *error);
ailo_status ailo_mnn_cv_image_process_config_mean_set(
    ailo_mnn_cv_image_process_config *self, size_t index, float value,
    ailo_error *error);
ailo_status ailo_mnn_cv_image_process_config_normal_get(
    const ailo_mnn_cv_image_process_config *self, size_t index, float *out,
    ailo_error *error);
ailo_status ailo_mnn_cv_image_process_config_normal_set(
    ailo_mnn_cv_image_process_config *self, size_t index, float value,
    ailo_error *error);
ailo_status ailo_mnn_cv_image_process_config_source_format_get(
    const ailo_mnn_cv_image_process_config *self, ailo_mnn_cv_image_format *out,
    ailo_error *error);
ailo_status ailo_mnn_cv_image_process_config_source_format_set(
    ailo_mnn_cv_image_process_config *self, ailo_mnn_cv_image_format value,
    ailo_error *error);
ailo_status ailo_mnn_cv_image_process_config_wrap_get(
    const ailo_mnn_cv_image_process_config *self, ailo_mnn_cv_wrap *out,
    ailo_error *error);
ailo_status ailo_mnn_cv_image_process_config_wrap_set(
    ailo_mnn_cv_image_process_config *self, ailo_mnn_cv_wrap value,
    ailo_error *error);
ailo_status ailo_mnn_cv_matrix_k_a_scale_x_get(int *out, ailo_error *error);
ailo_status ailo_mnn_cv_matrix_k_a_scale_y_get(int *out, ailo_error *error);
ailo_status ailo_mnn_cv_matrix_k_a_skew_x_get(int *out, ailo_error *error);
ailo_status ailo_mnn_cv_matrix_k_a_skew_y_get(int *out, ailo_error *error);
ailo_status ailo_mnn_cv_matrix_k_a_trans_x_get(int *out, ailo_error *error);
ailo_status ailo_mnn_cv_matrix_k_a_trans_y_get(int *out, ailo_error *error);
ailo_status ailo_mnn_cv_matrix_k_m_persp0_get(int *out, ailo_error *error);
ailo_status ailo_mnn_cv_matrix_k_m_persp1_get(int *out, ailo_error *error);
ailo_status ailo_mnn_cv_matrix_k_m_persp2_get(int *out, ailo_error *error);
ailo_status ailo_mnn_cv_matrix_k_m_scale_x_get(int *out, ailo_error *error);
ailo_status ailo_mnn_cv_matrix_k_m_scale_y_get(int *out, ailo_error *error);
ailo_status ailo_mnn_cv_matrix_k_m_skew_x_get(int *out, ailo_error *error);
ailo_status ailo_mnn_cv_matrix_k_m_skew_y_get(int *out, ailo_error *error);
ailo_status ailo_mnn_cv_matrix_k_m_trans_x_get(int *out, ailo_error *error);
ailo_status ailo_mnn_cv_matrix_k_m_trans_y_get(int *out, ailo_error *error);
ailo_status ailo_mnn_cv_point_f_x_get(const ailo_mnn_cv_point *self, float *out,
                                      ailo_error *error);
ailo_status ailo_mnn_cv_point_f_x_set(ailo_mnn_cv_point *self, float value,
                                      ailo_error *error);
ailo_status ailo_mnn_cv_point_f_y_get(const ailo_mnn_cv_point *self, float *out,
                                      ailo_error *error);
ailo_status ailo_mnn_cv_point_f_y_set(ailo_mnn_cv_point *self, float value,
                                      ailo_error *error);
ailo_status ailo_mnn_cv_rect_f_bottom_get(const ailo_mnn_cv_rect *self,
                                          float *out, ailo_error *error);
ailo_status ailo_mnn_cv_rect_f_bottom_set(ailo_mnn_cv_rect *self, float value,
                                          ailo_error *error);
ailo_status ailo_mnn_cv_rect_f_left_get(const ailo_mnn_cv_rect *self,
                                        float *out, ailo_error *error);
ailo_status ailo_mnn_cv_rect_f_left_set(ailo_mnn_cv_rect *self, float value,
                                        ailo_error *error);
ailo_status ailo_mnn_cv_rect_f_right_get(const ailo_mnn_cv_rect *self,
                                         float *out, ailo_error *error);
ailo_status ailo_mnn_cv_rect_f_right_set(ailo_mnn_cv_rect *self, float value,
                                         ailo_error *error);
ailo_status ailo_mnn_cv_rect_f_top_get(const ailo_mnn_cv_rect *self, float *out,
                                       ailo_error *error);
ailo_status ailo_mnn_cv_rect_f_top_set(ailo_mnn_cv_rect *self, float value,
                                       ailo_error *error);
ailo_status ailo_mnn_express_executor_requirement_content_need_content_get(
    const ailo_mnn_express_executor_requirement *self,
    const ailo_mnn_vector_ailo_bool **out, ailo_error *error);
ailo_status ailo_mnn_express_executor_requirement_content_need_content_set(
    ailo_mnn_express_executor_requirement *self,
    const ailo_mnn_vector_ailo_bool *value, ailo_error *error);
ailo_status ailo_mnn_express_executor_requirement_shape_need_content_get(
    const ailo_mnn_express_executor_requirement *self,
    const ailo_mnn_vector_ailo_bool **out, ailo_error *error);
ailo_status ailo_mnn_express_executor_requirement_shape_need_content_set(
    ailo_mnn_express_executor_requirement *self,
    const ailo_mnn_vector_ailo_bool *value, ailo_error *error);
ailo_status
ailo_mnn_express_executor_lazy_eval_get(const ailo_mnn_express_executor *self,
                                        ailo_bool *out, ailo_error *error);
ailo_status
ailo_mnn_express_executor_lazy_eval_set(ailo_mnn_express_executor *self,
                                        ailo_bool value, ailo_error *error);
ailo_status ailo_mnn_express_module_backend_info_config_get(
    const ailo_mnn_express_module_backend_info *self,
    ailo_mnn_backend_config **out, ailo_error *error);
ailo_status ailo_mnn_express_module_backend_info_config_set(
    ailo_mnn_express_module_backend_info *self, ailo_mnn_backend_config *value,
    ailo_error *error);
ailo_status ailo_mnn_express_module_backend_info_type_get(
    const ailo_mnn_express_module_backend_info *self,
    ailo_mnn_mnn_forward_type *out, ailo_error *error);
ailo_status ailo_mnn_express_module_backend_info_type_set(
    ailo_mnn_express_module_backend_info *self, ailo_mnn_mnn_forward_type value,
    ailo_error *error);
ailo_status ailo_mnn_express_module_clone_context_p_runtime_manager_get(
    const ailo_mnn_express_module_clone_context *self,
    const ailo_mnn_shared_ptr_express_executor_runtime_manager **out,
    ailo_error *error);
ailo_status ailo_mnn_express_module_clone_context_p_runtime_manager_set(
    ailo_mnn_express_module_clone_context *self,
    const ailo_mnn_shared_ptr_express_executor_runtime_manager *value,
    ailo_error *error);
ailo_status ailo_mnn_express_module_config_backend_get(
    const ailo_mnn_express_module_config *self,
    ailo_mnn_express_module_backend_info **out, ailo_error *error);
ailo_status ailo_mnn_express_module_config_backend_set(
    ailo_mnn_express_module_config *self,
    ailo_mnn_express_module_backend_info *value, ailo_error *error);
ailo_status ailo_mnn_express_module_config_base_get(
    const ailo_mnn_express_module_config *self,
    const ailo_mnn_express_module **out, ailo_error *error);
ailo_status
ailo_mnn_express_module_config_base_set(ailo_mnn_express_module_config *self,
                                        const ailo_mnn_express_module *value,
                                        ailo_error *error);
ailo_status ailo_mnn_express_module_config_dynamic_get(
    const ailo_mnn_express_module_config *self, ailo_bool *out,
    ailo_error *error);
ailo_status
ailo_mnn_express_module_config_dynamic_set(ailo_mnn_express_module_config *self,
                                           ailo_bool value, ailo_error *error);
ailo_status ailo_mnn_express_module_config_rearrange_get(
    const ailo_mnn_express_module_config *self, ailo_bool *out,
    ailo_error *error);
ailo_status ailo_mnn_express_module_config_rearrange_set(
    ailo_mnn_express_module_config *self, ailo_bool value, ailo_error *error);
ailo_status ailo_mnn_express_module_config_shape_mutable_get(
    const ailo_mnn_express_module_config *self, ailo_bool *out,
    ailo_error *error);
ailo_status ailo_mnn_express_module_config_shape_mutable_set(
    ailo_mnn_express_module_config *self, ailo_bool value, ailo_error *error);
ailo_status ailo_mnn_express_module_info_biz_code_get(
    const ailo_mnn_express_module_info *self, const ailo_mnn_string **out,
    ailo_error *error);
ailo_status
ailo_mnn_express_module_info_biz_code_set(ailo_mnn_express_module_info *self,
                                          const ailo_mnn_string *value,
                                          ailo_error *error);
ailo_status ailo_mnn_express_module_info_default_format_get(
    const ailo_mnn_express_module_info *self,
    ailo_mnn_express_dimensionformat *out, ailo_error *error);
ailo_status ailo_mnn_express_module_info_default_format_set(
    ailo_mnn_express_module_info *self, ailo_mnn_express_dimensionformat value,
    ailo_error *error);
ailo_status ailo_mnn_express_module_info_input_names_get(
    const ailo_mnn_express_module_info *self,
    const ailo_mnn_vector_string **out, ailo_error *error);
ailo_status ailo_mnn_express_module_info_input_names_set(
    ailo_mnn_express_module_info *self, const ailo_mnn_vector_string *value,
    ailo_error *error);
ailo_status ailo_mnn_express_module_info_inputs_get(
    const ailo_mnn_express_module_info *self,
    const ailo_mnn_vector_express_variable_info **out, ailo_error *error);
ailo_status ailo_mnn_express_module_info_inputs_set(
    ailo_mnn_express_module_info *self,
    const ailo_mnn_vector_express_variable_info *value, ailo_error *error);
ailo_status ailo_mnn_express_module_info_meta_data_get(
    const ailo_mnn_express_module_info *self,
    const ailo_mnn_map_string_string **out, ailo_error *error);
ailo_status ailo_mnn_express_module_info_meta_data_set(
    ailo_mnn_express_module_info *self, const ailo_mnn_map_string_string *value,
    ailo_error *error);
ailo_status ailo_mnn_express_module_info_output_names_get(
    const ailo_mnn_express_module_info *self,
    const ailo_mnn_vector_string **out, ailo_error *error);
ailo_status ailo_mnn_express_module_info_output_names_set(
    ailo_mnn_express_module_info *self, const ailo_mnn_vector_string *value,
    ailo_error *error);
ailo_status ailo_mnn_express_module_info_run_time_manager_get(
    const ailo_mnn_express_module_info *self,
    const ailo_mnn_shared_ptr_express_executor_runtime_manager **out,
    ailo_error *error);
ailo_status ailo_mnn_express_module_info_run_time_manager_set(
    ailo_mnn_express_module_info *self,
    const ailo_mnn_shared_ptr_express_executor_runtime_manager *value,
    ailo_error *error);
ailo_status
ailo_mnn_express_module_info_uuid_get(const ailo_mnn_express_module_info *self,
                                      const ailo_mnn_string **out,
                                      ailo_error *error);
ailo_status
ailo_mnn_express_module_info_uuid_set(ailo_mnn_express_module_info *self,
                                      const ailo_mnn_string *value,
                                      ailo_error *error);
ailo_status ailo_mnn_express_module_info_version_get(
    const ailo_mnn_express_module_info *self, const ailo_mnn_string **out,
    ailo_error *error);
ailo_status
ailo_mnn_express_module_info_version_set(ailo_mnn_express_module_info *self,
                                         const ailo_mnn_string *value,
                                         ailo_error *error);
ailo_status ailo_mnn_express_optimizer_config_device_get(
    const ailo_mnn_express_optimizer_config *self,
    ailo_mnn_express_optimizer_device *out, ailo_error *error);
ailo_status ailo_mnn_express_optimizer_config_device_set(
    ailo_mnn_express_optimizer_config *self,
    ailo_mnn_express_optimizer_device value, ailo_error *error);
ailo_status ailo_mnn_express_optimizer_config_forward_type_get(
    const ailo_mnn_express_optimizer_config *self,
    ailo_mnn_mnn_forward_type *out, ailo_error *error);
ailo_status ailo_mnn_express_optimizer_config_forward_type_set(
    ailo_mnn_express_optimizer_config *self, ailo_mnn_mnn_forward_type value,
    ailo_error *error);
ailo_status ailo_mnn_express_optimizer_config_num_thread_get(
    const ailo_mnn_express_optimizer_config *self, int *out, ailo_error *error);
ailo_status ailo_mnn_express_optimizer_config_num_thread_set(
    ailo_mnn_express_optimizer_config *self, int value, ailo_error *error);
ailo_status ailo_mnn_express_optimizer_cost_compute_get(
    const ailo_mnn_express_optimizer_cost *self, float *out, ailo_error *error);
ailo_status ailo_mnn_express_optimizer_cost_compute_set(
    ailo_mnn_express_optimizer_cost *self, float value, ailo_error *error);
ailo_status ailo_mnn_express_optimizer_cost_memory_get(
    const ailo_mnn_express_optimizer_cost *self, float *out, ailo_error *error);
ailo_status ailo_mnn_express_optimizer_cost_memory_set(
    ailo_mnn_express_optimizer_cost *self, float value, ailo_error *error);
ailo_status ailo_mnn_express_scope_scoped_content_content_get(
    const ailo_mnn_express_scope_scoped_content *self, void **out,
    ailo_error *error);
ailo_status ailo_mnn_express_scope_scoped_content_content_set(
    ailo_mnn_express_scope_scoped_content *self, void *value,
    ailo_error *error);
ailo_status ailo_mnn_express_scope_scoped_content_scope_name_get(
    const ailo_mnn_express_scope_scoped_content *self,
    const ailo_mnn_string **out, ailo_error *error);
ailo_status ailo_mnn_express_scope_scoped_content_scope_name_set(
    ailo_mnn_express_scope_scoped_content *self, const ailo_mnn_string *value,
    ailo_error *error);
ailo_status
ailo_mnn_express_sub_graph_inputs_get(const ailo_mnn_express_sub_graph *self,
                                      const ailo_mnn_vector_string **out,
                                      ailo_error *error);
ailo_status
ailo_mnn_express_sub_graph_inputs_set(ailo_mnn_express_sub_graph *self,
                                      const ailo_mnn_vector_string *value,
                                      ailo_error *error);
ailo_status
ailo_mnn_express_sub_graph_m_get(const ailo_mnn_express_sub_graph *self,
                                 const ailo_mnn_shared_ptr_express_module **out,
                                 ailo_error *error);
ailo_status ailo_mnn_express_sub_graph_m_set(
    ailo_mnn_express_sub_graph *self,
    const ailo_mnn_shared_ptr_express_module *value, ailo_error *error);
ailo_status
ailo_mnn_express_sub_graph_outputs_get(const ailo_mnn_express_sub_graph *self,
                                       const ailo_mnn_vector_string **out,
                                       ailo_error *error);
ailo_status
ailo_mnn_express_sub_graph_outputs_set(ailo_mnn_express_sub_graph *self,
                                       const ailo_mnn_vector_string *value,
                                       ailo_error *error);
ailo_status ailo_mnn_express_variable_info_dim_get(
    const ailo_mnn_express_variable_info *self, const ailo_mnn_vector_int **out,
    ailo_error *error);
ailo_status
ailo_mnn_express_variable_info_dim_set(ailo_mnn_express_variable_info *self,
                                       const ailo_mnn_vector_int *value,
                                       ailo_error *error);
ailo_status ailo_mnn_express_variable_info_order_get(
    const ailo_mnn_express_variable_info *self,
    ailo_mnn_express_dimensionformat *out, ailo_error *error);
ailo_status
ailo_mnn_express_variable_info_order_set(ailo_mnn_express_variable_info *self,
                                         ailo_mnn_express_dimensionformat value,
                                         ailo_error *error);
ailo_status ailo_mnn_express_variable_info_size_get(
    const ailo_mnn_express_variable_info *self, size_t *out, ailo_error *error);
ailo_status
ailo_mnn_express_variable_info_size_set(ailo_mnn_express_variable_info *self,
                                        size_t value, ailo_error *error);
ailo_status ailo_mnn_express_variable_info_type_get(
    const ailo_mnn_express_variable_info *self,
    const ailo_mnn_halide_type_t **out, ailo_error *error);
ailo_status
ailo_mnn_express_variable_info_type_set(ailo_mnn_express_variable_info *self,
                                        const ailo_mnn_halide_type_t *value,
                                        ailo_error *error);
ailo_status ailo_mnn_schedule_config_path_inputs_get(
    const ailo_mnn_schedule_config_path *self,
    const ailo_mnn_vector_string **out, ailo_error *error);
ailo_status
ailo_mnn_schedule_config_path_inputs_set(ailo_mnn_schedule_config_path *self,
                                         const ailo_mnn_vector_string *value,
                                         ailo_error *error);
ailo_status ailo_mnn_schedule_config_path_mode_get(
    const ailo_mnn_schedule_config_path *self,
    ailo_mnn_schedule_config_path_mode *out, ailo_error *error);
ailo_status
ailo_mnn_schedule_config_path_mode_set(ailo_mnn_schedule_config_path *self,
                                       ailo_mnn_schedule_config_path_mode value,
                                       ailo_error *error);
ailo_status ailo_mnn_schedule_config_path_outputs_get(
    const ailo_mnn_schedule_config_path *self,
    const ailo_mnn_vector_string **out, ailo_error *error);
ailo_status
ailo_mnn_schedule_config_path_outputs_set(ailo_mnn_schedule_config_path *self,
                                          const ailo_mnn_vector_string *value,
                                          ailo_error *error);
ailo_status ailo_mnn_schedule_config_backend_config_get(
    const ailo_mnn_schedule_config *self, ailo_mnn_backend_config **out,
    ailo_error *error);
ailo_status
ailo_mnn_schedule_config_backend_config_set(ailo_mnn_schedule_config *self,
                                            ailo_mnn_backend_config *value,
                                            ailo_error *error);
ailo_status
ailo_mnn_schedule_config_backup_type_get(const ailo_mnn_schedule_config *self,
                                         ailo_mnn_mnn_forward_type *out,
                                         ailo_error *error);
ailo_status
ailo_mnn_schedule_config_backup_type_set(ailo_mnn_schedule_config *self,
                                         ailo_mnn_mnn_forward_type value,
                                         ailo_error *error);
ailo_status
ailo_mnn_schedule_config_mode_get(const ailo_mnn_schedule_config *self,
                                  int *out, ailo_error *error);
ailo_status ailo_mnn_schedule_config_mode_set(ailo_mnn_schedule_config *self,
                                              int value, ailo_error *error);
ailo_status
ailo_mnn_schedule_config_num_thread_get(const ailo_mnn_schedule_config *self,
                                        int *out, ailo_error *error);
ailo_status
ailo_mnn_schedule_config_num_thread_set(ailo_mnn_schedule_config *self,
                                        int value, ailo_error *error);
ailo_status
ailo_mnn_schedule_config_path_get(const ailo_mnn_schedule_config *self,
                                  const ailo_mnn_schedule_config_path **out,
                                  ailo_error *error);
ailo_status
ailo_mnn_schedule_config_path_set(ailo_mnn_schedule_config *self,
                                  const ailo_mnn_schedule_config_path *value,
                                  ailo_error *error);
ailo_status
ailo_mnn_schedule_config_save_tensors_get(const ailo_mnn_schedule_config *self,
                                          const ailo_mnn_vector_string **out,
                                          ailo_error *error);
ailo_status
ailo_mnn_schedule_config_save_tensors_set(ailo_mnn_schedule_config *self,
                                          const ailo_mnn_vector_string *value,
                                          ailo_error *error);
ailo_status
ailo_mnn_schedule_config_type_get(const ailo_mnn_schedule_config *self,
                                  ailo_mnn_mnn_forward_type *out,
                                  ailo_error *error);
ailo_status ailo_mnn_schedule_config_type_set(ailo_mnn_schedule_config *self,
                                              ailo_mnn_mnn_forward_type value,
                                              ailo_error *error);
ailo_status ailo_mnn_vulkan_context_i_queue_family_index_get(
    const ailo_mnn_vulkan_context *self, ailo_u32 *out, ailo_error *error);
ailo_status ailo_mnn_vulkan_context_i_queue_family_index_set(
    ailo_mnn_vulkan_context *self, ailo_u32 value, ailo_error *error);
ailo_status
ailo_mnn_vulkan_context_p_device_get(const ailo_mnn_vulkan_context *self,
                                     ailo_mnn_vk_device **out,
                                     ailo_error *error);
ailo_status ailo_mnn_vulkan_context_p_device_set(ailo_mnn_vulkan_context *self,
                                                 ailo_mnn_vk_device *value,
                                                 ailo_error *error);
ailo_status
ailo_mnn_vulkan_context_p_instance_get(const ailo_mnn_vulkan_context *self,
                                       ailo_mnn_vk_instance **out,
                                       ailo_error *error);
ailo_status
ailo_mnn_vulkan_context_p_instance_set(ailo_mnn_vulkan_context *self,
                                       ailo_mnn_vk_instance *value,
                                       ailo_error *error);
ailo_status ailo_mnn_vulkan_context_p_physical_device_get(
    const ailo_mnn_vulkan_context *self, ailo_mnn_vk_physical_device **out,
    ailo_error *error);
ailo_status ailo_mnn_vulkan_context_p_physical_device_set(
    ailo_mnn_vulkan_context *self, ailo_mnn_vk_physical_device *value,
    ailo_error *error);
ailo_status
ailo_mnn_vulkan_context_p_queue_get(const ailo_mnn_vulkan_context *self,
                                    ailo_mnn_vk_queue **out, ailo_error *error);
ailo_status ailo_mnn_vulkan_context_p_queue_set(ailo_mnn_vulkan_context *self,
                                                ailo_mnn_vk_queue *value,
                                                ailo_error *error);
ailo_status ailo_mnn_vulkan_tensor_content_buffer_get(
    const ailo_mnn_vulkan_tensor_content *self, ailo_mnn_vk_buffer **out,
    ailo_error *error);
ailo_status
ailo_mnn_vulkan_tensor_content_buffer_set(ailo_mnn_vulkan_tensor_content *self,
                                          ailo_mnn_vk_buffer *value,
                                          ailo_error *error);
ailo_status ailo_mnn_vulkan_tensor_content_mask_get(
    const ailo_mnn_vulkan_tensor_content *self, ailo_i32 *out,
    ailo_error *error);
ailo_status
ailo_mnn_vulkan_tensor_content_mask_set(ailo_mnn_vulkan_tensor_content *self,
                                        ailo_i32 value, ailo_error *error);
ailo_status ailo_mnn_vulkan_tensor_content_offset_get(
    const ailo_mnn_vulkan_tensor_content *self, ailo_u64 *out,
    ailo_error *error);
ailo_status
ailo_mnn_vulkan_tensor_content_offset_set(ailo_mnn_vulkan_tensor_content *self,
                                          ailo_u64 value, ailo_error *error);
ailo_status ailo_mnn_vulkan_tensor_content_real_type_get(
    const ailo_mnn_vulkan_tensor_content *self,
    const ailo_mnn_halide_type_t **out, ailo_error *error);
ailo_status ailo_mnn_vulkan_tensor_content_real_type_set(
    ailo_mnn_vulkan_tensor_content *self, const ailo_mnn_halide_type_t *value,
    ailo_error *error);
ailo_status ailo_mnn_vulkan_tensor_content_size_get(
    const ailo_mnn_vulkan_tensor_content *self, ailo_u64 *out,
    ailo_error *error);
ailo_status
ailo_mnn_vulkan_tensor_content_size_set(ailo_mnn_vulkan_tensor_content *self,
                                        ailo_u64 value, ailo_error *error);
ailo_status
ailo_mnn_halide_buffer_t_device_get(const ailo_mnn_halide_buffer_t *self,
                                    ailo_u64 *out, ailo_error *error);
ailo_status ailo_mnn_halide_buffer_t_device_set(ailo_mnn_halide_buffer_t *self,
                                                ailo_u64 value,
                                                ailo_error *error);
ailo_status ailo_mnn_halide_buffer_t_device_interface_get(
    const ailo_mnn_halide_buffer_t *self,
    const ailo_mnn_halide_device_interface_t **out, ailo_error *error);
ailo_status ailo_mnn_halide_buffer_t_device_interface_set(
    ailo_mnn_halide_buffer_t *self,
    const ailo_mnn_halide_device_interface_t *value, ailo_error *error);
ailo_status
ailo_mnn_halide_buffer_t_dim_get(const ailo_mnn_halide_buffer_t *self,
                                 ailo_mnn_halide_dimension_t **out,
                                 ailo_error *error);
ailo_status ailo_mnn_halide_buffer_t_dim_set(ailo_mnn_halide_buffer_t *self,
                                             ailo_mnn_halide_dimension_t *value,
                                             ailo_error *error);
ailo_status
ailo_mnn_halide_buffer_t_dimensions_get(const ailo_mnn_halide_buffer_t *self,
                                        ailo_i32 *out, ailo_error *error);
ailo_status
ailo_mnn_halide_buffer_t_dimensions_set(ailo_mnn_halide_buffer_t *self,
                                        ailo_i32 value, ailo_error *error);
ailo_status
ailo_mnn_halide_buffer_t_flags_get(const ailo_mnn_halide_buffer_t *self,
                                   ailo_u64 *out, ailo_error *error);
ailo_status ailo_mnn_halide_buffer_t_flags_set(ailo_mnn_halide_buffer_t *self,
                                               ailo_u64 value,
                                               ailo_error *error);
ailo_status
ailo_mnn_halide_buffer_t_host_get(const ailo_mnn_halide_buffer_t *self,
                                  unsigned char **out, ailo_error *error);
ailo_status ailo_mnn_halide_buffer_t_host_set(ailo_mnn_halide_buffer_t *self,
                                              unsigned char *value,
                                              ailo_error *error);
ailo_status
ailo_mnn_halide_buffer_t_padding_get(const ailo_mnn_halide_buffer_t *self,
                                     void **out, ailo_error *error);
ailo_status ailo_mnn_halide_buffer_t_padding_set(ailo_mnn_halide_buffer_t *self,
                                                 void *value,
                                                 ailo_error *error);
ailo_status
ailo_mnn_halide_buffer_t_type_get(const ailo_mnn_halide_buffer_t *self,
                                  const ailo_mnn_halide_type_t **out,
                                  ailo_error *error);
ailo_status
ailo_mnn_halide_buffer_t_type_set(ailo_mnn_halide_buffer_t *self,
                                  const ailo_mnn_halide_type_t *value,
                                  ailo_error *error);
ailo_status ailo_mnn_halide_device_interface_t_buffer_copy_callback_new(
    ailo_mnn_halide_device_interface_t_buffer_copy_fn function, void *user,
    ailo_mnn_halide_device_interface_t_buffer_copy_callback **out,
    ailo_error *error);
ailo_status ailo_mnn_halide_device_interface_t_buffer_copy_callback_free(
    ailo_mnn_halide_device_interface_t_buffer_copy_callback *self,
    ailo_error *error);
ailo_status ailo_mnn_halide_device_interface_t_buffer_copy_callback_error(
    const ailo_mnn_halide_device_interface_t_buffer_copy_callback *self,
    ailo_status *out, ailo_error *error);
ailo_status ailo_mnn_halide_device_interface_t_buffer_copy_get(
    const ailo_mnn_halide_device_interface_t *self,
    ailo_mnn_halide_device_interface_t_buffer_copy_callback **out,
    ailo_error *error);
ailo_status ailo_mnn_halide_device_interface_t_buffer_copy_set(
    ailo_mnn_halide_device_interface_t *self,
    ailo_mnn_halide_device_interface_t_buffer_copy_callback *value,
    ailo_error *error);
ailo_status ailo_mnn_halide_device_interface_t_buffer_copy_callback_call(
    ailo_mnn_halide_device_interface_t_buffer_copy_callback *self, void *arg1,
    ailo_mnn_halide_buffer_t *arg2,
    const ailo_mnn_halide_device_interface_t *arg3,
    ailo_mnn_halide_buffer_t *arg4, int *out, ailo_error *error);
ailo_status ailo_mnn_halide_device_interface_t_copy_to_device_callback_new(
    ailo_mnn_halide_device_interface_t_copy_to_device_fn function, void *user,
    ailo_mnn_halide_device_interface_t_copy_to_device_callback **out,
    ailo_error *error);
ailo_status ailo_mnn_halide_device_interface_t_copy_to_device_callback_free(
    ailo_mnn_halide_device_interface_t_copy_to_device_callback *self,
    ailo_error *error);
ailo_status ailo_mnn_halide_device_interface_t_copy_to_device_callback_error(
    const ailo_mnn_halide_device_interface_t_copy_to_device_callback *self,
    ailo_status *out, ailo_error *error);
ailo_status ailo_mnn_halide_device_interface_t_copy_to_device_get(
    const ailo_mnn_halide_device_interface_t *self,
    ailo_mnn_halide_device_interface_t_copy_to_device_callback **out,
    ailo_error *error);
ailo_status ailo_mnn_halide_device_interface_t_copy_to_device_set(
    ailo_mnn_halide_device_interface_t *self,
    ailo_mnn_halide_device_interface_t_copy_to_device_callback *value,
    ailo_error *error);
ailo_status ailo_mnn_halide_device_interface_t_copy_to_device_callback_call(
    ailo_mnn_halide_device_interface_t_copy_to_device_callback *self,
    void *arg1, ailo_mnn_halide_buffer_t *arg2,
    const ailo_mnn_halide_device_interface_t *arg3, int *out,
    ailo_error *error);
ailo_status ailo_mnn_halide_device_interface_t_copy_to_host_callback_new(
    ailo_mnn_halide_device_interface_t_copy_to_host_fn function, void *user,
    ailo_mnn_halide_device_interface_t_copy_to_host_callback **out,
    ailo_error *error);
ailo_status ailo_mnn_halide_device_interface_t_copy_to_host_callback_free(
    ailo_mnn_halide_device_interface_t_copy_to_host_callback *self,
    ailo_error *error);
ailo_status ailo_mnn_halide_device_interface_t_copy_to_host_callback_error(
    const ailo_mnn_halide_device_interface_t_copy_to_host_callback *self,
    ailo_status *out, ailo_error *error);
ailo_status ailo_mnn_halide_device_interface_t_copy_to_host_get(
    const ailo_mnn_halide_device_interface_t *self,
    ailo_mnn_halide_device_interface_t_copy_to_host_callback **out,
    ailo_error *error);
ailo_status ailo_mnn_halide_device_interface_t_copy_to_host_set(
    ailo_mnn_halide_device_interface_t *self,
    ailo_mnn_halide_device_interface_t_copy_to_host_callback *value,
    ailo_error *error);
ailo_status ailo_mnn_halide_device_interface_t_copy_to_host_callback_call(
    ailo_mnn_halide_device_interface_t_copy_to_host_callback *self, void *arg1,
    ailo_mnn_halide_buffer_t *arg2, int *out, ailo_error *error);
ailo_status ailo_mnn_halide_device_interface_t_detach_native_callback_new(
    ailo_mnn_halide_device_interface_t_detach_native_fn function, void *user,
    ailo_mnn_halide_device_interface_t_detach_native_callback **out,
    ailo_error *error);
ailo_status ailo_mnn_halide_device_interface_t_detach_native_callback_free(
    ailo_mnn_halide_device_interface_t_detach_native_callback *self,
    ailo_error *error);
ailo_status ailo_mnn_halide_device_interface_t_detach_native_callback_error(
    const ailo_mnn_halide_device_interface_t_detach_native_callback *self,
    ailo_status *out, ailo_error *error);
ailo_status ailo_mnn_halide_device_interface_t_detach_native_get(
    const ailo_mnn_halide_device_interface_t *self,
    ailo_mnn_halide_device_interface_t_detach_native_callback **out,
    ailo_error *error);
ailo_status ailo_mnn_halide_device_interface_t_detach_native_set(
    ailo_mnn_halide_device_interface_t *self,
    ailo_mnn_halide_device_interface_t_detach_native_callback *value,
    ailo_error *error);
ailo_status ailo_mnn_halide_device_interface_t_detach_native_callback_call(
    ailo_mnn_halide_device_interface_t_detach_native_callback *self, void *arg1,
    ailo_mnn_halide_buffer_t *arg2, int *out, ailo_error *error);
ailo_status
ailo_mnn_halide_device_interface_t_device_and_host_free_callback_new(
    ailo_mnn_halide_device_interface_t_device_and_host_free_fn function,
    void *user,
    ailo_mnn_halide_device_interface_t_device_and_host_free_callback **out,
    ailo_error *error);
ailo_status
ailo_mnn_halide_device_interface_t_device_and_host_free_callback_free(
    ailo_mnn_halide_device_interface_t_device_and_host_free_callback *self,
    ailo_error *error);
ailo_status
ailo_mnn_halide_device_interface_t_device_and_host_free_callback_error(
    const ailo_mnn_halide_device_interface_t_device_and_host_free_callback
        *self,
    ailo_status *out, ailo_error *error);
ailo_status ailo_mnn_halide_device_interface_t_device_and_host_free_get(
    const ailo_mnn_halide_device_interface_t *self,
    ailo_mnn_halide_device_interface_t_device_and_host_free_callback **out,
    ailo_error *error);
ailo_status ailo_mnn_halide_device_interface_t_device_and_host_free_set(
    ailo_mnn_halide_device_interface_t *self,
    ailo_mnn_halide_device_interface_t_device_and_host_free_callback *value,
    ailo_error *error);
ailo_status
ailo_mnn_halide_device_interface_t_device_and_host_free_callback_call(
    ailo_mnn_halide_device_interface_t_device_and_host_free_callback *self,
    void *arg1, ailo_mnn_halide_buffer_t *arg2, int *out, ailo_error *error);
ailo_status
ailo_mnn_halide_device_interface_t_device_and_host_malloc_callback_new(
    ailo_mnn_halide_device_interface_t_device_and_host_malloc_fn function,
    void *user,
    ailo_mnn_halide_device_interface_t_device_and_host_malloc_callback **out,
    ailo_error *error);
ailo_status
ailo_mnn_halide_device_interface_t_device_and_host_malloc_callback_free(
    ailo_mnn_halide_device_interface_t_device_and_host_malloc_callback *self,
    ailo_error *error);
ailo_status
ailo_mnn_halide_device_interface_t_device_and_host_malloc_callback_error(
    const ailo_mnn_halide_device_interface_t_device_and_host_malloc_callback
        *self,
    ailo_status *out, ailo_error *error);
ailo_status ailo_mnn_halide_device_interface_t_device_and_host_malloc_get(
    const ailo_mnn_halide_device_interface_t *self,
    ailo_mnn_halide_device_interface_t_device_and_host_malloc_callback **out,
    ailo_error *error);
ailo_status ailo_mnn_halide_device_interface_t_device_and_host_malloc_set(
    ailo_mnn_halide_device_interface_t *self,
    ailo_mnn_halide_device_interface_t_device_and_host_malloc_callback *value,
    ailo_error *error);
ailo_status
ailo_mnn_halide_device_interface_t_device_and_host_malloc_callback_call(
    ailo_mnn_halide_device_interface_t_device_and_host_malloc_callback *self,
    void *arg1, ailo_mnn_halide_buffer_t *arg2,
    const ailo_mnn_halide_device_interface_t *arg3, int *out,
    ailo_error *error);
ailo_status ailo_mnn_halide_device_interface_t_device_crop_callback_new(
    ailo_mnn_halide_device_interface_t_device_crop_fn function, void *user,
    ailo_mnn_halide_device_interface_t_device_crop_callback **out,
    ailo_error *error);
ailo_status ailo_mnn_halide_device_interface_t_device_crop_callback_free(
    ailo_mnn_halide_device_interface_t_device_crop_callback *self,
    ailo_error *error);
ailo_status ailo_mnn_halide_device_interface_t_device_crop_callback_error(
    const ailo_mnn_halide_device_interface_t_device_crop_callback *self,
    ailo_status *out, ailo_error *error);
ailo_status ailo_mnn_halide_device_interface_t_device_crop_get(
    const ailo_mnn_halide_device_interface_t *self,
    ailo_mnn_halide_device_interface_t_device_crop_callback **out,
    ailo_error *error);
ailo_status ailo_mnn_halide_device_interface_t_device_crop_set(
    ailo_mnn_halide_device_interface_t *self,
    ailo_mnn_halide_device_interface_t_device_crop_callback *value,
    ailo_error *error);
ailo_status ailo_mnn_halide_device_interface_t_device_crop_callback_call(
    ailo_mnn_halide_device_interface_t_device_crop_callback *self, void *arg1,
    const ailo_mnn_halide_buffer_t *arg2, ailo_mnn_halide_buffer_t *arg3,
    int *out, ailo_error *error);
ailo_status ailo_mnn_halide_device_interface_t_device_free_callback_new(
    ailo_mnn_halide_device_interface_t_device_free_fn function, void *user,
    ailo_mnn_halide_device_interface_t_device_free_callback **out,
    ailo_error *error);
ailo_status ailo_mnn_halide_device_interface_t_device_free_callback_free(
    ailo_mnn_halide_device_interface_t_device_free_callback *self,
    ailo_error *error);
ailo_status ailo_mnn_halide_device_interface_t_device_free_callback_error(
    const ailo_mnn_halide_device_interface_t_device_free_callback *self,
    ailo_status *out, ailo_error *error);
ailo_status ailo_mnn_halide_device_interface_t_device_free_get(
    const ailo_mnn_halide_device_interface_t *self,
    ailo_mnn_halide_device_interface_t_device_free_callback **out,
    ailo_error *error);
ailo_status ailo_mnn_halide_device_interface_t_device_free_set(
    ailo_mnn_halide_device_interface_t *self,
    ailo_mnn_halide_device_interface_t_device_free_callback *value,
    ailo_error *error);
ailo_status ailo_mnn_halide_device_interface_t_device_free_callback_call(
    ailo_mnn_halide_device_interface_t_device_free_callback *self, void *arg1,
    ailo_mnn_halide_buffer_t *arg2, int *out, ailo_error *error);
ailo_status ailo_mnn_halide_device_interface_t_device_malloc_callback_new(
    ailo_mnn_halide_device_interface_t_device_malloc_fn function, void *user,
    ailo_mnn_halide_device_interface_t_device_malloc_callback **out,
    ailo_error *error);
ailo_status ailo_mnn_halide_device_interface_t_device_malloc_callback_free(
    ailo_mnn_halide_device_interface_t_device_malloc_callback *self,
    ailo_error *error);
ailo_status ailo_mnn_halide_device_interface_t_device_malloc_callback_error(
    const ailo_mnn_halide_device_interface_t_device_malloc_callback *self,
    ailo_status *out, ailo_error *error);
ailo_status ailo_mnn_halide_device_interface_t_device_malloc_get(
    const ailo_mnn_halide_device_interface_t *self,
    ailo_mnn_halide_device_interface_t_device_malloc_callback **out,
    ailo_error *error);
ailo_status ailo_mnn_halide_device_interface_t_device_malloc_set(
    ailo_mnn_halide_device_interface_t *self,
    ailo_mnn_halide_device_interface_t_device_malloc_callback *value,
    ailo_error *error);
ailo_status ailo_mnn_halide_device_interface_t_device_malloc_callback_call(
    ailo_mnn_halide_device_interface_t_device_malloc_callback *self, void *arg1,
    ailo_mnn_halide_buffer_t *arg2,
    const ailo_mnn_halide_device_interface_t *arg3, int *out,
    ailo_error *error);
ailo_status ailo_mnn_halide_device_interface_t_device_release_callback_new(
    ailo_mnn_halide_device_interface_t_device_release_fn function, void *user,
    ailo_mnn_halide_device_interface_t_device_release_callback **out,
    ailo_error *error);
ailo_status ailo_mnn_halide_device_interface_t_device_release_callback_free(
    ailo_mnn_halide_device_interface_t_device_release_callback *self,
    ailo_error *error);
ailo_status ailo_mnn_halide_device_interface_t_device_release_callback_error(
    const ailo_mnn_halide_device_interface_t_device_release_callback *self,
    ailo_status *out, ailo_error *error);
ailo_status ailo_mnn_halide_device_interface_t_device_release_get(
    const ailo_mnn_halide_device_interface_t *self,
    ailo_mnn_halide_device_interface_t_device_release_callback **out,
    ailo_error *error);
ailo_status ailo_mnn_halide_device_interface_t_device_release_set(
    ailo_mnn_halide_device_interface_t *self,
    ailo_mnn_halide_device_interface_t_device_release_callback *value,
    ailo_error *error);
ailo_status ailo_mnn_halide_device_interface_t_device_release_callback_call(
    ailo_mnn_halide_device_interface_t_device_release_callback *self,
    void *arg1, const ailo_mnn_halide_device_interface_t *arg2,
    ailo_error *error);
ailo_status ailo_mnn_halide_device_interface_t_device_release_crop_callback_new(
    ailo_mnn_halide_device_interface_t_device_release_crop_fn function,
    void *user,
    ailo_mnn_halide_device_interface_t_device_release_crop_callback **out,
    ailo_error *error);
ailo_status
ailo_mnn_halide_device_interface_t_device_release_crop_callback_free(
    ailo_mnn_halide_device_interface_t_device_release_crop_callback *self,
    ailo_error *error);
ailo_status
ailo_mnn_halide_device_interface_t_device_release_crop_callback_error(
    const ailo_mnn_halide_device_interface_t_device_release_crop_callback *self,
    ailo_status *out, ailo_error *error);
ailo_status ailo_mnn_halide_device_interface_t_device_release_crop_get(
    const ailo_mnn_halide_device_interface_t *self,
    ailo_mnn_halide_device_interface_t_device_release_crop_callback **out,
    ailo_error *error);
ailo_status ailo_mnn_halide_device_interface_t_device_release_crop_set(
    ailo_mnn_halide_device_interface_t *self,
    ailo_mnn_halide_device_interface_t_device_release_crop_callback *value,
    ailo_error *error);
ailo_status
ailo_mnn_halide_device_interface_t_device_release_crop_callback_call(
    ailo_mnn_halide_device_interface_t_device_release_crop_callback *self,
    void *arg1, ailo_mnn_halide_buffer_t *arg2, int *out, ailo_error *error);
ailo_status ailo_mnn_halide_device_interface_t_device_sync_callback_new(
    ailo_mnn_halide_device_interface_t_device_sync_fn function, void *user,
    ailo_mnn_halide_device_interface_t_device_sync_callback **out,
    ailo_error *error);
ailo_status ailo_mnn_halide_device_interface_t_device_sync_callback_free(
    ailo_mnn_halide_device_interface_t_device_sync_callback *self,
    ailo_error *error);
ailo_status ailo_mnn_halide_device_interface_t_device_sync_callback_error(
    const ailo_mnn_halide_device_interface_t_device_sync_callback *self,
    ailo_status *out, ailo_error *error);
ailo_status ailo_mnn_halide_device_interface_t_device_sync_get(
    const ailo_mnn_halide_device_interface_t *self,
    ailo_mnn_halide_device_interface_t_device_sync_callback **out,
    ailo_error *error);
ailo_status ailo_mnn_halide_device_interface_t_device_sync_set(
    ailo_mnn_halide_device_interface_t *self,
    ailo_mnn_halide_device_interface_t_device_sync_callback *value,
    ailo_error *error);
ailo_status ailo_mnn_halide_device_interface_t_device_sync_callback_call(
    ailo_mnn_halide_device_interface_t_device_sync_callback *self, void *arg1,
    ailo_mnn_halide_buffer_t *arg2, int *out, ailo_error *error);
ailo_status ailo_mnn_halide_device_interface_t_impl_get(
    const ailo_mnn_halide_device_interface_t *self,
    const ailo_mnn_halide_device_interface_impl_t **out, ailo_error *error);
ailo_status ailo_mnn_halide_device_interface_t_impl_set(
    ailo_mnn_halide_device_interface_t *self,
    const ailo_mnn_halide_device_interface_impl_t *value, ailo_error *error);
ailo_status ailo_mnn_halide_device_interface_t_wrap_native_callback_new(
    ailo_mnn_halide_device_interface_t_wrap_native_fn function, void *user,
    ailo_mnn_halide_device_interface_t_wrap_native_callback **out,
    ailo_error *error);
ailo_status ailo_mnn_halide_device_interface_t_wrap_native_callback_free(
    ailo_mnn_halide_device_interface_t_wrap_native_callback *self,
    ailo_error *error);
ailo_status ailo_mnn_halide_device_interface_t_wrap_native_callback_error(
    const ailo_mnn_halide_device_interface_t_wrap_native_callback *self,
    ailo_status *out, ailo_error *error);
ailo_status ailo_mnn_halide_device_interface_t_wrap_native_get(
    const ailo_mnn_halide_device_interface_t *self,
    ailo_mnn_halide_device_interface_t_wrap_native_callback **out,
    ailo_error *error);
ailo_status ailo_mnn_halide_device_interface_t_wrap_native_set(
    ailo_mnn_halide_device_interface_t *self,
    ailo_mnn_halide_device_interface_t_wrap_native_callback *value,
    ailo_error *error);
ailo_status ailo_mnn_halide_device_interface_t_wrap_native_callback_call(
    ailo_mnn_halide_device_interface_t_wrap_native_callback *self, void *arg1,
    ailo_mnn_halide_buffer_t *arg2, ailo_u64 arg3,
    const ailo_mnn_halide_device_interface_t *arg4, int *out,
    ailo_error *error);
ailo_status
ailo_mnn_halide_dimension_t_extent_get(const ailo_mnn_halide_dimension_t *self,
                                       ailo_i32 *out, ailo_error *error);
ailo_status
ailo_mnn_halide_dimension_t_extent_set(ailo_mnn_halide_dimension_t *self,
                                       ailo_i32 value, ailo_error *error);
ailo_status
ailo_mnn_halide_dimension_t_flags_get(const ailo_mnn_halide_dimension_t *self,
                                      ailo_u32 *out, ailo_error *error);
ailo_status
ailo_mnn_halide_dimension_t_flags_set(ailo_mnn_halide_dimension_t *self,
                                      ailo_u32 value, ailo_error *error);
ailo_status
ailo_mnn_halide_dimension_t_min_get(const ailo_mnn_halide_dimension_t *self,
                                    ailo_i32 *out, ailo_error *error);
ailo_status
ailo_mnn_halide_dimension_t_min_set(ailo_mnn_halide_dimension_t *self,
                                    ailo_i32 value, ailo_error *error);
ailo_status
ailo_mnn_halide_dimension_t_stride_get(const ailo_mnn_halide_dimension_t *self,
                                       ailo_i32 *out, ailo_error *error);
ailo_status
ailo_mnn_halide_dimension_t_stride_set(ailo_mnn_halide_dimension_t *self,
                                       ailo_i32 value, ailo_error *error);
ailo_status ailo_mnn_halide_type_t_bits_get(const ailo_mnn_halide_type_t *self,
                                            unsigned char *out,
                                            ailo_error *error);
ailo_status ailo_mnn_halide_type_t_bits_set(ailo_mnn_halide_type_t *self,
                                            unsigned char value,
                                            ailo_error *error);
ailo_status ailo_mnn_halide_type_t_code_get(const ailo_mnn_halide_type_t *self,
                                            ailo_mnn_halide_type_code_t *out,
                                            ailo_error *error);
ailo_status ailo_mnn_halide_type_t_code_set(ailo_mnn_halide_type_t *self,
                                            ailo_mnn_halide_type_code_t value,
                                            ailo_error *error);
ailo_status ailo_mnn_halide_type_t_lanes_get(const ailo_mnn_halide_type_t *self,
                                             unsigned short *out,
                                             ailo_error *error);
ailo_status ailo_mnn_halide_type_t_lanes_set(ailo_mnn_halide_type_t *self,
                                             unsigned short value,
                                             ailo_error *error);
ailo_status ailo_mnn_backend_config_new(ailo_mnn_backend_config **out,
                                        ailo_error *error);
ailo_status ailo_mnn_backend_config_free(ailo_mnn_backend_config *self,
                                         ailo_error *error);
ailo_status
ailo_mnn_cv_image_process_config_new(ailo_mnn_cv_image_process_config **out,
                                     ailo_error *error);
ailo_status
ailo_mnn_cv_image_process_config_free(ailo_mnn_cv_image_process_config *self,
                                      ailo_error *error);
ailo_status ailo_mnn_cv_matrix_free(ailo_mnn_cv_matrix *self,
                                    ailo_error *error);
ailo_status ailo_mnn_cv_point_new(ailo_mnn_cv_point **out, ailo_error *error);
ailo_status ailo_mnn_cv_point_free(ailo_mnn_cv_point *self, ailo_error *error);
ailo_status ailo_mnn_cv_rect_new(ailo_mnn_cv_rect **out, ailo_error *error);
ailo_status ailo_mnn_cv_rect_free(ailo_mnn_cv_rect *self, ailo_error *error);
ailo_status ailo_mnn_express_executor_requirement_new(
    ailo_mnn_express_executor_requirement **out, ailo_error *error);
ailo_status ailo_mnn_express_executor_requirement_free(
    ailo_mnn_express_executor_requirement *self, ailo_error *error);
ailo_status ailo_mnn_express_module_backend_info_new(
    ailo_mnn_express_module_backend_info **out, ailo_error *error);
ailo_status ailo_mnn_express_module_backend_info_free(
    ailo_mnn_express_module_backend_info *self, ailo_error *error);
ailo_status ailo_mnn_express_module_clone_context_new(
    ailo_mnn_express_module_clone_context **out, ailo_error *error);
ailo_status ailo_mnn_express_module_clone_context_free(
    ailo_mnn_express_module_clone_context *self, ailo_error *error);
ailo_status
ailo_mnn_express_module_config_new(ailo_mnn_express_module_config **out,
                                   ailo_error *error);
ailo_status
ailo_mnn_express_module_config_free(ailo_mnn_express_module_config *self,
                                    ailo_error *error);
ailo_status ailo_mnn_express_module_info_new(ailo_mnn_express_module_info **out,
                                             ailo_error *error);
ailo_status
ailo_mnn_express_module_info_free(ailo_mnn_express_module_info *self,
                                  ailo_error *error);
ailo_status
ailo_mnn_express_optimizer_config_new(ailo_mnn_express_optimizer_config **out,
                                      ailo_error *error);
ailo_status
ailo_mnn_express_optimizer_config_free(ailo_mnn_express_optimizer_config *self,
                                       ailo_error *error);
ailo_status
ailo_mnn_express_optimizer_cost_new(ailo_mnn_express_optimizer_cost **out,
                                    ailo_error *error);
ailo_status
ailo_mnn_express_optimizer_cost_free(ailo_mnn_express_optimizer_cost *self,
                                     ailo_error *error);
ailo_status ailo_mnn_express_scope_scoped_content_new(
    ailo_mnn_express_scope_scoped_content **out, ailo_error *error);
ailo_status ailo_mnn_express_scope_scoped_content_free(
    ailo_mnn_express_scope_scoped_content *self, ailo_error *error);
ailo_status ailo_mnn_express_sub_graph_new(ailo_mnn_express_sub_graph **out,
                                           ailo_error *error);
ailo_status ailo_mnn_express_sub_graph_free(ailo_mnn_express_sub_graph *self,
                                            ailo_error *error);
ailo_status ailo_mnn_express_variable_free(ailo_mnn_express_variable *self,
                                           ailo_error *error);
ailo_status
ailo_mnn_express_variable_info_new(ailo_mnn_express_variable_info **out,
                                   ailo_error *error);
ailo_status
ailo_mnn_express_variable_info_free(ailo_mnn_express_variable_info *self,
                                    ailo_error *error);
ailo_status ailo_mnn_schedule_config_new(ailo_mnn_schedule_config **out,
                                         ailo_error *error);
ailo_status ailo_mnn_schedule_config_free(ailo_mnn_schedule_config *self,
                                          ailo_error *error);
ailo_status
ailo_mnn_schedule_config_path_new(ailo_mnn_schedule_config_path **out,
                                  ailo_error *error);
ailo_status
ailo_mnn_schedule_config_path_free(ailo_mnn_schedule_config_path *self,
                                   ailo_error *error);
ailo_status ailo_mnn_vulkan_context_new(ailo_mnn_vulkan_context **out,
                                        ailo_error *error);
ailo_status ailo_mnn_vulkan_context_free(ailo_mnn_vulkan_context *self,
                                         ailo_error *error);
ailo_status
ailo_mnn_vulkan_tensor_content_new(ailo_mnn_vulkan_tensor_content **out,
                                   ailo_error *error);
ailo_status
ailo_mnn_vulkan_tensor_content_free(ailo_mnn_vulkan_tensor_content *self,
                                    ailo_error *error);
ailo_status ailo_mnn_halide_buffer_t_new(ailo_mnn_halide_buffer_t **out,
                                         ailo_error *error);
ailo_status ailo_mnn_halide_buffer_t_free(ailo_mnn_halide_buffer_t *self,
                                          ailo_error *error);
ailo_status
ailo_mnn_halide_device_interface_t_new(ailo_mnn_halide_device_interface_t **out,
                                       ailo_error *error);
ailo_status ailo_mnn_halide_device_interface_t_free(
    ailo_mnn_halide_device_interface_t *self, ailo_error *error);
ailo_status ailo_mnn_halide_dimension_t_free(ailo_mnn_halide_dimension_t *self,
                                             ailo_error *error);
ailo_status ailo_mnn_halide_type_t_free(ailo_mnn_halide_type_t *self,
                                        ailo_error *error);
ailo_status ailo_mnn_cv_point_array_new(size_t length, ailo_mnn_cv_point **out,
                                        ailo_error *error);
ailo_status ailo_mnn_cv_point_array_free(ailo_mnn_cv_point *self,
                                         ailo_error *error);
ailo_status ailo_mnn_cv_point_array_at(ailo_mnn_cv_point *self, size_t length,
                                       size_t index, ailo_mnn_cv_point **out,
                                       ailo_error *error);
ailo_status ailo_mnn_cv_point_array_const_at(const ailo_mnn_cv_point *self,
                                             size_t length, size_t index,
                                             const ailo_mnn_cv_point **out,
                                             ailo_error *error);
ailo_status ailo_mnn_halide_dimension_t_array_new(
    size_t length, ailo_mnn_halide_dimension_t **out, ailo_error *error);
ailo_status
ailo_mnn_halide_dimension_t_array_free(ailo_mnn_halide_dimension_t *self,
                                       ailo_error *error);
ailo_status ailo_mnn_halide_dimension_t_array_at(
    ailo_mnn_halide_dimension_t *self, size_t length, size_t index,
    ailo_mnn_halide_dimension_t **out, ailo_error *error);
ailo_status ailo_mnn_halide_dimension_t_array_const_at(
    const ailo_mnn_halide_dimension_t *self, size_t length, size_t index,
    const ailo_mnn_halide_dimension_t **out, ailo_error *error);
ailo_status
ailo_mnn_vector_schedule_config_new(ailo_mnn_vector_schedule_config **out,
                                    ailo_error *error);
ailo_status
ailo_mnn_vector_schedule_config_free(ailo_mnn_vector_schedule_config *self,
                                     ailo_error *error);
ailo_status ailo_mnn_vector_schedule_config_size(
    const ailo_mnn_vector_schedule_config *self, size_t *out,
    ailo_error *error);
ailo_status
ailo_mnn_vector_schedule_config_clear(ailo_mnn_vector_schedule_config *self,
                                      ailo_error *error);
ailo_status
ailo_mnn_vector_schedule_config_push(ailo_mnn_vector_schedule_config *self,
                                     const ailo_mnn_schedule_config *element,
                                     ailo_error *error);
ailo_status ailo_mnn_vector_schedule_config_get(
    const ailo_mnn_vector_schedule_config *self, size_t index,
    ailo_mnn_schedule_config **out, ailo_error *error);
ailo_status ailo_mnn_vector_schedule_config_set(
    ailo_mnn_vector_schedule_config *self, size_t index,
    const ailo_mnn_schedule_config *element, ailo_error *error);
ailo_status
ailo_mnn_vector_mnn_forward_type_new(ailo_mnn_vector_mnn_forward_type **out,
                                     ailo_error *error);
ailo_status
ailo_mnn_vector_mnn_forward_type_free(ailo_mnn_vector_mnn_forward_type *self,
                                      ailo_error *error);
ailo_status ailo_mnn_vector_mnn_forward_type_size(
    const ailo_mnn_vector_mnn_forward_type *self, size_t *out,
    ailo_error *error);
ailo_status
ailo_mnn_vector_mnn_forward_type_clear(ailo_mnn_vector_mnn_forward_type *self,
                                       ailo_error *error);
ailo_status
ailo_mnn_vector_mnn_forward_type_push(ailo_mnn_vector_mnn_forward_type *self,
                                      ailo_mnn_mnn_forward_type element,
                                      ailo_error *error);
ailo_status ailo_mnn_vector_mnn_forward_type_get(
    const ailo_mnn_vector_mnn_forward_type *self, size_t index,
    ailo_mnn_mnn_forward_type *out, ailo_error *error);
ailo_status ailo_mnn_vector_mnn_forward_type_set(
    ailo_mnn_vector_mnn_forward_type *self, size_t index,
    ailo_mnn_mnn_forward_type element, ailo_error *error);
ailo_status ailo_mnn_vector_ailo_bool_new(ailo_mnn_vector_ailo_bool **out,
                                          ailo_error *error);
ailo_status ailo_mnn_vector_ailo_bool_free(ailo_mnn_vector_ailo_bool *self,
                                           ailo_error *error);
ailo_status
ailo_mnn_vector_ailo_bool_size(const ailo_mnn_vector_ailo_bool *self,
                               size_t *out, ailo_error *error);
ailo_status ailo_mnn_vector_ailo_bool_clear(ailo_mnn_vector_ailo_bool *self,
                                            ailo_error *error);
ailo_status ailo_mnn_vector_ailo_bool_push(ailo_mnn_vector_ailo_bool *self,
                                           ailo_bool element,
                                           ailo_error *error);
ailo_status ailo_mnn_vector_ailo_bool_get(const ailo_mnn_vector_ailo_bool *self,
                                          size_t index, ailo_bool *out,
                                          ailo_error *error);
ailo_status ailo_mnn_vector_ailo_bool_set(ailo_mnn_vector_ailo_bool *self,
                                          size_t index, ailo_bool element,
                                          ailo_error *error);
ailo_status ailo_mnn_shared_ptr_express_executor_activation_new(
    ailo_mnn_shared_ptr_express_executor_activation **out, ailo_error *error);
ailo_status ailo_mnn_shared_ptr_express_executor_activation_free(
    ailo_mnn_shared_ptr_express_executor_activation *self, ailo_error *error);
ailo_status ailo_mnn_shared_ptr_express_executor_activation_copy(
    const ailo_mnn_shared_ptr_express_executor_activation *self,
    ailo_mnn_shared_ptr_express_executor_activation **out, ailo_error *error);
ailo_status ailo_mnn_shared_ptr_express_executor_activation_get(
    const ailo_mnn_shared_ptr_express_executor_activation *self,
    ailo_mnn_express_executor_activation **out, ailo_error *error);
ailo_status ailo_mnn_shared_ptr_express_executor_sub_graph_new(
    ailo_mnn_shared_ptr_express_executor_sub_graph **out, ailo_error *error);
ailo_status ailo_mnn_shared_ptr_express_executor_sub_graph_free(
    ailo_mnn_shared_ptr_express_executor_sub_graph *self, ailo_error *error);
ailo_status ailo_mnn_shared_ptr_express_executor_sub_graph_copy(
    const ailo_mnn_shared_ptr_express_executor_sub_graph *self,
    ailo_mnn_shared_ptr_express_executor_sub_graph **out, ailo_error *error);
ailo_status ailo_mnn_shared_ptr_express_executor_sub_graph_get(
    const ailo_mnn_shared_ptr_express_executor_sub_graph *self,
    ailo_mnn_express_executor_sub_graph **out, ailo_error *error);
ailo_status
ailo_mnn_shared_ptr_express_expr_new(ailo_mnn_shared_ptr_express_expr **out,
                                     ailo_error *error);
ailo_status
ailo_mnn_shared_ptr_express_expr_free(ailo_mnn_shared_ptr_express_expr *self,
                                      ailo_error *error);
ailo_status ailo_mnn_shared_ptr_express_expr_copy(
    const ailo_mnn_shared_ptr_express_expr *self,
    ailo_mnn_shared_ptr_express_expr **out, ailo_error *error);
ailo_status ailo_mnn_shared_ptr_express_expr_get(
    const ailo_mnn_shared_ptr_express_expr *self, ailo_mnn_express_expr **out,
    ailo_error *error);
ailo_status ailo_mnn_shared_ptr_express_executor_new(
    ailo_mnn_shared_ptr_express_executor **out, ailo_error *error);
ailo_status ailo_mnn_shared_ptr_express_executor_free(
    ailo_mnn_shared_ptr_express_executor *self, ailo_error *error);
ailo_status ailo_mnn_shared_ptr_express_executor_copy(
    const ailo_mnn_shared_ptr_express_executor *self,
    ailo_mnn_shared_ptr_express_executor **out, ailo_error *error);
ailo_status ailo_mnn_shared_ptr_express_executor_get(
    const ailo_mnn_shared_ptr_express_executor *self,
    ailo_mnn_express_executor **out, ailo_error *error);
ailo_status ailo_mnn_shared_ptr_runtime_new(ailo_mnn_shared_ptr_runtime **out,
                                            ailo_error *error);
ailo_status ailo_mnn_shared_ptr_runtime_free(ailo_mnn_shared_ptr_runtime *self,
                                             ailo_error *error);
ailo_status
ailo_mnn_shared_ptr_runtime_copy(const ailo_mnn_shared_ptr_runtime *self,
                                 ailo_mnn_shared_ptr_runtime **out,
                                 ailo_error *error);
ailo_status
ailo_mnn_shared_ptr_runtime_get(const ailo_mnn_shared_ptr_runtime *self,
                                ailo_mnn_runtime **out, ailo_error *error);
ailo_status ailo_mnn_map_mnn_forward_type_shared_ptr_runtime_new(
    ailo_mnn_map_mnn_forward_type_shared_ptr_runtime **out, ailo_error *error);
ailo_status ailo_mnn_map_mnn_forward_type_shared_ptr_runtime_free(
    ailo_mnn_map_mnn_forward_type_shared_ptr_runtime *self, ailo_error *error);
ailo_status ailo_mnn_map_mnn_forward_type_shared_ptr_runtime_size(
    const ailo_mnn_map_mnn_forward_type_shared_ptr_runtime *self, size_t *out,
    ailo_error *error);
ailo_status ailo_mnn_map_mnn_forward_type_shared_ptr_runtime_clear(
    ailo_mnn_map_mnn_forward_type_shared_ptr_runtime *self, ailo_error *error);
ailo_status ailo_mnn_map_mnn_forward_type_shared_ptr_runtime_put(
    ailo_mnn_map_mnn_forward_type_shared_ptr_runtime *self,
    ailo_mnn_mnn_forward_type key, const ailo_mnn_shared_ptr_runtime *element,
    ailo_error *error);
ailo_status ailo_mnn_map_mnn_forward_type_shared_ptr_runtime_get(
    const ailo_mnn_map_mnn_forward_type_shared_ptr_runtime *self,
    ailo_mnn_mnn_forward_type key, ailo_mnn_shared_ptr_runtime **out,
    ailo_error *error);
ailo_status ailo_mnn_map_mnn_forward_type_shared_ptr_runtime_key(
    const ailo_mnn_map_mnn_forward_type_shared_ptr_runtime *self, size_t index,
    ailo_mnn_mnn_forward_type *out, ailo_error *error);
ailo_status
ailo_mnn_pair_map_mnn_forward_type_shared_ptr_runtime_shared_ptr_runtime_new(
    ailo_mnn_pair_map_mnn_forward_type_shared_ptr_runtime_shared_ptr_runtime *
        *out,
    ailo_error *error);
ailo_status
ailo_mnn_pair_map_mnn_forward_type_shared_ptr_runtime_shared_ptr_runtime_free(
    ailo_mnn_pair_map_mnn_forward_type_shared_ptr_runtime_shared_ptr_runtime
        *self,
    ailo_error *error);
ailo_status
ailo_mnn_pair_map_mnn_forward_type_shared_ptr_runtime_shared_ptr_runtime_first(
    const ailo_mnn_pair_map_mnn_forward_type_shared_ptr_runtime_shared_ptr_runtime
        *self,
    ailo_mnn_map_mnn_forward_type_shared_ptr_runtime **out, ailo_error *error);
ailo_status
ailo_mnn_pair_map_mnn_forward_type_shared_ptr_runtime_shared_ptr_runtime_second(
    const ailo_mnn_pair_map_mnn_forward_type_shared_ptr_runtime_shared_ptr_runtime
        *self,
    ailo_mnn_shared_ptr_runtime **out, ailo_error *error);
ailo_status ailo_mnn_vector_shared_ptr_express_expr_new(
    ailo_mnn_vector_shared_ptr_express_expr **out, ailo_error *error);
ailo_status ailo_mnn_vector_shared_ptr_express_expr_free(
    ailo_mnn_vector_shared_ptr_express_expr *self, ailo_error *error);
ailo_status ailo_mnn_vector_shared_ptr_express_expr_size(
    const ailo_mnn_vector_shared_ptr_express_expr *self, size_t *out,
    ailo_error *error);
ailo_status ailo_mnn_vector_shared_ptr_express_expr_clear(
    ailo_mnn_vector_shared_ptr_express_expr *self, ailo_error *error);
ailo_status ailo_mnn_vector_shared_ptr_express_expr_push(
    ailo_mnn_vector_shared_ptr_express_expr *self,
    const ailo_mnn_shared_ptr_express_expr *element, ailo_error *error);
ailo_status ailo_mnn_vector_shared_ptr_express_expr_get(
    const ailo_mnn_vector_shared_ptr_express_expr *self, size_t index,
    ailo_mnn_shared_ptr_express_expr **out, ailo_error *error);
ailo_status ailo_mnn_vector_shared_ptr_express_expr_set(
    ailo_mnn_vector_shared_ptr_express_expr *self, size_t index,
    const ailo_mnn_shared_ptr_express_expr *element, ailo_error *error);
ailo_status ailo_mnn_vector_express_varp_new(ailo_mnn_vector_express_varp **out,
                                             ailo_error *error);
ailo_status
ailo_mnn_vector_express_varp_free(ailo_mnn_vector_express_varp *self,
                                  ailo_error *error);
ailo_status
ailo_mnn_vector_express_varp_size(const ailo_mnn_vector_express_varp *self,
                                  size_t *out, ailo_error *error);
ailo_status
ailo_mnn_vector_express_varp_clear(ailo_mnn_vector_express_varp *self,
                                   ailo_error *error);
ailo_status
ailo_mnn_vector_express_varp_push(ailo_mnn_vector_express_varp *self,
                                  const ailo_mnn_express_varp *element,
                                  ailo_error *error);
ailo_status
ailo_mnn_vector_express_varp_get(const ailo_mnn_vector_express_varp *self,
                                 size_t index, ailo_mnn_express_varp **out,
                                 ailo_error *error);
ailo_status ailo_mnn_vector_express_varp_set(
    ailo_mnn_vector_express_varp *self, size_t index,
    const ailo_mnn_express_varp *element, ailo_error *error);
ailo_status ailo_mnn_vector_tensor_ptr_new(ailo_mnn_vector_tensor_ptr **out,
                                           ailo_error *error);
ailo_status ailo_mnn_vector_tensor_ptr_free(ailo_mnn_vector_tensor_ptr *self,
                                            ailo_error *error);
ailo_status
ailo_mnn_vector_tensor_ptr_size(const ailo_mnn_vector_tensor_ptr *self,
                                size_t *out, ailo_error *error);
ailo_status ailo_mnn_vector_tensor_ptr_clear(ailo_mnn_vector_tensor_ptr *self,
                                             ailo_error *error);
ailo_status ailo_mnn_vector_tensor_ptr_push(ailo_mnn_vector_tensor_ptr *self,
                                            ailo_mnn_tensor *element,
                                            ailo_error *error);
ailo_status
ailo_mnn_vector_tensor_ptr_get(const ailo_mnn_vector_tensor_ptr *self,
                               size_t index, ailo_mnn_tensor **out,
                               ailo_error *error);
ailo_status ailo_mnn_vector_tensor_ptr_set(ailo_mnn_vector_tensor_ptr *self,
                                           size_t index,
                                           ailo_mnn_tensor *element,
                                           ailo_error *error);
ailo_status ailo_mnn_map_string_shared_ptr_express_executor_sub_graph_new(
    ailo_mnn_map_string_shared_ptr_express_executor_sub_graph **out,
    ailo_error *error);
ailo_status ailo_mnn_map_string_shared_ptr_express_executor_sub_graph_free(
    ailo_mnn_map_string_shared_ptr_express_executor_sub_graph *self,
    ailo_error *error);
ailo_status ailo_mnn_map_string_shared_ptr_express_executor_sub_graph_size(
    const ailo_mnn_map_string_shared_ptr_express_executor_sub_graph *self,
    size_t *out, ailo_error *error);
ailo_status ailo_mnn_map_string_shared_ptr_express_executor_sub_graph_clear(
    ailo_mnn_map_string_shared_ptr_express_executor_sub_graph *self,
    ailo_error *error);
ailo_status ailo_mnn_map_string_shared_ptr_express_executor_sub_graph_put(
    ailo_mnn_map_string_shared_ptr_express_executor_sub_graph *self,
    const ailo_mnn_string *key,
    const ailo_mnn_shared_ptr_express_executor_sub_graph *element,
    ailo_error *error);
ailo_status ailo_mnn_map_string_shared_ptr_express_executor_sub_graph_get(
    const ailo_mnn_map_string_shared_ptr_express_executor_sub_graph *self,
    const ailo_mnn_string *key,
    ailo_mnn_shared_ptr_express_executor_sub_graph **out, ailo_error *error);
ailo_status ailo_mnn_map_string_shared_ptr_express_executor_sub_graph_key(
    const ailo_mnn_map_string_shared_ptr_express_executor_sub_graph *self,
    size_t index, ailo_mnn_string **out, ailo_error *error);
ailo_status
ailo_mnn_shared_ptr_buffer_storage_new(ailo_mnn_shared_ptr_buffer_storage **out,
                                       ailo_error *error);
ailo_status ailo_mnn_shared_ptr_buffer_storage_free(
    ailo_mnn_shared_ptr_buffer_storage *self, ailo_error *error);
ailo_status ailo_mnn_shared_ptr_buffer_storage_copy(
    const ailo_mnn_shared_ptr_buffer_storage *self,
    ailo_mnn_shared_ptr_buffer_storage **out, ailo_error *error);
ailo_status ailo_mnn_shared_ptr_buffer_storage_get(
    const ailo_mnn_shared_ptr_buffer_storage *self,
    ailo_mnn_buffer_storage **out, ailo_error *error);
ailo_status ailo_mnn_shared_ptr_express_expr_inside_new(
    ailo_mnn_shared_ptr_express_expr_inside **out, ailo_error *error);
ailo_status ailo_mnn_shared_ptr_express_expr_inside_free(
    ailo_mnn_shared_ptr_express_expr_inside *self, ailo_error *error);
ailo_status ailo_mnn_shared_ptr_express_expr_inside_copy(
    const ailo_mnn_shared_ptr_express_expr_inside *self,
    ailo_mnn_shared_ptr_express_expr_inside **out, ailo_error *error);
ailo_status ailo_mnn_shared_ptr_express_expr_inside_get(
    const ailo_mnn_shared_ptr_express_expr_inside *self,
    ailo_mnn_express_expr_inside **out, ailo_error *error);
ailo_status
ailo_mnn_weak_ptr_express_expr_new(ailo_mnn_weak_ptr_express_expr **out,
                                   ailo_error *error);
ailo_status
ailo_mnn_weak_ptr_express_expr_free(ailo_mnn_weak_ptr_express_expr *self,
                                    ailo_error *error);
ailo_status
ailo_mnn_weak_ptr_express_expr_copy(const ailo_mnn_weak_ptr_express_expr *self,
                                    ailo_mnn_weak_ptr_express_expr **out,
                                    ailo_error *error);
ailo_status
ailo_mnn_weak_ptr_express_expr_lock(const ailo_mnn_weak_ptr_express_expr *self,
                                    ailo_mnn_shared_ptr_express_expr **out,
                                    ailo_error *error);
ailo_status ailo_mnn_weak_ptr_express_expr_from_shared(
    const ailo_mnn_shared_ptr_express_expr *source,
    ailo_mnn_weak_ptr_express_expr **out, ailo_error *error);
ailo_status ailo_mnn_vector_weak_ptr_express_expr_new(
    ailo_mnn_vector_weak_ptr_express_expr **out, ailo_error *error);
ailo_status ailo_mnn_vector_weak_ptr_express_expr_free(
    ailo_mnn_vector_weak_ptr_express_expr *self, ailo_error *error);
ailo_status ailo_mnn_vector_weak_ptr_express_expr_size(
    const ailo_mnn_vector_weak_ptr_express_expr *self, size_t *out,
    ailo_error *error);
ailo_status ailo_mnn_vector_weak_ptr_express_expr_clear(
    ailo_mnn_vector_weak_ptr_express_expr *self, ailo_error *error);
ailo_status ailo_mnn_vector_weak_ptr_express_expr_push(
    ailo_mnn_vector_weak_ptr_express_expr *self,
    const ailo_mnn_weak_ptr_express_expr *element, ailo_error *error);
ailo_status ailo_mnn_vector_weak_ptr_express_expr_get(
    const ailo_mnn_vector_weak_ptr_express_expr *self, size_t index,
    ailo_mnn_weak_ptr_express_expr **out, ailo_error *error);
ailo_status ailo_mnn_vector_weak_ptr_express_expr_set(
    ailo_mnn_vector_weak_ptr_express_expr *self, size_t index,
    const ailo_mnn_weak_ptr_express_expr *element, ailo_error *error);
ailo_status ailo_mnn_map_string_express_sub_graph_new(
    ailo_mnn_map_string_express_sub_graph **out, ailo_error *error);
ailo_status ailo_mnn_map_string_express_sub_graph_free(
    ailo_mnn_map_string_express_sub_graph *self, ailo_error *error);
ailo_status ailo_mnn_map_string_express_sub_graph_size(
    const ailo_mnn_map_string_express_sub_graph *self, size_t *out,
    ailo_error *error);
ailo_status ailo_mnn_map_string_express_sub_graph_clear(
    ailo_mnn_map_string_express_sub_graph *self, ailo_error *error);
ailo_status ailo_mnn_map_string_express_sub_graph_put(
    ailo_mnn_map_string_express_sub_graph *self, const ailo_mnn_string *key,
    const ailo_mnn_express_sub_graph *element, ailo_error *error);
ailo_status ailo_mnn_map_string_express_sub_graph_get(
    const ailo_mnn_map_string_express_sub_graph *self,
    const ailo_mnn_string *key, ailo_mnn_express_sub_graph **out,
    ailo_error *error);
ailo_status ailo_mnn_map_string_express_sub_graph_key(
    const ailo_mnn_map_string_express_sub_graph *self, size_t index,
    ailo_mnn_string **out, ailo_error *error);
ailo_status
ailo_mnn_shared_ptr_express_module_new(ailo_mnn_shared_ptr_express_module **out,
                                       ailo_error *error);
ailo_status ailo_mnn_shared_ptr_express_module_free(
    ailo_mnn_shared_ptr_express_module *self, ailo_error *error);
ailo_status ailo_mnn_shared_ptr_express_module_copy(
    const ailo_mnn_shared_ptr_express_module *self,
    ailo_mnn_shared_ptr_express_module **out, ailo_error *error);
ailo_status ailo_mnn_shared_ptr_express_module_get(
    const ailo_mnn_shared_ptr_express_module *self,
    ailo_mnn_express_module **out, ailo_error *error);
ailo_status ailo_mnn_shared_ptr_express_module_adopt(
    ailo_mnn_express_module **source, ailo_mnn_shared_ptr_express_module **out,
    ailo_error *error);
ailo_status ailo_mnn_vector_shared_ptr_express_module_new(
    ailo_mnn_vector_shared_ptr_express_module **out, ailo_error *error);
ailo_status ailo_mnn_vector_shared_ptr_express_module_free(
    ailo_mnn_vector_shared_ptr_express_module *self, ailo_error *error);
ailo_status ailo_mnn_vector_shared_ptr_express_module_size(
    const ailo_mnn_vector_shared_ptr_express_module *self, size_t *out,
    ailo_error *error);
ailo_status ailo_mnn_vector_shared_ptr_express_module_clear(
    ailo_mnn_vector_shared_ptr_express_module *self, ailo_error *error);
ailo_status ailo_mnn_vector_shared_ptr_express_module_push(
    ailo_mnn_vector_shared_ptr_express_module *self,
    const ailo_mnn_shared_ptr_express_module *element, ailo_error *error);
ailo_status ailo_mnn_vector_shared_ptr_express_module_get(
    const ailo_mnn_vector_shared_ptr_express_module *self, size_t index,
    ailo_mnn_shared_ptr_express_module **out, ailo_error *error);
ailo_status ailo_mnn_vector_shared_ptr_express_module_set(
    ailo_mnn_vector_shared_ptr_express_module *self, size_t index,
    const ailo_mnn_shared_ptr_express_module *element, ailo_error *error);
ailo_status ailo_mnn_vector_string_new(ailo_mnn_vector_string **out,
                                       ailo_error *error);
ailo_status ailo_mnn_vector_string_free(ailo_mnn_vector_string *self,
                                        ailo_error *error);
ailo_status ailo_mnn_vector_string_size(const ailo_mnn_vector_string *self,
                                        size_t *out, ailo_error *error);
ailo_status ailo_mnn_vector_string_clear(ailo_mnn_vector_string *self,
                                         ailo_error *error);
ailo_status ailo_mnn_vector_string_push(ailo_mnn_vector_string *self,
                                        const ailo_mnn_string *element,
                                        ailo_error *error);
ailo_status ailo_mnn_vector_string_get(const ailo_mnn_vector_string *self,
                                       size_t index, ailo_mnn_string **out,
                                       ailo_error *error);
ailo_status ailo_mnn_vector_string_set(ailo_mnn_vector_string *self,
                                       size_t index,
                                       const ailo_mnn_string *element,
                                       ailo_error *error);
ailo_status ailo_mnn_shared_ptr_express_executor_runtime_manager_new(
    ailo_mnn_shared_ptr_express_executor_runtime_manager **out,
    ailo_error *error);
ailo_status ailo_mnn_shared_ptr_express_executor_runtime_manager_free(
    ailo_mnn_shared_ptr_express_executor_runtime_manager *self,
    ailo_error *error);
ailo_status ailo_mnn_shared_ptr_express_executor_runtime_manager_copy(
    const ailo_mnn_shared_ptr_express_executor_runtime_manager *self,
    ailo_mnn_shared_ptr_express_executor_runtime_manager **out,
    ailo_error *error);
ailo_status ailo_mnn_shared_ptr_express_executor_runtime_manager_get(
    const ailo_mnn_shared_ptr_express_executor_runtime_manager *self,
    ailo_mnn_express_executor_runtime_manager **out, ailo_error *error);
ailo_status ailo_mnn_shared_ptr_express_executor_runtime_manager_adopt(
    ailo_mnn_express_executor_runtime_manager **source,
    ailo_mnn_shared_ptr_express_executor_runtime_manager **out,
    ailo_error *error);
ailo_status ailo_mnn_shared_ptr_express_optimizer_new(
    ailo_mnn_shared_ptr_express_optimizer **out, ailo_error *error);
ailo_status ailo_mnn_shared_ptr_express_optimizer_free(
    ailo_mnn_shared_ptr_express_optimizer *self, ailo_error *error);
ailo_status ailo_mnn_shared_ptr_express_optimizer_copy(
    const ailo_mnn_shared_ptr_express_optimizer *self,
    ailo_mnn_shared_ptr_express_optimizer **out, ailo_error *error);
ailo_status ailo_mnn_shared_ptr_express_optimizer_get(
    const ailo_mnn_shared_ptr_express_optimizer *self,
    ailo_mnn_express_optimizer **out, ailo_error *error);
ailo_status ailo_mnn_shared_ptr_express_optimizer_parameters_new(
    ailo_mnn_shared_ptr_express_optimizer_parameters **out, ailo_error *error);
ailo_status ailo_mnn_shared_ptr_express_optimizer_parameters_free(
    ailo_mnn_shared_ptr_express_optimizer_parameters *self, ailo_error *error);
ailo_status ailo_mnn_shared_ptr_express_optimizer_parameters_copy(
    const ailo_mnn_shared_ptr_express_optimizer_parameters *self,
    ailo_mnn_shared_ptr_express_optimizer_parameters **out, ailo_error *error);
ailo_status ailo_mnn_shared_ptr_express_optimizer_parameters_get(
    const ailo_mnn_shared_ptr_express_optimizer_parameters *self,
    ailo_mnn_express_optimizer_parameters **out, ailo_error *error);
ailo_status ailo_mnn_shared_ptr_express_optimizer_parameters_adopt(
    ailo_mnn_express_optimizer_parameters **source,
    ailo_mnn_shared_ptr_express_optimizer_parameters **out, ailo_error *error);
ailo_status ailo_mnn_shared_ptr_express_variable_new(
    ailo_mnn_shared_ptr_express_variable **out, ailo_error *error);
ailo_status ailo_mnn_shared_ptr_express_variable_free(
    ailo_mnn_shared_ptr_express_variable *self, ailo_error *error);
ailo_status ailo_mnn_shared_ptr_express_variable_copy(
    const ailo_mnn_shared_ptr_express_variable *self,
    ailo_mnn_shared_ptr_express_variable **out, ailo_error *error);
ailo_status ailo_mnn_shared_ptr_express_variable_get(
    const ailo_mnn_shared_ptr_express_variable *self,
    ailo_mnn_express_variable **out, ailo_error *error);
ailo_status ailo_mnn_vector_int_new(ailo_mnn_vector_int **out,
                                    ailo_error *error);
ailo_status ailo_mnn_vector_int_free(ailo_mnn_vector_int *self,
                                     ailo_error *error);
ailo_status ailo_mnn_vector_int_size(const ailo_mnn_vector_int *self,
                                     size_t *out, ailo_error *error);
ailo_status ailo_mnn_vector_int_clear(ailo_mnn_vector_int *self,
                                      ailo_error *error);
ailo_status ailo_mnn_vector_int_push(ailo_mnn_vector_int *self, int element,
                                     ailo_error *error);
ailo_status ailo_mnn_vector_int_get(const ailo_mnn_vector_int *self,
                                    size_t index, int *out, ailo_error *error);
ailo_status ailo_mnn_vector_int_set(ailo_mnn_vector_int *self, size_t index,
                                    int element, ailo_error *error);
ailo_status ailo_mnn_vector_int_data(const ailo_mnn_vector_int *self,
                                     const int **out, ailo_error *error);
ailo_status ailo_mnn_pair_shared_ptr_express_expr_int_new(
    ailo_mnn_pair_shared_ptr_express_expr_int **out, ailo_error *error);
ailo_status ailo_mnn_pair_shared_ptr_express_expr_int_free(
    ailo_mnn_pair_shared_ptr_express_expr_int *self, ailo_error *error);
ailo_status ailo_mnn_pair_shared_ptr_express_expr_int_first(
    const ailo_mnn_pair_shared_ptr_express_expr_int *self,
    ailo_mnn_shared_ptr_express_expr **out, ailo_error *error);
ailo_status ailo_mnn_pair_shared_ptr_express_expr_int_second(
    const ailo_mnn_pair_shared_ptr_express_expr_int *self, int *out,
    ailo_error *error);
ailo_status
ailo_mnn_map_string_express_varp_new(ailo_mnn_map_string_express_varp **out,
                                     ailo_error *error);
ailo_status
ailo_mnn_map_string_express_varp_free(ailo_mnn_map_string_express_varp *self,
                                      ailo_error *error);
ailo_status ailo_mnn_map_string_express_varp_size(
    const ailo_mnn_map_string_express_varp *self, size_t *out,
    ailo_error *error);
ailo_status
ailo_mnn_map_string_express_varp_clear(ailo_mnn_map_string_express_varp *self,
                                       ailo_error *error);
ailo_status ailo_mnn_map_string_express_varp_put(
    ailo_mnn_map_string_express_varp *self, const ailo_mnn_string *key,
    const ailo_mnn_express_varp *element, ailo_error *error);
ailo_status ailo_mnn_map_string_express_varp_get(
    const ailo_mnn_map_string_express_varp *self, const ailo_mnn_string *key,
    ailo_mnn_express_varp **out, ailo_error *error);
ailo_status ailo_mnn_map_string_express_varp_key(
    const ailo_mnn_map_string_express_varp *self, size_t index,
    ailo_mnn_string **out, ailo_error *error);
ailo_status ailo_mnn_pair_map_string_express_varp_map_string_express_varp_new(
    ailo_mnn_pair_map_string_express_varp_map_string_express_varp **out,
    ailo_error *error);
ailo_status ailo_mnn_pair_map_string_express_varp_map_string_express_varp_free(
    ailo_mnn_pair_map_string_express_varp_map_string_express_varp *self,
    ailo_error *error);
ailo_status ailo_mnn_pair_map_string_express_varp_map_string_express_varp_first(
    const ailo_mnn_pair_map_string_express_varp_map_string_express_varp *self,
    ailo_mnn_map_string_express_varp **out, ailo_error *error);
ailo_status
ailo_mnn_pair_map_string_express_varp_map_string_express_varp_second(
    const ailo_mnn_pair_map_string_express_varp_map_string_express_varp *self,
    ailo_mnn_map_string_express_varp **out, ailo_error *error);
ailo_status ailo_mnn_vector_signed_char_new(ailo_mnn_vector_signed_char **out,
                                            ailo_error *error);
ailo_status ailo_mnn_vector_signed_char_free(ailo_mnn_vector_signed_char *self,
                                             ailo_error *error);
ailo_status
ailo_mnn_vector_signed_char_size(const ailo_mnn_vector_signed_char *self,
                                 size_t *out, ailo_error *error);
ailo_status ailo_mnn_vector_signed_char_clear(ailo_mnn_vector_signed_char *self,
                                              ailo_error *error);
ailo_status ailo_mnn_vector_signed_char_push(ailo_mnn_vector_signed_char *self,
                                             signed char element,
                                             ailo_error *error);
ailo_status
ailo_mnn_vector_signed_char_get(const ailo_mnn_vector_signed_char *self,
                                size_t index, signed char *out,
                                ailo_error *error);
ailo_status ailo_mnn_vector_signed_char_set(ailo_mnn_vector_signed_char *self,
                                            size_t index, signed char element,
                                            ailo_error *error);
ailo_status
ailo_mnn_vector_signed_char_data(const ailo_mnn_vector_signed_char *self,
                                 const signed char **out, ailo_error *error);
ailo_status ailo_mnn_vector_float_new(ailo_mnn_vector_float **out,
                                      ailo_error *error);
ailo_status ailo_mnn_vector_float_free(ailo_mnn_vector_float *self,
                                       ailo_error *error);
ailo_status ailo_mnn_vector_float_size(const ailo_mnn_vector_float *self,
                                       size_t *out, ailo_error *error);
ailo_status ailo_mnn_vector_float_clear(ailo_mnn_vector_float *self,
                                        ailo_error *error);
ailo_status ailo_mnn_vector_float_push(ailo_mnn_vector_float *self,
                                       float element, ailo_error *error);
ailo_status ailo_mnn_vector_float_get(const ailo_mnn_vector_float *self,
                                      size_t index, float *out,
                                      ailo_error *error);
ailo_status ailo_mnn_vector_float_set(ailo_mnn_vector_float *self, size_t index,
                                      float element, ailo_error *error);
ailo_status ailo_mnn_vector_float_data(const ailo_mnn_vector_float *self,
                                       const float **out, ailo_error *error);
ailo_status ailo_mnn_vector_ailo_i32_new(ailo_mnn_vector_ailo_i32 **out,
                                         ailo_error *error);
ailo_status ailo_mnn_vector_ailo_i32_free(ailo_mnn_vector_ailo_i32 *self,
                                          ailo_error *error);
ailo_status ailo_mnn_vector_ailo_i32_size(const ailo_mnn_vector_ailo_i32 *self,
                                          size_t *out, ailo_error *error);
ailo_status ailo_mnn_vector_ailo_i32_clear(ailo_mnn_vector_ailo_i32 *self,
                                           ailo_error *error);
ailo_status ailo_mnn_vector_ailo_i32_push(ailo_mnn_vector_ailo_i32 *self,
                                          ailo_i32 element, ailo_error *error);
ailo_status ailo_mnn_vector_ailo_i32_get(const ailo_mnn_vector_ailo_i32 *self,
                                         size_t index, ailo_i32 *out,
                                         ailo_error *error);
ailo_status ailo_mnn_vector_ailo_i32_set(ailo_mnn_vector_ailo_i32 *self,
                                         size_t index, ailo_i32 element,
                                         ailo_error *error);
ailo_status ailo_mnn_vector_ailo_i32_data(const ailo_mnn_vector_ailo_i32 *self,
                                          const ailo_i32 **out,
                                          ailo_error *error);
ailo_status ailo_mnn_pair_void_const_ptr_size_t_new(
    ailo_mnn_pair_void_const_ptr_size_t **out, ailo_error *error);
ailo_status ailo_mnn_pair_void_const_ptr_size_t_free(
    ailo_mnn_pair_void_const_ptr_size_t *self, ailo_error *error);
ailo_status ailo_mnn_pair_void_const_ptr_size_t_first(
    const ailo_mnn_pair_void_const_ptr_size_t *self, const void **out,
    ailo_error *error);
ailo_status ailo_mnn_pair_void_const_ptr_size_t_second(
    const ailo_mnn_pair_void_const_ptr_size_t *self, size_t *out,
    ailo_error *error);
ailo_status
ailo_mnn_map_string_tensor_ptr_new(ailo_mnn_map_string_tensor_ptr **out,
                                   ailo_error *error);
ailo_status
ailo_mnn_map_string_tensor_ptr_free(ailo_mnn_map_string_tensor_ptr *self,
                                    ailo_error *error);
ailo_status
ailo_mnn_map_string_tensor_ptr_size(const ailo_mnn_map_string_tensor_ptr *self,
                                    size_t *out, ailo_error *error);
ailo_status
ailo_mnn_map_string_tensor_ptr_clear(ailo_mnn_map_string_tensor_ptr *self,
                                     ailo_error *error);
ailo_status
ailo_mnn_map_string_tensor_ptr_put(ailo_mnn_map_string_tensor_ptr *self,
                                   const ailo_mnn_string *key,
                                   ailo_mnn_tensor *element, ailo_error *error);
ailo_status
ailo_mnn_map_string_tensor_ptr_get(const ailo_mnn_map_string_tensor_ptr *self,
                                   const ailo_mnn_string *key,
                                   ailo_mnn_tensor **out, ailo_error *error);
ailo_status
ailo_mnn_map_string_tensor_ptr_key(const ailo_mnn_map_string_tensor_ptr *self,
                                   size_t index, ailo_mnn_string **out,
                                   ailo_error *error);
ailo_status ailo_mnn_vector_express_variable_info_new(
    ailo_mnn_vector_express_variable_info **out, ailo_error *error);
ailo_status ailo_mnn_vector_express_variable_info_free(
    ailo_mnn_vector_express_variable_info *self, ailo_error *error);
ailo_status ailo_mnn_vector_express_variable_info_size(
    const ailo_mnn_vector_express_variable_info *self, size_t *out,
    ailo_error *error);
ailo_status ailo_mnn_vector_express_variable_info_clear(
    ailo_mnn_vector_express_variable_info *self, ailo_error *error);
ailo_status ailo_mnn_vector_express_variable_info_push(
    ailo_mnn_vector_express_variable_info *self,
    const ailo_mnn_express_variable_info *element, ailo_error *error);
ailo_status ailo_mnn_vector_express_variable_info_get(
    const ailo_mnn_vector_express_variable_info *self, size_t index,
    ailo_mnn_express_variable_info **out, ailo_error *error);
ailo_status ailo_mnn_vector_express_variable_info_set(
    ailo_mnn_vector_express_variable_info *self, size_t index,
    const ailo_mnn_express_variable_info *element, ailo_error *error);
ailo_status ailo_mnn_map_string_string_new(ailo_mnn_map_string_string **out,
                                           ailo_error *error);
ailo_status ailo_mnn_map_string_string_free(ailo_mnn_map_string_string *self,
                                            ailo_error *error);
ailo_status
ailo_mnn_map_string_string_size(const ailo_mnn_map_string_string *self,
                                size_t *out, ailo_error *error);
ailo_status ailo_mnn_map_string_string_clear(ailo_mnn_map_string_string *self,
                                             ailo_error *error);
ailo_status ailo_mnn_map_string_string_put(ailo_mnn_map_string_string *self,
                                           const ailo_mnn_string *key,
                                           const ailo_mnn_string *element,
                                           ailo_error *error);
ailo_status
ailo_mnn_map_string_string_get(const ailo_mnn_map_string_string *self,
                               const ailo_mnn_string *key,
                               ailo_mnn_string **out, ailo_error *error);
ailo_status
ailo_mnn_map_string_string_key(const ailo_mnn_map_string_string *self,
                               size_t index, ailo_mnn_string **out,
                               ailo_error *error);
ailo_status ailo_mnn_string_new(const char *bytes, size_t length,
                                ailo_mnn_string **out, ailo_error *error);
ailo_status ailo_mnn_string_data(const ailo_mnn_string *self, const char **out,
                                 ailo_error *error);
ailo_status ailo_mnn_string_size(const ailo_mnn_string *self, size_t *out,
                                 ailo_error *error);
ailo_status ailo_mnn_string_free(ailo_mnn_string *self, ailo_error *error);
ailo_status ailo_mnn_tensor_callback_op_info_new(
    ailo_mnn_tensor_callback_op_info_fn function, void *user,
    ailo_mnn_tensor_callback_op_info **out, ailo_error *error);
ailo_status
ailo_mnn_tensor_callback_op_info_free(ailo_mnn_tensor_callback_op_info *self,
                                      ailo_error *error);
ailo_status ailo_mnn_expr_callback_new(ailo_mnn_expr_callback_fn function,
                                       void *user, ailo_mnn_expr_callback **out,
                                       ailo_error *error);
ailo_status ailo_mnn_expr_callback_free(ailo_mnn_expr_callback *self,
                                        ailo_error *error);
ailo_status
ailo_mnn_expr_callback_index_new(ailo_mnn_expr_callback_index_fn function,
                                 void *user, ailo_mnn_expr_callback_index **out,
                                 ailo_error *error);
ailo_status
ailo_mnn_expr_callback_index_free(ailo_mnn_expr_callback_index *self,
                                  ailo_error *error);
ailo_status ailo_mnn_tensor_callback_op_name_new(
    ailo_mnn_tensor_callback_op_name_fn function, void *user,
    ailo_mnn_tensor_callback_op_name **out, ailo_error *error);
ailo_status
ailo_mnn_tensor_callback_op_name_free(ailo_mnn_tensor_callback_op_name *self,
                                      ailo_error *error);
#ifdef __cplusplus
}
#endif
#endif
