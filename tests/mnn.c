/* Copyright 2026 C89 Systems AB. SPDX-License-Identifier: MIT. */
#include "ailo/mnn.h"
#include "ailo/mnn_extension.h"
#include <stdio.h>
#include <string.h>

#define EXPECT(condition)                                                      \
  do {                                                                         \
    if (!(condition)) {                                                        \
      fprintf(stderr, "MNN test line %d: %s\n", __LINE__, #condition);         \
      return 1;                                                                \
    }                                                                          \
  } while (0)
#define OK(call) EXPECT((call) == AILO_OK)

static ailo_bool observe_op(void *user, const ailo_mnn_vector_tensor_ptr *items,
                            const ailo_mnn_operator_info *operation) {
  size_t count = 0;
  const ailo_mnn_string *name = NULL;
  if (ailo_mnn_vector_tensor_ptr_size(items, &count, NULL) || !count ||
      ailo_mnn_operator_info_name(operation, &name, NULL) || !name)
    return 0;
  ++*(int *)user;
  return 1;
}

static int session(const void *bytes, size_t length) {
  ailo_mnn_interpreter *interpreter = NULL;
  ailo_mnn_session *session = NULL;
  ailo_mnn_schedule_config *config = NULL;
  ailo_mnn_tensor *input = NULL, *output = NULL;
  ailo_mnn_tensor_callback_op_info *callback = NULL;
  ailo_mnn_error_code native = AILO_MNN_ERROR_CODE_NO_ERROR;
  ailo_bool released;
  int callbacks = 0;
  void *data = NULL;
  OK(ailo_mnn_interpreter_create_from_buffer(bytes, length, &interpreter,
                                             NULL));
  EXPECT(interpreter != NULL);
  OK(ailo_mnn_interpreter_set_session_mode(
      interpreter, AILO_MNN_INTERPRETER_SESSION_MODE_SESSION_DEBUG, NULL));
  OK(ailo_mnn_schedule_config_new(&config, NULL));
  OK(ailo_mnn_schedule_config_num_thread_set(config, 2, NULL));
  OK(ailo_mnn_interpreter_create_session_const_schedule_config(
      interpreter, config, &session, NULL));
  EXPECT(session != NULL);
  OK(ailo_mnn_schedule_config_free(config, NULL));
  OK(ailo_mnn_interpreter_get_session_input(interpreter, session, "x", &input,
                                            NULL));
  OK(ailo_mnn_tensor_host(input, &data, NULL));
  EXPECT(data != NULL);
  ((float *)data)[0] = 5.f;
  OK(ailo_mnn_tensor_callback_op_info_new(observe_op, &callbacks, &callback,
                                          NULL));
  OK(ailo_mnn_interpreter_run_session_with_call_back_info(
      interpreter, session, callback, callback, 1, &native, NULL));
  EXPECT(native == AILO_MNN_ERROR_CODE_NO_ERROR && callbacks >= 2);
  OK(ailo_mnn_interpreter_get_session_output(interpreter, session, "y", &output,
                                             NULL));
  OK(ailo_mnn_tensor_host(output, &data, NULL));
  EXPECT(data && ((const float *)data)[0] == 7.f);
  OK(ailo_mnn_tensor_callback_op_info_free(callback, NULL));
  OK(ailo_mnn_interpreter_release_session(interpreter, session, &released,
                                          NULL));
  EXPECT(released);
  OK(ailo_mnn_interpreter_destroy(interpreter, NULL));
  return 0;
}

static ailo_status module_forward(void *user,
                                  const ailo_mnn_vector_express_varp *input,
                                  ailo_mnn_vector_express_varp **out,
                                  ailo_error *error) {
  ailo_mnn_express_varp *value = NULL;
  ailo_status status;
  if (*(int *)user < 0)
    return AILO_CANCELLED;
  status = ailo_mnn_vector_express_varp_get(input, 0, &value, error);
  if (status == AILO_OK)
    status = ailo_mnn_vector_express_varp_new(out, error);
  if (status == AILO_OK)
    status = ailo_mnn_vector_express_varp_push(*out, value, error);
  ailo_mnn_express_varp_free(value, NULL);
  return status;
}

static ailo_status module_clear(void *user, ailo_error *error) {
  (void)error;
  ++*(int *)user;
  return AILO_OK;
}

static ailo_status
measure(void *user, const ailo_mnn_vector_express_varp *outputs,
        const ailo_mnn_shared_ptr_express_optimizer_parameters *parameters,
        ailo_mnn_express_optimizer_cost *cost, ailo_error *error) {
  (void)outputs;
  (void)parameters;
  return ailo_mnn_express_optimizer_cost_compute_set(cost, *(float *)user,
                                                     error);
}

static ailo_status
execute(void *user, const ailo_mnn_vector_express_varp *outputs,
        const ailo_mnn_shared_ptr_express_optimizer_parameters *parameters,
        ailo_bool *changed, ailo_error *error) {
  (void)user;
  (void)outputs;
  (void)parameters;
  (void)error;
  *changed = 1;
  return AILO_OK;
}

static int extensions(const ailo_mnn_express_varp *input,
                      const ailo_mnn_vector_express_varp *values) {
  int called = 0;
  float expected = 3.5f, compute = 0.f;
  ailo_mnn_module_callbacks module_hooks = {NULL, module_forward, NULL, NULL,
                                            module_clear};
  ailo_mnn_optimizer_callbacks optimizer_hooks = {NULL, NULL, measure, execute};
  ailo_mnn_express_module *module = NULL;
  ailo_mnn_express_optimizer *optimizer = NULL;
  ailo_mnn_express_optimizer_cost *cost = NULL;
  ailo_mnn_shared_ptr_express_optimizer_parameters *parameters = NULL;
  ailo_mnn_shared_ptr_express_module *owner = NULL;
  ailo_mnn_express_varp *result = NULL;
  ailo_bool same = 0, changed = 0;
  module_hooks.user = &called;
  optimizer_hooks.user = &expected;
  OK(ailo_mnn_express_module_new(&module_hooks, &module, NULL));
  OK(ailo_mnn_express_module_forward(module, input, &result, NULL));
  OK(ailo_mnn_express_varp_equal(result, input, &same, NULL));
  EXPECT(same);
  OK(ailo_mnn_express_varp_free(result, NULL));
  OK(ailo_mnn_express_module_clear_cache(module, NULL));
  EXPECT(called == 1);
  called = -1;
  EXPECT(ailo_mnn_express_module_forward(module, input, &result, NULL) ==
         AILO_CANCELLED);
  EXPECT(!result);
  OK(ailo_mnn_shared_ptr_express_module_adopt(&module, &owner, NULL));
  EXPECT(!module);
  OK(ailo_mnn_shared_ptr_express_module_free(owner, NULL));
  OK(ailo_mnn_express_optimizer_new(&optimizer_hooks, &optimizer, NULL));
  OK(ailo_mnn_express_optimizer_on_get_parameters(optimizer, values,
                                                  &parameters, NULL));
  OK(ailo_mnn_express_optimizer_on_measure(optimizer, values, parameters, &cost,
                                           NULL));
  OK(ailo_mnn_express_optimizer_cost_compute_get(cost, &compute, NULL));
  EXPECT(compute == expected);
  OK(ailo_mnn_express_optimizer_on_execute(optimizer, values, parameters,
                                           &changed, NULL));
  EXPECT(changed);
  OK(ailo_mnn_express_optimizer_cost_free(cost, NULL));
  OK(ailo_mnn_shared_ptr_express_optimizer_parameters_free(parameters, NULL));
  OK(ailo_mnn_express_optimizer_free(optimizer, NULL));
  return 0;
}

static int graph(void) {
  ailo_mnn_express_varp *x = NULL, *constant = NULL, *y = NULL;
  ailo_mnn_express_variable *x_var = NULL, *y_var = NULL;
  ailo_mnn_vector_int *shape = NULL;
  ailo_mnn_vector_express_varp *outputs = NULL;
  ailo_mnn_vector_signed_char *model = NULL;
  ailo_mnn_halide_type_t *fp32 = NULL;
  ailo_mnn_string *x_name = NULL, *y_name = NULL;
  const signed char *bytes = NULL;
  const void *data = NULL;
  size_t length = 0;
  void *input = NULL;
  float two = 2.f;
  OK(ailo_mnn_halide_type_of_float(&fp32, NULL));
  OK(ailo_mnn_vector_int_new(&shape, NULL));
  OK(ailo_mnn_vector_int_push(shape, 1, NULL));
  OK(ailo_mnn_express_input(shape, AILO_MNN_EXPRESS_DIMENSIONFORMAT_NCHW, fp32,
                            &x, NULL));
  OK(ailo_mnn_express_scalar_const_void_halide_type_t(&two, fp32, &constant,
                                                      NULL));
  OK(ailo_mnn_express_add(x, constant, &y, NULL));
  OK(ailo_mnn_express_varp_get(x, &x_var, NULL));
  OK(ailo_mnn_express_varp_get(y, &y_var, NULL));
  OK(ailo_mnn_string_new("x", 1, &x_name, NULL));
  OK(ailo_mnn_string_new("y", 1, &y_name, NULL));
  OK(ailo_mnn_express_variable_set_name(x_var, x_name, NULL));
  OK(ailo_mnn_express_variable_set_name(y_var, y_name, NULL));
  OK(ailo_mnn_express_variable_write_map(x_var, &input, NULL));
  EXPECT(input != NULL);
  *(float *)input = 5.f;
  OK(ailo_mnn_express_variable_read_map(y_var, &data, NULL));
  EXPECT(data && *(const float *)data == 7.f);
  OK(ailo_mnn_vector_express_varp_new(&outputs, NULL));
  OK(ailo_mnn_vector_express_varp_push(outputs, y, NULL));
  OK(ailo_mnn_express_variable_save_const_std_vector_varp(outputs, &model,
                                                          NULL));
  OK(ailo_mnn_vector_signed_char_size(model, &length, NULL));
  OK(ailo_mnn_vector_signed_char_data(model, &bytes, NULL));
  EXPECT(length && bytes && session(bytes, length) == 0);
  EXPECT(extensions(y, outputs) == 0);
  OK(ailo_mnn_vector_signed_char_free(model, NULL));
  OK(ailo_mnn_vector_express_varp_free(outputs, NULL));
  OK(ailo_mnn_string_free(x_name, NULL));
  OK(ailo_mnn_string_free(y_name, NULL));
  OK(ailo_mnn_express_varp_free(x, NULL));
  OK(ailo_mnn_express_varp_free(y, NULL));
  OK(ailo_mnn_express_varp_free(constant, NULL));
  OK(ailo_mnn_vector_int_free(shape, NULL));
  OK(ailo_mnn_halide_type_t_free(fp32, NULL));
  return 0;
}

static int wrap(void *user, void *context, ailo_mnn_halide_buffer_t *buffer,
                ailo_u64 id, const ailo_mnn_halide_device_interface_t *iface) {
  if (user != context || !buffer || !iface || id.hi != 0xabcdef01U ||
      id.lo != 0x12345678U)
    return 0;
  ++*(int *)user;
  return -17;
}

static int records(void) {
  ailo_mnn_halide_buffer_t *buffer = NULL;
  ailo_mnn_halide_device_interface_t *iface = NULL;
  ailo_mnn_halide_device_interface_t_wrap_native_callback *hook = NULL,
                                                          *view = NULL;
  ailo_mnn_vulkan_tensor_content *vulkan = NULL;
  ailo_mnn_express_scope *scope = NULL;
  ailo_mnn_cv_rect *rect = NULL;
  ailo_mnn_cv_matrix *matrix = NULL;
  ailo_mnn_cv_point *points = NULL, *second = NULL;
  ailo_u64 id = {0xabcdef01U, 0x12345678U}, actual;
  ailo_status available;
  float measure = 1.f;
  int calls = 0, native = 0;
  void *value = NULL;
  OK(ailo_mnn_halide_buffer_t_new(&buffer, NULL));
  OK(ailo_mnn_halide_device_interface_t_new(&iface, NULL));
  OK(ailo_mnn_halide_device_interface_t_wrap_native_callback_new(wrap, &calls,
                                                                 &hook, NULL));
  OK(ailo_mnn_halide_device_interface_t_wrap_native_set(iface, hook, NULL));
  OK(ailo_mnn_halide_device_interface_t_wrap_native_get(iface, &view, NULL));
  OK(ailo_mnn_halide_device_interface_t_wrap_native_callback_call(
      view, &calls, buffer, id, iface, &native, NULL));
  EXPECT(calls == 1 && native == -17);
  OK(ailo_mnn_halide_device_interface_t_wrap_native_callback_free(view, NULL));
  OK(ailo_mnn_halide_device_interface_t_wrap_native_set(iface, NULL, NULL));
  OK(ailo_mnn_halide_device_interface_t_wrap_native_callback_free(hook, NULL));
  OK(ailo_mnn_halide_device_interface_t_free(iface, NULL));
  OK(ailo_mnn_halide_buffer_t_free(buffer, NULL));
  OK(ailo_mnn_cv_rect_make_xywh(2.f, 3.f, 9.f, 4.f, &rect, NULL));
  OK(ailo_mnn_cv_rect_right(rect, &measure, NULL));
  EXPECT(measure == 11.f);
  OK(ailo_mnn_cv_rect_free(rect, NULL));
  OK(ailo_mnn_cv_matrix_new(&matrix, NULL));
  OK(ailo_mnn_cv_point_array_new(2, &points, NULL));
  OK(ailo_mnn_cv_point_array_at(points, 2, 1, &second, NULL));
  OK(ailo_mnn_cv_point_f_x_set(second, 4.f, NULL));
  OK(ailo_mnn_cv_matrix_set_scale_float_float(matrix, 3.f, 2.f, NULL));
  OK(ailo_mnn_cv_matrix_map_points_point_int_const(matrix, points, 2, NULL));
  OK(ailo_mnn_cv_point_f_x_get(second, &measure, NULL));
  EXPECT(measure == 12.f);
  OK(ailo_mnn_cv_point_array_free(points, NULL));
  EXPECT(ailo_mnn_cv_matrix_get_max_scale(matrix, &measure, NULL) ==
         AILO_UNSUPPORTED);
  EXPECT(measure == 0.f);
  OK(ailo_mnn_cv_matrix_free(matrix, NULL));
  OK(ailo_mnn_express_scope_new(&scope, NULL));
  EXPECT(ailo_mnn_express_scope_exit_scope(scope, NULL) == AILO_OUT_OF_RANGE);
  OK(ailo_mnn_express_scope_enter_scope_const_t(scope, &calls, NULL));
  OK(ailo_mnn_express_scope_content(scope, &value, NULL));
  EXPECT(value == &calls);
  OK(ailo_mnn_express_scope_exit_scope(scope, NULL));
  OK(ailo_mnn_express_scope_free(scope, NULL));
  available = ailo_mnn_vulkan_tensor_content_new(&vulkan, NULL);
#ifdef AILO_MNN_TEST_VULKAN
  EXPECT(available == AILO_OK && vulkan != NULL);
  OK(ailo_mnn_vulkan_tensor_content_offset_set(vulkan, id, NULL));
  OK(ailo_mnn_vulkan_tensor_content_offset_get(vulkan, &actual, NULL));
  EXPECT(id.hi == actual.hi && id.lo == actual.lo);
  OK(ailo_mnn_vulkan_tensor_content_free(vulkan, NULL));
#else
  (void)actual;
  EXPECT(available == AILO_UNSUPPORTED && vulkan == NULL);
#endif
  return 0;
}

int ailo_mnn_contract(void) {
  const char *version = NULL;
  OK(ailo_mnn_get_version(&version, NULL));
  EXPECT(version && strcmp(version, AILO_MNN_VERSION) == 0);
  EXPECT(graph() == 0);
  EXPECT(records() == 0);
  puts("Guarded C89 MNN graph, session, callbacks, ownership and records "
       "passed");
  return 0;
}
