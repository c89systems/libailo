/* Copyright 2026 C89 Systems AB. SPDX-License-Identifier: MIT. */
/* Generated from the MNN public declarations. Upstream copyright (c)
 * 2018 Alibaba Group Holding Limited. See vendor/licenses/mnn.txt. */
#include "ailo/mnn.h"
#include "ailo_callback_internal.hpp"
#include "ailo_client_internal.hpp"
#include "ailo_integer_bridge.hpp"
#include <MNN/HalideRuntime.h>
#ifdef AILO_NATIVE_VULKAN
#include <vulkan/vulkan_core.h>
#define MNN_VULKAN
#endif
#include <MNN/AutoTime.hpp>
#include <MNN/ErrorCode.hpp>
#include <MNN/ImageProcess.hpp>
#include <MNN/Interpreter.hpp>
#include <MNN/MNNDefine.h>
#include <MNN/MNNForwardType.h>
#include <MNN/MNNSharedContext.h>
#include <MNN/Matrix.h>
#include <MNN/Rect.h>
#include <MNN/Tensor.hpp>
#include <MNN/expr/Executor.hpp>
#include <MNN/expr/ExecutorScope.hpp>
#include <MNN/expr/Expr.hpp>
#include <MNN/expr/ExprCreator.hpp>
#include <MNN/expr/Module.hpp>
#include <MNN/expr/Optimizer.hpp>
#include <MNN/expr/Scope.hpp>

#include <iterator>
#include <set>
#include <type_traits>
#include <utility>
#define AILO_MNN_PUBLIC extern "C" __attribute__((visibility("default")))

namespace {
void require(bool condition, const char *message,
             ailo_status status = AILO_INVALID_ARGUMENT) {
  if (!condition)
    throw ailo::client::failure(status, message);
}
using ailo::detail::from_signed;
using ailo::detail::from_unsigned;
using ailo::detail::to_native;

/* Halide stores native procedures in public records. Build a typed closure
 * for every C registration instead of casting incompatible C89 arguments. */
template <typename C, typename Native> C callback_argument(Native value) {
  if constexpr (std::is_pointer_v<C>)
    return reinterpret_cast<C>(value);
  else if constexpr (std::is_same_v<C, ailo_u64>)
    return from_unsigned(value);
  else if constexpr (std::is_same_v<C, ailo_i64>)
    return from_signed(value);
  else
    return static_cast<C>(value);
}

template <typename Native, typename Facade> struct halide_callback;
template <typename R, typename... A, typename C, typename... B>
struct halide_callback<R (*)(A...), C (*)(void *, B...)> {
  using Native = R (*)(A...);
  using Facade = C (*)(void *, B...);
  ailo::detail::callback_core core;
  Native procedure;
  Facade function{};
  void *user{};
  explicit halide_callback(Native existing) : procedure(existing) {}
  halide_callback(Facade callback, void *data)
      : function(callback), user(data) {
    core.prepare(ailo::detail::ffi_scalar<R>(),
                 {ailo::detail::ffi_scalar<A>()...}, dispatch, this);
    procedure = reinterpret_cast<Native>(core.entry);
  }
  template <size_t... I> R invoke(void **args, std::index_sequence<I...>) {
    return function(user, callback_argument<B>(*static_cast<A *>(args[I]))...);
  }
  static void dispatch(ffi_cif *, void *result, void **args,
                       void *data) noexcept {
    auto &self = *static_cast<halide_callback *>(data);
    try {
      if constexpr (std::is_void_v<R>)
        self.invoke(args, std::index_sequence_for<A...>{});
      else
        ailo::detail::ffi_store(
            result, self.invoke(args, std::index_sequence_for<A...>{}));
    } catch (...) {
      self.core.failed();
      if constexpr (!std::is_void_v<R>)
        ailo::detail::ffi_store(result, R{-1});
    }
  }
};
using ailo_mnn_halide_device_interface_t_buffer_copy_callback_bridge =
    halide_callback<decltype(halide_device_interface_t::buffer_copy),
                    ailo_mnn_halide_device_interface_t_buffer_copy_fn>;
using ailo_mnn_halide_device_interface_t_copy_to_device_callback_bridge =
    halide_callback<decltype(halide_device_interface_t::copy_to_device),
                    ailo_mnn_halide_device_interface_t_copy_to_device_fn>;
using ailo_mnn_halide_device_interface_t_copy_to_host_callback_bridge =
    halide_callback<decltype(halide_device_interface_t::copy_to_host),
                    ailo_mnn_halide_device_interface_t_copy_to_host_fn>;
using ailo_mnn_halide_device_interface_t_detach_native_callback_bridge =
    halide_callback<decltype(halide_device_interface_t::detach_native),
                    ailo_mnn_halide_device_interface_t_detach_native_fn>;
using ailo_mnn_halide_device_interface_t_device_and_host_free_callback_bridge =
    halide_callback<decltype(halide_device_interface_t::device_and_host_free),
                    ailo_mnn_halide_device_interface_t_device_and_host_free_fn>;
using ailo_mnn_halide_device_interface_t_device_and_host_malloc_callback_bridge =
    halide_callback<
        decltype(halide_device_interface_t::device_and_host_malloc),
        ailo_mnn_halide_device_interface_t_device_and_host_malloc_fn>;
using ailo_mnn_halide_device_interface_t_device_crop_callback_bridge =
    halide_callback<decltype(halide_device_interface_t::device_crop),
                    ailo_mnn_halide_device_interface_t_device_crop_fn>;
using ailo_mnn_halide_device_interface_t_device_free_callback_bridge =
    halide_callback<decltype(halide_device_interface_t::device_free),
                    ailo_mnn_halide_device_interface_t_device_free_fn>;
using ailo_mnn_halide_device_interface_t_device_malloc_callback_bridge =
    halide_callback<decltype(halide_device_interface_t::device_malloc),
                    ailo_mnn_halide_device_interface_t_device_malloc_fn>;
using ailo_mnn_halide_device_interface_t_device_release_callback_bridge =
    halide_callback<decltype(halide_device_interface_t::device_release),
                    ailo_mnn_halide_device_interface_t_device_release_fn>;
using ailo_mnn_halide_device_interface_t_device_release_crop_callback_bridge =
    halide_callback<decltype(halide_device_interface_t::device_release_crop),
                    ailo_mnn_halide_device_interface_t_device_release_crop_fn>;
using ailo_mnn_halide_device_interface_t_device_sync_callback_bridge =
    halide_callback<decltype(halide_device_interface_t::device_sync),
                    ailo_mnn_halide_device_interface_t_device_sync_fn>;
using ailo_mnn_halide_device_interface_t_wrap_native_callback_bridge =
    halide_callback<decltype(halide_device_interface_t::wrap_native),
                    ailo_mnn_halide_device_interface_t_wrap_native_fn>;
} // namespace

AILO_MNN_PUBLIC ailo_status ailo_mnn_auto_time_new(int line, const char *func,
                                                   ailo_mnn_auto_time **out,
                                                   ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    *out = reinterpret_cast<ailo_mnn_auto_time *>(new MNN::AutoTime(
        static_cast<int>(line), reinterpret_cast<const char *>(func)));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_auto_time_free(ailo_mnn_auto_time *self,
                                                    ailo_error *error) {
  return ailo::client::boundary(
      error, [&] { delete reinterpret_cast<MNN::AutoTime *>(self); });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_cv_image_process_convert_const_uint8_t_int_int_int_tensor(
    ailo_mnn_cv_image_process *self, const unsigned char *source, int iw,
    int ih, int stride, ailo_mnn_tensor *dest, ailo_mnn_error_code *out,
    ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "self is required");
    *out = static_cast<ailo_mnn_error_code>(
        reinterpret_cast<MNN::CV::ImageProcess *>(self)->convert(
            reinterpret_cast<const uint8_t *>(source), static_cast<int>(iw),
            static_cast<int>(ih), static_cast<int>(stride),
            reinterpret_cast<MNN::Tensor *>(dest)));
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_cv_image_process_convert_const_uint8_t_int_int_int_void_int_int_int_int_halide_type_t(
    ailo_mnn_cv_image_process *self, const unsigned char *source, int iw,
    int ih, int stride, void *dest, int ow, int oh, int output_bpp,
    int output_stride, const ailo_mnn_halide_type_t *type,
    ailo_mnn_error_code *out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "self is required");
    require(type, "type is required");
    *out = static_cast<ailo_mnn_error_code>(
        reinterpret_cast<MNN::CV::ImageProcess *>(self)->convert(
            reinterpret_cast<const uint8_t *>(source), static_cast<int>(iw),
            static_cast<int>(ih), static_cast<int>(stride),
            reinterpret_cast<void *>(dest), static_cast<int>(ow),
            static_cast<int>(oh), static_cast<int>(output_bpp),
            static_cast<int>(output_stride),
            *reinterpret_cast<const halide_type_t *>(type)));
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_cv_image_process_create_const_config_const_tensor(
    const ailo_mnn_cv_image_process_config *config,
    const ailo_mnn_tensor *dst_tensor, ailo_mnn_cv_image_process **out,
    ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(config, "config is required");
    *out = reinterpret_cast<ailo_mnn_cv_image_process *>(
        ::MNN::CV::ImageProcess::create(
            *reinterpret_cast<const MNN::CV::ImageProcess::Config *>(config),
            reinterpret_cast<const MNN::Tensor *>(dst_tensor)));
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_cv_image_process_create_const_image_format_const_image_format_const_float_const_int_const_float_const_int_const_tensor(
    ailo_mnn_cv_image_format source_format,
    ailo_mnn_cv_image_format dest_format, const float *means, int mean_count,
    const float *normals, int normal_count, const ailo_mnn_tensor *dst_tensor,
    ailo_mnn_cv_image_process **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    *out = reinterpret_cast<ailo_mnn_cv_image_process *>(
        ::MNN::CV::ImageProcess::create(
            static_cast<MNN::CV::ImageFormat>(source_format),
            static_cast<MNN::CV::ImageFormat>(dest_format),
            reinterpret_cast<const float *>(means),
            static_cast<int>(mean_count),
            reinterpret_cast<const float *>(normals),
            static_cast<int>(normal_count),
            reinterpret_cast<const MNN::Tensor *>(dst_tensor)));
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_cv_image_process_create_image_tensor_halide_type_t_int_int_int_void(
    const ailo_mnn_halide_type_t *type, int w, int h, int bpp, void *p,
    ailo_mnn_tensor **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(type, "type is required");
    *out = reinterpret_cast<ailo_mnn_tensor *>(
        ::MNN::CV::ImageProcess::createImageTensor(
            *reinterpret_cast<const halide_type_t *>(type), static_cast<int>(w),
            static_cast<int>(h), static_cast<int>(bpp),
            reinterpret_cast<void *>(p)));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_cv_image_process_destroy(
    ailo_mnn_cv_image_process *image_process, ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    ::MNN::CV::ImageProcess::destroy(
        reinterpret_cast<MNN::CV::ImageProcess *>(image_process));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_cv_image_process_draw(
    ailo_mnn_cv_image_process *self, unsigned char *img, int w, int h, int c,
    const int *regions, int num, const unsigned char *color,
    ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(self, "self is required");
    reinterpret_cast<MNN::CV::ImageProcess *>(self)->draw(
        reinterpret_cast<uint8_t *>(img), static_cast<int>(w),
        static_cast<int>(h), static_cast<int>(c),
        reinterpret_cast<const int *>(regions), static_cast<int>(num),
        reinterpret_cast<const uint8_t *>(color));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_cv_image_process_matrix(
    const ailo_mnn_cv_image_process *self, const ailo_mnn_cv_matrix **out,
    ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "self is required");
    *out = reinterpret_cast<const ailo_mnn_cv_matrix *>(
        &(reinterpret_cast<const MNN::CV::ImageProcess *>(self)->matrix()));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_cv_image_process_set_draw(
    ailo_mnn_cv_image_process *self, ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(self, "self is required");
    reinterpret_cast<MNN::CV::ImageProcess *>(self)->setDraw();
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_cv_image_process_set_matrix(
    ailo_mnn_cv_image_process *self, const ailo_mnn_cv_matrix *matrix,
    ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(self, "self is required");
    require(matrix, "matrix is required");
    reinterpret_cast<MNN::CV::ImageProcess *>(self)->setMatrix(
        *reinterpret_cast<const MNN::CV::Matrix *>(matrix));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_cv_image_process_set_padding(
    ailo_mnn_cv_image_process *self, unsigned char value, ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(self, "self is required");
    reinterpret_cast<MNN::CV::ImageProcess *>(self)->setPadding(
        static_cast<uint8_t>(value));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_cv_image_process_free(
    ailo_mnn_cv_image_process *self, ailo_error *error) {
  return ailo::client::boundary(
      error, [&] { delete reinterpret_cast<MNN::CV::ImageProcess *>(self); });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_cv_matrix_concat(
    const ailo_mnn_cv_matrix *a, const ailo_mnn_cv_matrix *b,
    ailo_mnn_cv_matrix **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(a, "a is required");
    require(b, "b is required");
    *out = reinterpret_cast<ailo_mnn_cv_matrix *>(
        new MNN::CV::Matrix(::MNN::CV::Matrix::Concat(
            *reinterpret_cast<const MNN::CV::Matrix *>(a),
            *reinterpret_cast<const MNN::CV::Matrix *>(b))));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_cv_matrix_i(const ailo_mnn_cv_matrix **out,
                                                 ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(
        false,
        "MNN 3.6.2 declares this Matrix operation without an implementation",
        AILO_UNSUPPORTED);
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_cv_matrix_invalid_matrix(
    const ailo_mnn_cv_matrix **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(
        false,
        "MNN 3.6.2 declares this Matrix operation without an implementation",
        AILO_UNSUPPORTED);
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_cv_matrix_make_all(
    float scale_x, float skew_x, float trans_x, float skew_y, float scale_y,
    float trans_y, float pers0, float pers1, float pers2,
    ailo_mnn_cv_matrix **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    *out = reinterpret_cast<ailo_mnn_cv_matrix *>(
        new MNN::CV::Matrix(::MNN::CV::Matrix::MakeAll(
            static_cast<float>(scale_x), static_cast<float>(skew_x),
            static_cast<float>(trans_x), static_cast<float>(skew_y),
            static_cast<float>(scale_y), static_cast<float>(trans_y),
            static_cast<float>(pers0), static_cast<float>(pers1),
            static_cast<float>(pers2))));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_cv_matrix_make_rect_to_rect(
    const ailo_mnn_cv_rect *src, const ailo_mnn_cv_rect *dst,
    ailo_mnn_cv_matrix_scale_to_fit stf, ailo_mnn_cv_matrix **out,
    ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(src, "src is required");
    require(dst, "dst is required");
    *out = reinterpret_cast<ailo_mnn_cv_matrix *>(
        new MNN::CV::Matrix(::MNN::CV::Matrix::MakeRectToRect(
            *reinterpret_cast<const MNN::CV::Rect *>(src),
            *reinterpret_cast<const MNN::CV::Rect *>(dst),
            static_cast<MNN::CV::Matrix::ScaleToFit>(stf))));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_cv_matrix_make_scale_float(
    float scale, ailo_mnn_cv_matrix **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    *out = reinterpret_cast<ailo_mnn_cv_matrix *>(new MNN::CV::Matrix(
        ::MNN::CV::Matrix::MakeScale(static_cast<float>(scale))));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_cv_matrix_make_scale_float_float(
    float sx, float sy, ailo_mnn_cv_matrix **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    *out = reinterpret_cast<ailo_mnn_cv_matrix *>(
        new MNN::CV::Matrix(::MNN::CV::Matrix::MakeScale(
            static_cast<float>(sx), static_cast<float>(sy))));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_cv_matrix_make_trans(
    float dx, float dy, ailo_mnn_cv_matrix **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    *out = reinterpret_cast<ailo_mnn_cv_matrix *>(
        new MNN::CV::Matrix(::MNN::CV::Matrix::MakeTrans(
            static_cast<float>(dx), static_cast<float>(dy))));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_cv_matrix_new(ailo_mnn_cv_matrix **out,
                                                   ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    *out = reinterpret_cast<ailo_mnn_cv_matrix *>(new MNN::CV::Matrix());
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_cv_matrix_set_affine_identity(float *affine, ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    ::MNN::CV::Matrix::SetAffineIdentity(reinterpret_cast<float *>(affine));
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_cv_matrix_as_affine(const ailo_mnn_cv_matrix *self, float *affine,
                             ailo_bool *out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "self is required");
    *out = static_cast<ailo_bool>(
        reinterpret_cast<const MNN::CV::Matrix *>(self)->asAffine(
            reinterpret_cast<float *>(affine)));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_cv_matrix_cheap_equal_to(
    const ailo_mnn_cv_matrix *self, const ailo_mnn_cv_matrix *m, ailo_bool *out,
    ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "self is required");
    require(m, "m is required");
    *out = static_cast<ailo_bool>(
        reinterpret_cast<const MNN::CV::Matrix *>(self)->cheapEqualTo(
            *reinterpret_cast<const MNN::CV::Matrix *>(m)));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_cv_matrix_dirty_matrix_type_cache(
    ailo_mnn_cv_matrix *self, ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(self, "self is required");
    reinterpret_cast<MNN::CV::Matrix *>(self)->dirtyMatrixTypeCache();
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_cv_matrix_dump(const ailo_mnn_cv_matrix *self, ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    (void)self;
    require(
        false,
        "MNN 3.6.2 declares this Matrix operation without an implementation",
        AILO_UNSUPPORTED);
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_cv_matrix_get(
    const ailo_mnn_cv_matrix *self, int index, float *out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "self is required");
    *out =
        static_cast<float>(reinterpret_cast<const MNN::CV::Matrix *>(self)->get(
            static_cast<int>(index)));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_cv_matrix_get9(
    const ailo_mnn_cv_matrix *self, float *buffer, ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(self, "self is required");
    reinterpret_cast<const MNN::CV::Matrix *>(self)->get9(
        reinterpret_cast<float *>(buffer));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_cv_matrix_get_max_scale(
    const ailo_mnn_cv_matrix *self, float *out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    (void)self;
    require(
        false,
        "MNN 3.6.2 declares this Matrix operation without an implementation",
        AILO_UNSUPPORTED);
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_cv_matrix_get_min_max_scales(
    const ailo_mnn_cv_matrix *self, float *scale_factors, ailo_bool *out,
    ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    (void)self;
    (void)scale_factors;
    require(
        false,
        "MNN 3.6.2 declares this Matrix operation without an implementation",
        AILO_UNSUPPORTED);
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_cv_matrix_get_min_scale(
    const ailo_mnn_cv_matrix *self, float *out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    (void)self;
    require(
        false,
        "MNN 3.6.2 declares this Matrix operation without an implementation",
        AILO_UNSUPPORTED);
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_cv_matrix_get_persp_x(
    const ailo_mnn_cv_matrix *self, float *out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "self is required");
    *out = static_cast<float>(
        reinterpret_cast<const MNN::CV::Matrix *>(self)->getPerspX());
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_cv_matrix_get_persp_y(
    const ailo_mnn_cv_matrix *self, float *out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "self is required");
    *out = static_cast<float>(
        reinterpret_cast<const MNN::CV::Matrix *>(self)->getPerspY());
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_cv_matrix_get_scale_x(
    const ailo_mnn_cv_matrix *self, float *out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "self is required");
    *out = static_cast<float>(
        reinterpret_cast<const MNN::CV::Matrix *>(self)->getScaleX());
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_cv_matrix_get_scale_y(
    const ailo_mnn_cv_matrix *self, float *out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "self is required");
    *out = static_cast<float>(
        reinterpret_cast<const MNN::CV::Matrix *>(self)->getScaleY());
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_cv_matrix_get_skew_x(
    const ailo_mnn_cv_matrix *self, float *out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "self is required");
    *out = static_cast<float>(
        reinterpret_cast<const MNN::CV::Matrix *>(self)->getSkewX());
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_cv_matrix_get_skew_y(
    const ailo_mnn_cv_matrix *self, float *out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "self is required");
    *out = static_cast<float>(
        reinterpret_cast<const MNN::CV::Matrix *>(self)->getSkewY());
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_cv_matrix_get_translate_x(
    const ailo_mnn_cv_matrix *self, float *out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "self is required");
    *out = static_cast<float>(
        reinterpret_cast<const MNN::CV::Matrix *>(self)->getTranslateX());
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_cv_matrix_get_translate_y(
    const ailo_mnn_cv_matrix *self, float *out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "self is required");
    *out = static_cast<float>(
        reinterpret_cast<const MNN::CV::Matrix *>(self)->getTranslateY());
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_cv_matrix_get_type(
    const ailo_mnn_cv_matrix *self, ailo_mnn_cv_matrix_type_mask *out,
    ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "self is required");
    *out = static_cast<ailo_mnn_cv_matrix_type_mask>(
        reinterpret_cast<const MNN::CV::Matrix *>(self)->getType());
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_cv_matrix_invert(
    const ailo_mnn_cv_matrix *self, ailo_mnn_cv_matrix *inverse, ailo_bool *out,
    ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "self is required");
    *out = static_cast<ailo_bool>(
        reinterpret_cast<const MNN::CV::Matrix *>(self)->invert(
            reinterpret_cast<MNN::CV::Matrix *>(inverse)));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_cv_matrix_is_identity(
    const ailo_mnn_cv_matrix *self, ailo_bool *out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "self is required");
    *out = static_cast<ailo_bool>(
        reinterpret_cast<const MNN::CV::Matrix *>(self)->isIdentity());
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_cv_matrix_is_scale_translate(
    const ailo_mnn_cv_matrix *self, ailo_bool *out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "self is required");
    *out = static_cast<ailo_bool>(
        reinterpret_cast<const MNN::CV::Matrix *>(self)->isScaleTranslate());
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_cv_matrix_is_translate(
    const ailo_mnn_cv_matrix *self, ailo_bool *out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "self is required");
    *out = static_cast<ailo_bool>(
        reinterpret_cast<const MNN::CV::Matrix *>(self)->isTranslate());
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_cv_matrix_map_points_point_const_point_int_const(
    const ailo_mnn_cv_matrix *self, ailo_mnn_cv_point *dst,
    const ailo_mnn_cv_point *src, int count, ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(self, "self is required");
    reinterpret_cast<const MNN::CV::Matrix *>(self)->mapPoints(
        reinterpret_cast<MNN::CV::Point *>(dst),
        reinterpret_cast<const MNN::CV::Point *>(src), static_cast<int>(count));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_cv_matrix_map_points_point_int_const(
    const ailo_mnn_cv_matrix *self, ailo_mnn_cv_point *pts, int count,
    ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(self, "self is required");
    reinterpret_cast<const MNN::CV::Matrix *>(self)->mapPoints(
        reinterpret_cast<MNN::CV::Point *>(pts), static_cast<int>(count));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_cv_matrix_map_rect_const_rect_const(
    const ailo_mnn_cv_matrix *self, const ailo_mnn_cv_rect *src,
    ailo_mnn_cv_rect **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "self is required");
    require(src, "src is required");
    *out = reinterpret_cast<ailo_mnn_cv_rect *>(new MNN::CV::Rect(
        reinterpret_cast<const MNN::CV::Matrix *>(self)->mapRect(
            *reinterpret_cast<const MNN::CV::Rect *>(src))));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_cv_matrix_map_rect_rect_const(
    const ailo_mnn_cv_matrix *self, ailo_mnn_cv_rect *rect, ailo_bool *out,
    ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "self is required");
    *out = static_cast<ailo_bool>(
        reinterpret_cast<const MNN::CV::Matrix *>(self)->mapRect(
            reinterpret_cast<MNN::CV::Rect *>(rect)));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_cv_matrix_map_rect_rect_const_rect_const(
    const ailo_mnn_cv_matrix *self, ailo_mnn_cv_rect *dst,
    const ailo_mnn_cv_rect *src, ailo_bool *out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "self is required");
    require(src, "src is required");
    *out = static_cast<ailo_bool>(
        reinterpret_cast<const MNN::CV::Matrix *>(self)->mapRect(
            reinterpret_cast<MNN::CV::Rect *>(dst),
            *reinterpret_cast<const MNN::CV::Rect *>(src)));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_cv_matrix_map_rect_scale_translate(
    const ailo_mnn_cv_matrix *self, ailo_mnn_cv_rect *dst,
    const ailo_mnn_cv_rect *src, ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(self, "self is required");
    require(src, "src is required");
    reinterpret_cast<const MNN::CV::Matrix *>(self)->mapRectScaleTranslate(
        reinterpret_cast<MNN::CV::Rect *>(dst),
        *reinterpret_cast<const MNN::CV::Rect *>(src));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_cv_matrix_map_xy_float_float_const(
    const ailo_mnn_cv_matrix *self, float x, float y, ailo_mnn_cv_point **out,
    ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "self is required");
    *out = reinterpret_cast<ailo_mnn_cv_point *>(new MNN::CV::Point(
        reinterpret_cast<const MNN::CV::Matrix *>(self)->mapXY(
            static_cast<float>(x), static_cast<float>(y))));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_cv_matrix_map_xy_float_float_point_const(
    const ailo_mnn_cv_matrix *self, float x, float y, ailo_mnn_cv_point *result,
    ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(self, "self is required");
    reinterpret_cast<const MNN::CV::Matrix *>(self)->mapXY(
        static_cast<float>(x), static_cast<float>(y),
        reinterpret_cast<MNN::CV::Point *>(result));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_cv_matrix_not_equal(
    const ailo_mnn_cv_matrix *a, const ailo_mnn_cv_matrix *b, ailo_bool *out,
    ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(a, "a is required");
    require(b, "b is required");
    *out = static_cast<ailo_bool>(operator!=(
        *reinterpret_cast<const MNN::CV::Matrix *>(a),
        *reinterpret_cast<const MNN::CV::Matrix *>(b)));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_cv_matrix_equal(
    const ailo_mnn_cv_matrix *a, const ailo_mnn_cv_matrix *b, ailo_bool *out,
    ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(a, "a is required");
    require(b, "b is required");
    *out = static_cast<ailo_bool>(operator==(
        *reinterpret_cast<const MNN::CV::Matrix *>(a),
        *reinterpret_cast<const MNN::CV::Matrix *>(b)));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_cv_matrix_at_int(ailo_mnn_cv_matrix *self,
                                                      int index, float **out,
                                                      ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "self is required");
    *out = reinterpret_cast<float *>(
        &(reinterpret_cast<MNN::CV::Matrix *>(self)->operator[](
            static_cast<int>(index))));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_cv_matrix_at_int_const(
    const ailo_mnn_cv_matrix *self, int index, float *out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "self is required");
    *out = static_cast<float>(
        reinterpret_cast<const MNN::CV::Matrix *>(self)->operator[](
            static_cast<int>(index)));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_cv_matrix_post_concat(
    ailo_mnn_cv_matrix *self, const ailo_mnn_cv_matrix *other,
    ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(self, "self is required");
    require(other, "other is required");
    reinterpret_cast<MNN::CV::Matrix *>(self)->postConcat(
        *reinterpret_cast<const MNN::CV::Matrix *>(other));
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_cv_matrix_post_i_div(ailo_mnn_cv_matrix *self, int divx, int divy,
                              ailo_bool *out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "self is required");
    *out = static_cast<ailo_bool>(
        reinterpret_cast<MNN::CV::Matrix *>(self)->postIDiv(
            static_cast<int>(divx), static_cast<int>(divy)));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_cv_matrix_post_rotate_float(
    ailo_mnn_cv_matrix *self, float degrees, ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(self, "self is required");
    reinterpret_cast<MNN::CV::Matrix *>(self)->postRotate(
        static_cast<float>(degrees));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_cv_matrix_post_rotate_float_float_float(
    ailo_mnn_cv_matrix *self, float degrees, float px, float py,
    ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(self, "self is required");
    reinterpret_cast<MNN::CV::Matrix *>(self)->postRotate(
        static_cast<float>(degrees), static_cast<float>(px),
        static_cast<float>(py));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_cv_matrix_post_scale_float_float(
    ailo_mnn_cv_matrix *self, float sx, float sy, ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(self, "self is required");
    reinterpret_cast<MNN::CV::Matrix *>(self)->postScale(
        static_cast<float>(sx), static_cast<float>(sy));
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_cv_matrix_post_scale_float_float_float_float(ailo_mnn_cv_matrix *self,
                                                      float sx, float sy,
                                                      float px, float py,
                                                      ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(self, "self is required");
    reinterpret_cast<MNN::CV::Matrix *>(self)->postScale(
        static_cast<float>(sx), static_cast<float>(sy), static_cast<float>(px),
        static_cast<float>(py));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_cv_matrix_post_skew_float_float(
    ailo_mnn_cv_matrix *self, float kx, float ky, ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(self, "self is required");
    reinterpret_cast<MNN::CV::Matrix *>(self)->postSkew(static_cast<float>(kx),
                                                        static_cast<float>(ky));
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_cv_matrix_post_skew_float_float_float_float(ailo_mnn_cv_matrix *self,
                                                     float kx, float ky,
                                                     float px, float py,
                                                     ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(self, "self is required");
    reinterpret_cast<MNN::CV::Matrix *>(self)->postSkew(
        static_cast<float>(kx), static_cast<float>(ky), static_cast<float>(px),
        static_cast<float>(py));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_cv_matrix_post_translate(
    ailo_mnn_cv_matrix *self, float dx, float dy, ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(self, "self is required");
    reinterpret_cast<MNN::CV::Matrix *>(self)->postTranslate(
        static_cast<float>(dx), static_cast<float>(dy));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_cv_matrix_pre_concat(
    ailo_mnn_cv_matrix *self, const ailo_mnn_cv_matrix *other,
    ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(self, "self is required");
    require(other, "other is required");
    reinterpret_cast<MNN::CV::Matrix *>(self)->preConcat(
        *reinterpret_cast<const MNN::CV::Matrix *>(other));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_cv_matrix_pre_rotate_float(
    ailo_mnn_cv_matrix *self, float degrees, ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(self, "self is required");
    reinterpret_cast<MNN::CV::Matrix *>(self)->preRotate(
        static_cast<float>(degrees));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_cv_matrix_pre_rotate_float_float_float(
    ailo_mnn_cv_matrix *self, float degrees, float px, float py,
    ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(self, "self is required");
    reinterpret_cast<MNN::CV::Matrix *>(self)->preRotate(
        static_cast<float>(degrees), static_cast<float>(px),
        static_cast<float>(py));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_cv_matrix_pre_scale_float_float(
    ailo_mnn_cv_matrix *self, float sx, float sy, ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(self, "self is required");
    reinterpret_cast<MNN::CV::Matrix *>(self)->preScale(static_cast<float>(sx),
                                                        static_cast<float>(sy));
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_cv_matrix_pre_scale_float_float_float_float(ailo_mnn_cv_matrix *self,
                                                     float sx, float sy,
                                                     float px, float py,
                                                     ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(self, "self is required");
    reinterpret_cast<MNN::CV::Matrix *>(self)->preScale(
        static_cast<float>(sx), static_cast<float>(sy), static_cast<float>(px),
        static_cast<float>(py));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_cv_matrix_pre_skew_float_float(
    ailo_mnn_cv_matrix *self, float kx, float ky, ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(self, "self is required");
    reinterpret_cast<MNN::CV::Matrix *>(self)->preSkew(static_cast<float>(kx),
                                                       static_cast<float>(ky));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_cv_matrix_pre_skew_float_float_float_float(
    ailo_mnn_cv_matrix *self, float kx, float ky, float px, float py,
    ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(self, "self is required");
    reinterpret_cast<MNN::CV::Matrix *>(self)->preSkew(
        static_cast<float>(kx), static_cast<float>(ky), static_cast<float>(px),
        static_cast<float>(py));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_cv_matrix_pre_translate(
    ailo_mnn_cv_matrix *self, float dx, float dy, ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(self, "self is required");
    reinterpret_cast<MNN::CV::Matrix *>(self)->preTranslate(
        static_cast<float>(dx), static_cast<float>(dy));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_cv_matrix_preserves_axis_alignment(
    const ailo_mnn_cv_matrix *self, ailo_bool *out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "self is required");
    *out =
        static_cast<ailo_bool>(reinterpret_cast<const MNN::CV::Matrix *>(self)
                                   ->preservesAxisAlignment());
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_cv_matrix_rect_stays_rect(
    const ailo_mnn_cv_matrix *self, ailo_bool *out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "self is required");
    *out = static_cast<ailo_bool>(
        reinterpret_cast<const MNN::CV::Matrix *>(self)->rectStaysRect());
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_cv_matrix_reset(ailo_mnn_cv_matrix *self,
                                                     ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(self, "self is required");
    reinterpret_cast<MNN::CV::Matrix *>(self)->reset();
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_cv_matrix_set(ailo_mnn_cv_matrix *self,
                                                   int index, float value,
                                                   ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(self, "self is required");
    reinterpret_cast<MNN::CV::Matrix *>(self)->set(static_cast<int>(index),
                                                   static_cast<float>(value));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_cv_matrix_set9(ailo_mnn_cv_matrix *self,
                                                    const float *buffer,
                                                    ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(self, "self is required");
    reinterpret_cast<MNN::CV::Matrix *>(self)->set9(
        reinterpret_cast<const float *>(buffer));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_cv_matrix_set_affine(
    ailo_mnn_cv_matrix *self, const float *affine, ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(self, "self is required");
    reinterpret_cast<MNN::CV::Matrix *>(self)->setAffine(
        reinterpret_cast<const float *>(affine));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_cv_matrix_set_all(
    ailo_mnn_cv_matrix *self, float scale_x, float skew_x, float trans_x,
    float skew_y, float scale_y, float trans_y, float persp0, float persp1,
    float persp2, ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(self, "self is required");
    reinterpret_cast<MNN::CV::Matrix *>(self)->setAll(
        static_cast<float>(scale_x), static_cast<float>(skew_x),
        static_cast<float>(trans_x), static_cast<float>(skew_y),
        static_cast<float>(scale_y), static_cast<float>(trans_y),
        static_cast<float>(persp0), static_cast<float>(persp1),
        static_cast<float>(persp2));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_cv_matrix_set_concat(
    ailo_mnn_cv_matrix *self, const ailo_mnn_cv_matrix *a,
    const ailo_mnn_cv_matrix *b, ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(self, "self is required");
    require(a, "a is required");
    require(b, "b is required");
    reinterpret_cast<MNN::CV::Matrix *>(self)->setConcat(
        *reinterpret_cast<const MNN::CV::Matrix *>(a),
        *reinterpret_cast<const MNN::CV::Matrix *>(b));
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_cv_matrix_set_identity(ailo_mnn_cv_matrix *self, ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(self, "self is required");
    reinterpret_cast<MNN::CV::Matrix *>(self)->setIdentity();
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_cv_matrix_set_persp_x(
    ailo_mnn_cv_matrix *self, float v, ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(self, "self is required");
    reinterpret_cast<MNN::CV::Matrix *>(self)->setPerspX(static_cast<float>(v));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_cv_matrix_set_persp_y(
    ailo_mnn_cv_matrix *self, float v, ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(self, "self is required");
    reinterpret_cast<MNN::CV::Matrix *>(self)->setPerspY(static_cast<float>(v));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_cv_matrix_set_poly_to_poly(
    ailo_mnn_cv_matrix *self, const ailo_mnn_cv_point *src,
    const ailo_mnn_cv_point *dst, int count, ailo_bool *out,
    ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "self is required");
    *out = static_cast<ailo_bool>(
        reinterpret_cast<MNN::CV::Matrix *>(self)->setPolyToPoly(
            reinterpret_cast<const MNN::CV::Point *>(src),
            reinterpret_cast<const MNN::CV::Point *>(dst),
            static_cast<int>(count)));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_cv_matrix_set_rect_to_rect(
    ailo_mnn_cv_matrix *self, const ailo_mnn_cv_rect *src,
    const ailo_mnn_cv_rect *dst, ailo_mnn_cv_matrix_scale_to_fit stf,
    ailo_bool *out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "self is required");
    require(src, "src is required");
    require(dst, "dst is required");
    *out = static_cast<ailo_bool>(
        reinterpret_cast<MNN::CV::Matrix *>(self)->setRectToRect(
            *reinterpret_cast<const MNN::CV::Rect *>(src),
            *reinterpret_cast<const MNN::CV::Rect *>(dst),
            static_cast<MNN::CV::Matrix::ScaleToFit>(stf)));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_cv_matrix_set_rotate_float(
    ailo_mnn_cv_matrix *self, float degrees, ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(self, "self is required");
    reinterpret_cast<MNN::CV::Matrix *>(self)->setRotate(
        static_cast<float>(degrees));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_cv_matrix_set_rotate_float_float_float(
    ailo_mnn_cv_matrix *self, float degrees, float px, float py,
    ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(self, "self is required");
    reinterpret_cast<MNN::CV::Matrix *>(self)->setRotate(
        static_cast<float>(degrees), static_cast<float>(px),
        static_cast<float>(py));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_cv_matrix_set_scale_float_float(
    ailo_mnn_cv_matrix *self, float sx, float sy, ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(self, "self is required");
    reinterpret_cast<MNN::CV::Matrix *>(self)->setScale(static_cast<float>(sx),
                                                        static_cast<float>(sy));
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_cv_matrix_set_scale_float_float_float_float(ailo_mnn_cv_matrix *self,
                                                     float sx, float sy,
                                                     float px, float py,
                                                     ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(self, "self is required");
    reinterpret_cast<MNN::CV::Matrix *>(self)->setScale(
        static_cast<float>(sx), static_cast<float>(sy), static_cast<float>(px),
        static_cast<float>(py));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_cv_matrix_set_scale_translate(
    ailo_mnn_cv_matrix *self, float sx, float sy, float tx, float ty,
    ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(self, "self is required");
    reinterpret_cast<MNN::CV::Matrix *>(self)->setScaleTranslate(
        static_cast<float>(sx), static_cast<float>(sy), static_cast<float>(tx),
        static_cast<float>(ty));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_cv_matrix_set_scale_x(
    ailo_mnn_cv_matrix *self, float v, ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(self, "self is required");
    reinterpret_cast<MNN::CV::Matrix *>(self)->setScaleX(static_cast<float>(v));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_cv_matrix_set_scale_y(
    ailo_mnn_cv_matrix *self, float v, ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(self, "self is required");
    reinterpret_cast<MNN::CV::Matrix *>(self)->setScaleY(static_cast<float>(v));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_cv_matrix_set_sin_cos_float_float(
    ailo_mnn_cv_matrix *self, float sin_value, float cos_value,
    ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(self, "self is required");
    reinterpret_cast<MNN::CV::Matrix *>(self)->setSinCos(
        static_cast<float>(sin_value), static_cast<float>(cos_value));
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_cv_matrix_set_sin_cos_float_float_float_float(ailo_mnn_cv_matrix *self,
                                                       float sin_value,
                                                       float cos_value,
                                                       float px, float py,
                                                       ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(self, "self is required");
    reinterpret_cast<MNN::CV::Matrix *>(self)->setSinCos(
        static_cast<float>(sin_value), static_cast<float>(cos_value),
        static_cast<float>(px), static_cast<float>(py));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_cv_matrix_set_skew_float_float(
    ailo_mnn_cv_matrix *self, float kx, float ky, ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(self, "self is required");
    reinterpret_cast<MNN::CV::Matrix *>(self)->setSkew(static_cast<float>(kx),
                                                       static_cast<float>(ky));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_cv_matrix_set_skew_float_float_float_float(
    ailo_mnn_cv_matrix *self, float kx, float ky, float px, float py,
    ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(self, "self is required");
    reinterpret_cast<MNN::CV::Matrix *>(self)->setSkew(
        static_cast<float>(kx), static_cast<float>(ky), static_cast<float>(px),
        static_cast<float>(py));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_cv_matrix_set_skew_x(
    ailo_mnn_cv_matrix *self, float v, ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(self, "self is required");
    reinterpret_cast<MNN::CV::Matrix *>(self)->setSkewX(static_cast<float>(v));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_cv_matrix_set_skew_y(
    ailo_mnn_cv_matrix *self, float v, ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(self, "self is required");
    reinterpret_cast<MNN::CV::Matrix *>(self)->setSkewY(static_cast<float>(v));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_cv_matrix_set_translate(
    ailo_mnn_cv_matrix *self, float dx, float dy, ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(self, "self is required");
    reinterpret_cast<MNN::CV::Matrix *>(self)->setTranslate(
        static_cast<float>(dx), static_cast<float>(dy));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_cv_matrix_set_translate_x(
    ailo_mnn_cv_matrix *self, float v, ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(self, "self is required");
    reinterpret_cast<MNN::CV::Matrix *>(self)->setTranslateX(
        static_cast<float>(v));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_cv_matrix_set_translate_y(
    ailo_mnn_cv_matrix *self, float v, ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(self, "self is required");
    reinterpret_cast<MNN::CV::Matrix *>(self)->setTranslateY(
        static_cast<float>(v));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_cv_point_set(ailo_mnn_cv_point *self,
                                                  float x, float y,
                                                  ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(self, "self is required");
    reinterpret_cast<MNN::CV::Point *>(self)->set(static_cast<float>(x),
                                                  static_cast<float>(y));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_cv_rect_intersects_const_rect_const_rect(
    const ailo_mnn_cv_rect *a, const ailo_mnn_cv_rect *b, ailo_bool *out,
    ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(a, "a is required");
    require(b, "b is required");
    *out = static_cast<ailo_bool>(::MNN::CV::Rect::Intersects(
        *reinterpret_cast<const MNN::CV::Rect *>(a),
        *reinterpret_cast<const MNN::CV::Rect *>(b)));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_cv_rect_make_empty(ailo_mnn_cv_rect **out,
                                                        ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    *out = reinterpret_cast<ailo_mnn_cv_rect *>(
        new MNN::CV::Rect(::MNN::CV::Rect::MakeEmpty()));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_cv_rect_make_iwh(int w, int h,
                                                      ailo_mnn_cv_rect **out,
                                                      ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    *out = reinterpret_cast<ailo_mnn_cv_rect *>(new MNN::CV::Rect(
        ::MNN::CV::Rect::MakeIWH(static_cast<int>(w), static_cast<int>(h))));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_cv_rect_make_ltrb(float l, float t,
                                                       float r, float b,
                                                       ailo_mnn_cv_rect **out,
                                                       ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    *out = reinterpret_cast<ailo_mnn_cv_rect *>(new MNN::CV::Rect(
        ::MNN::CV::Rect::MakeLTRB(static_cast<float>(l), static_cast<float>(t),
                                  static_cast<float>(r),
                                  static_cast<float>(b))));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_cv_rect_make_wh(float w, float h,
                                                     ailo_mnn_cv_rect **out,
                                                     ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    *out = reinterpret_cast<ailo_mnn_cv_rect *>(new MNN::CV::Rect(
        ::MNN::CV::Rect::MakeWH(static_cast<float>(w), static_cast<float>(h))));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_cv_rect_make_xywh(float x, float y,
                                                       float w, float h,
                                                       ailo_mnn_cv_rect **out,
                                                       ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    *out = reinterpret_cast<ailo_mnn_cv_rect *>(new MNN::CV::Rect(
        ::MNN::CV::Rect::MakeXYWH(static_cast<float>(x), static_cast<float>(y),
                                  static_cast<float>(w),
                                  static_cast<float>(h))));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_cv_rect_as_scalars(
    const ailo_mnn_cv_rect *self, const float **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "self is required");
    *out = reinterpret_cast<const float *>(
        reinterpret_cast<const MNN::CV::Rect *>(self)->asScalars());
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_cv_rect_bottom(
    const ailo_mnn_cv_rect *self, float *out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "self is required");
    *out = static_cast<float>(
        reinterpret_cast<const MNN::CV::Rect *>(self)->bottom());
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_cv_rect_center_x(
    const ailo_mnn_cv_rect *self, float *out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "self is required");
    *out = static_cast<float>(
        reinterpret_cast<const MNN::CV::Rect *>(self)->centerX());
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_cv_rect_center_y(
    const ailo_mnn_cv_rect *self, float *out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "self is required");
    *out = static_cast<float>(
        reinterpret_cast<const MNN::CV::Rect *>(self)->centerY());
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_cv_rect_contains(const ailo_mnn_cv_rect *self, float x, float y,
                          ailo_bool *out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "self is required");
    *out = static_cast<ailo_bool>(
        reinterpret_cast<const MNN::CV::Rect *>(self)->contains(
            static_cast<float>(x), static_cast<float>(y)));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_cv_rect_height(
    const ailo_mnn_cv_rect *self, float *out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "self is required");
    *out = static_cast<float>(
        reinterpret_cast<const MNN::CV::Rect *>(self)->height());
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_cv_rect_inset(ailo_mnn_cv_rect *self,
                                                   float dx, float dy,
                                                   ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(self, "self is required");
    reinterpret_cast<MNN::CV::Rect *>(self)->inset(static_cast<float>(dx),
                                                   static_cast<float>(dy));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_cv_rect_intersects_const_rect_const(
    const ailo_mnn_cv_rect *self, const ailo_mnn_cv_rect *r, ailo_bool *out,
    ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "self is required");
    require(r, "r is required");
    *out = static_cast<ailo_bool>(
        reinterpret_cast<const MNN::CV::Rect *>(self)->intersects(
            *reinterpret_cast<const MNN::CV::Rect *>(r)));
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_cv_rect_intersects_float_float_float_float_const(
    const ailo_mnn_cv_rect *self, float left, float top, float right,
    float bottom, ailo_bool *out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "self is required");
    *out = static_cast<ailo_bool>(
        reinterpret_cast<const MNN::CV::Rect *>(self)->intersects(
            static_cast<float>(left), static_cast<float>(top),
            static_cast<float>(right), static_cast<float>(bottom)));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_cv_rect_is_empty(
    const ailo_mnn_cv_rect *self, ailo_bool *out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "self is required");
    *out = static_cast<ailo_bool>(
        reinterpret_cast<const MNN::CV::Rect *>(self)->isEmpty());
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_cv_rect_is_sorted(
    const ailo_mnn_cv_rect *self, ailo_bool *out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "self is required");
    *out = static_cast<ailo_bool>(
        reinterpret_cast<const MNN::CV::Rect *>(self)->isSorted());
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_cv_rect_iset(ailo_mnn_cv_rect *self,
                                                  int left, int top, int right,
                                                  int bottom,
                                                  ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(self, "self is required");
    reinterpret_cast<MNN::CV::Rect *>(self)->iset(
        static_cast<int>(left), static_cast<int>(top), static_cast<int>(right),
        static_cast<int>(bottom));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_cv_rect_iset_wh(ailo_mnn_cv_rect *self,
                                                     int width, int height,
                                                     ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(self, "self is required");
    reinterpret_cast<MNN::CV::Rect *>(self)->isetWH(static_cast<int>(width),
                                                    static_cast<int>(height));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_cv_rect_join_non_empty_arg(
    ailo_mnn_cv_rect *self, const ailo_mnn_cv_rect *r, ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(self, "self is required");
    require(r, "r is required");
    reinterpret_cast<MNN::CV::Rect *>(self)->joinNonEmptyArg(
        *reinterpret_cast<const MNN::CV::Rect *>(r));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_cv_rect_join_possibly_empty_rect(
    ailo_mnn_cv_rect *self, const ailo_mnn_cv_rect *r, ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(self, "self is required");
    require(r, "r is required");
    reinterpret_cast<MNN::CV::Rect *>(self)->joinPossiblyEmptyRect(
        *reinterpret_cast<const MNN::CV::Rect *>(r));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_cv_rect_left(const ailo_mnn_cv_rect *self,
                                                  float *out,
                                                  ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "self is required");
    *out = static_cast<float>(
        reinterpret_cast<const MNN::CV::Rect *>(self)->left());
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_cv_rect_make_inset(const ailo_mnn_cv_rect *self, float dx, float dy,
                            ailo_mnn_cv_rect **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "self is required");
    *out = reinterpret_cast<ailo_mnn_cv_rect *>(new MNN::CV::Rect(
        reinterpret_cast<const MNN::CV::Rect *>(self)->makeInset(
            static_cast<float>(dx), static_cast<float>(dy))));
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_cv_rect_make_offset(const ailo_mnn_cv_rect *self, float dx, float dy,
                             ailo_mnn_cv_rect **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "self is required");
    *out = reinterpret_cast<ailo_mnn_cv_rect *>(new MNN::CV::Rect(
        reinterpret_cast<const MNN::CV::Rect *>(self)->makeOffset(
            static_cast<float>(dx), static_cast<float>(dy))));
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_cv_rect_make_outset(const ailo_mnn_cv_rect *self, float dx, float dy,
                             ailo_mnn_cv_rect **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "self is required");
    *out = reinterpret_cast<ailo_mnn_cv_rect *>(new MNN::CV::Rect(
        reinterpret_cast<const MNN::CV::Rect *>(self)->makeOutset(
            static_cast<float>(dx), static_cast<float>(dy))));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_cv_rect_make_sorted(
    const ailo_mnn_cv_rect *self, ailo_mnn_cv_rect **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "self is required");
    *out = reinterpret_cast<ailo_mnn_cv_rect *>(new MNN::CV::Rect(
        reinterpret_cast<const MNN::CV::Rect *>(self)->makeSorted()));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_cv_rect_offset(ailo_mnn_cv_rect *self,
                                                    float dx, float dy,
                                                    ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(self, "self is required");
    reinterpret_cast<MNN::CV::Rect *>(self)->offset(static_cast<float>(dx),
                                                    static_cast<float>(dy));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_cv_rect_offset_to(ailo_mnn_cv_rect *self,
                                                       float new_x, float new_y,
                                                       ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(self, "self is required");
    reinterpret_cast<MNN::CV::Rect *>(self)->offsetTo(
        static_cast<float>(new_x), static_cast<float>(new_y));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_cv_rect_outset(ailo_mnn_cv_rect *self,
                                                    float dx, float dy,
                                                    ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(self, "self is required");
    reinterpret_cast<MNN::CV::Rect *>(self)->outset(static_cast<float>(dx),
                                                    static_cast<float>(dy));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_cv_rect_right(const ailo_mnn_cv_rect *self,
                                                   float *out,
                                                   ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "self is required");
    *out = static_cast<float>(
        reinterpret_cast<const MNN::CV::Rect *>(self)->right());
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_cv_rect_set(ailo_mnn_cv_rect *self,
                                                 float left, float top,
                                                 float right, float bottom,
                                                 ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(self, "self is required");
    reinterpret_cast<MNN::CV::Rect *>(self)->set(
        static_cast<float>(left), static_cast<float>(top),
        static_cast<float>(right), static_cast<float>(bottom));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_cv_rect_set_empty(ailo_mnn_cv_rect *self,
                                                       ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(self, "self is required");
    reinterpret_cast<MNN::CV::Rect *>(self)->setEmpty();
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_cv_rect_set_ltrb(ailo_mnn_cv_rect *self,
                                                      float left, float top,
                                                      float right, float bottom,
                                                      ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(self, "self is required");
    reinterpret_cast<MNN::CV::Rect *>(self)->setLTRB(
        static_cast<float>(left), static_cast<float>(top),
        static_cast<float>(right), static_cast<float>(bottom));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_cv_rect_set_wh(ailo_mnn_cv_rect *self,
                                                    float width, float height,
                                                    ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(self, "self is required");
    reinterpret_cast<MNN::CV::Rect *>(self)->setWH(static_cast<float>(width),
                                                   static_cast<float>(height));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_cv_rect_set_xywh(ailo_mnn_cv_rect *self,
                                                      float x, float y,
                                                      float width, float height,
                                                      ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(self, "self is required");
    reinterpret_cast<MNN::CV::Rect *>(self)->setXYWH(
        static_cast<float>(x), static_cast<float>(y), static_cast<float>(width),
        static_cast<float>(height));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_cv_rect_sort(ailo_mnn_cv_rect *self,
                                                  ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(self, "self is required");
    reinterpret_cast<MNN::CV::Rect *>(self)->sort();
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_cv_rect_top(const ailo_mnn_cv_rect *self,
                                                 float *out,
                                                 ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "self is required");
    *out = static_cast<float>(
        reinterpret_cast<const MNN::CV::Rect *>(self)->top());
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_cv_rect_width(const ailo_mnn_cv_rect *self,
                                                   float *out,
                                                   ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "self is required");
    *out = static_cast<float>(
        reinterpret_cast<const MNN::CV::Rect *>(self)->width());
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_cv_rect_x(const ailo_mnn_cv_rect *self,
                                               float *out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "self is required");
    *out =
        static_cast<float>(reinterpret_cast<const MNN::CV::Rect *>(self)->x());
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_cv_rect_y(const ailo_mnn_cv_rect *self,
                                               float *out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "self is required");
    *out =
        static_cast<float>(reinterpret_cast<const MNN::CV::Rect *>(self)->y());
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_executor_activation_free(
    ailo_mnn_express_executor_activation *self, ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    delete reinterpret_cast<MNN::Express::Executor::Activation *>(self);
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_express_executor_runtime_manager_apply_meta_to_runtime(
    const ailo_mnn_express_executor_runtime_manager *self, ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(self, "self is required");
    reinterpret_cast<const MNN::Express::Executor::RuntimeManager *>(self)
        ->applyMetaToRuntime();
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_express_executor_runtime_manager_create_runtime_manager_const_schedule_config(
    const ailo_mnn_schedule_config *config,
    ailo_mnn_express_executor_runtime_manager **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(config, "config is required");
    *out = reinterpret_cast<ailo_mnn_express_executor_runtime_manager *>(
        ::MNN::Express::Executor::RuntimeManager::createRuntimeManager(
            *reinterpret_cast<const MNN::ScheduleConfig *>(config)));
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_express_executor_runtime_manager_create_runtime_manager_std_vector_schedule_config(
    ailo_mnn_vector_schedule_config *configs,
    ailo_mnn_express_executor_runtime_manager **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(configs, "configs is required");
    *out = reinterpret_cast<ailo_mnn_express_executor_runtime_manager *>(
        ::MNN::Express::Executor::RuntimeManager::createRuntimeManager(
            *reinterpret_cast<std::vector<MNN::ScheduleConfig> *>(configs)));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_executor_runtime_manager_destroy(
    ailo_mnn_express_executor_runtime_manager *rtmgr, ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    ::MNN::Express::Executor::RuntimeManager::destroy(
        reinterpret_cast<MNN::Express::Executor::RuntimeManager *>(rtmgr));
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_express_executor_runtime_manager_get_bn_config(
    ailo_mnn_express_executor_runtime_manager *self,
    ailo_mnn_backend_config **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "self is required");
    *out = reinterpret_cast<ailo_mnn_backend_config *>(
        reinterpret_cast<MNN::Express::Executor::RuntimeManager *>(self)
            ->getBnConfig());
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_express_executor_runtime_manager_get_device_info(
    const ailo_mnn_string *device_key, ailo_mnn_mnn_forward_type type,
    ailo_mnn_string *device_value, ailo_bool *out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(device_key, "device_key is required");
    require(device_value, "device_value is required");
    *out = static_cast<ailo_bool>(
        ::MNN::Express::Executor::RuntimeManager::getDeviceInfo(
            *reinterpret_cast<const std::string *>(device_key),
            static_cast<MNNForwardType>(type),
            *reinterpret_cast<std::string *>(device_value)));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_executor_runtime_manager_get_info(
    ailo_mnn_express_executor_runtime_manager *self,
    ailo_mnn_interpreter_session_info_code code, void *ptr, ailo_bool *out,
    ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "self is required");
    *out = static_cast<ailo_bool>(
        reinterpret_cast<MNN::Express::Executor::RuntimeManager *>(self)
            ->getInfo(static_cast<MNN::Interpreter::SessionInfoCode>(code),
                      reinterpret_cast<void *>(ptr)));
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_express_executor_runtime_manager_get_inside(
    const ailo_mnn_express_executor_runtime_manager *self,
    const ailo_mnn_express_runtime_attr **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "self is required");
    *out = reinterpret_cast<const ailo_mnn_express_runtime_attr *>(
        reinterpret_cast<const MNN::Express::Executor::RuntimeManager *>(self)
            ->getInside());
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_express_executor_runtime_manager_is_backend_support(
    ailo_mnn_express_executor_runtime_manager *self,
    const ailo_mnn_vector_mnn_forward_type *type,
    ailo_mnn_vector_ailo_bool **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "self is required");
    require(type, "type is required");
    *out = reinterpret_cast<ailo_mnn_vector_ailo_bool *>(new std::vector<bool>(
        reinterpret_cast<MNN::Express::Executor::RuntimeManager *>(self)
            ->isBackendSupport(
                *reinterpret_cast<const std::vector<MNNForwardType> *>(type))));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_executor_runtime_manager_set_cache(
    ailo_mnn_express_executor_runtime_manager *self,
    const ailo_mnn_string *cache_name, ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(self, "self is required");
    require(cache_name, "cache_name is required");
    reinterpret_cast<MNN::Express::Executor::RuntimeManager *>(self)->setCache(
        *reinterpret_cast<const std::string *>(cache_name));
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_express_executor_runtime_manager_set_external_file(
    ailo_mnn_express_executor_runtime_manager *self,
    const ailo_mnn_string *file_name, ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(self, "self is required");
    require(file_name, "file_name is required");
    reinterpret_cast<MNN::Express::Executor::RuntimeManager *>(self)
        ->setExternalFile(*reinterpret_cast<const std::string *>(file_name));
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_express_executor_runtime_manager_set_external_path(
    ailo_mnn_express_executor_runtime_manager *self,
    const ailo_mnn_string *path, int type, ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(self, "self is required");
    require(path, "path is required");
    reinterpret_cast<MNN::Express::Executor::RuntimeManager *>(self)
        ->setExternalPath(*reinterpret_cast<const std::string *>(path),
                          static_cast<int>(type));
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_express_executor_runtime_manager_set_hint_interpreter_hint_mode_int_size_t(
    ailo_mnn_express_executor_runtime_manager *self,
    ailo_mnn_interpreter_hint_mode mode, int *value, size_t size,
    ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(self, "self is required");
    reinterpret_cast<MNN::Express::Executor::RuntimeManager *>(self)->setHint(
        static_cast<MNN::Interpreter::HintMode>(mode),
        reinterpret_cast<int *>(value), static_cast<size_t>(size));
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_express_executor_runtime_manager_set_hint_interpreter_hint_mode_int(
    ailo_mnn_express_executor_runtime_manager *self,
    ailo_mnn_interpreter_hint_mode mode, int value, ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(self, "self is required");
    reinterpret_cast<MNN::Express::Executor::RuntimeManager *>(self)->setHint(
        static_cast<MNN::Interpreter::HintMode>(mode), static_cast<int>(value));
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_express_executor_runtime_manager_set_hint_ptr(
    ailo_mnn_express_executor_runtime_manager *self,
    ailo_mnn_interpreter_hint_mode mode, void *value, ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(self, "self is required");
    reinterpret_cast<MNN::Express::Executor::RuntimeManager *>(self)
        ->setHintPtr(static_cast<MNN::Interpreter::HintMode>(mode),
                     reinterpret_cast<void *>(value));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_executor_runtime_manager_set_mode(
    ailo_mnn_express_executor_runtime_manager *self,
    ailo_mnn_interpreter_session_mode mode, ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(self, "self is required");
    reinterpret_cast<MNN::Express::Executor::RuntimeManager *>(self)->setMode(
        static_cast<MNN::Interpreter::SessionMode>(mode));
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_express_executor_runtime_manager_update_cache(
    ailo_mnn_express_executor_runtime_manager *self, ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(self, "self is required");
    reinterpret_cast<MNN::Express::Executor::RuntimeManager *>(self)
        ->updateCache();
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_executor_runtime_manager_free(
    ailo_mnn_express_executor_runtime_manager *self, ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    delete reinterpret_cast<MNN::Express::Executor::RuntimeManager *>(self);
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_executor_activte(
    const ailo_mnn_express_executor *self,
    ailo_mnn_shared_ptr_express_executor_activation **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "self is required");
    *out = reinterpret_cast<ailo_mnn_shared_ptr_express_executor_activation *>(
        new std::shared_ptr<MNN::Express::Executor::Activation>(
            reinterpret_cast<const MNN::Express::Executor *>(self)->activte()));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_executor_compute_info(
    ailo_mnn_express_executor *self, ailo_mnn_express_expr *expr,
    ailo_mnn_error_code *out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "self is required");
    *out = static_cast<ailo_mnn_error_code>(
        reinterpret_cast<MNN::Express::Executor *>(self)->computeInfo(
            reinterpret_cast<MNN::Express::Expr *>(expr)));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_executor_dump_profile(
    ailo_mnn_express_executor *self, ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(self, "self is required");
    reinterpret_cast<MNN::Express::Executor *>(self)->dumpProfile();
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_executor_find_sub_graph(
    ailo_mnn_express_executor *self, const ailo_mnn_string *submodule_name,
    ailo_mnn_shared_ptr_express_executor_sub_graph **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "self is required");
    require(submodule_name, "submodule_name is required");
    *out = reinterpret_cast<ailo_mnn_shared_ptr_express_executor_sub_graph *>(
        new std::shared_ptr<MNN::Express::Executor::SubGraph>(
            reinterpret_cast<MNN::Express::Executor *>(self)->findSubGraph(
                *reinterpret_cast<const std::string *>(submodule_name))));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_executor_gc(
    ailo_mnn_express_executor *self, ailo_mnn_express_executor_gc_flag flag,
    ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(self, "self is required");
    reinterpret_cast<MNN::Express::Executor *>(self)->gc(
        static_cast<MNN::Express::Executor::GCFlag>(flag));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_executor_get_attr(
    const ailo_mnn_express_executor *self, ailo_mnn_express_executor_attr **out,
    ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "self is required");
    *out = reinterpret_cast<ailo_mnn_express_executor_attr *>(
        reinterpret_cast<const MNN::Express::Executor *>(self)->getAttr());
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_executor_get_compute_info(
    const ailo_mnn_shared_ptr_express_expr *expr,
    ailo_mnn_interpreter_session_info_code code, void *ptr, ailo_bool *out,
    ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(expr, "expr is required");
    *out = static_cast<ailo_bool>(::MNN::Express::Executor::getComputeInfo(
        *reinterpret_cast<const std::shared_ptr<MNN::Express::Expr> *>(expr),
        static_cast<MNN::Interpreter::SessionInfoCode>(code),
        reinterpret_cast<void *>(ptr)));
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_express_executor_get_current_runtime_status(
    ailo_mnn_express_executor *self, ailo_mnn_runtime_status status_enum,
    int *out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "self is required");
    *out =
        static_cast<int>(reinterpret_cast<MNN::Express::Executor *>(self)
                             ->getCurrentRuntimeStatus(
                                 static_cast<MNN::RuntimeStatus>(status_enum)));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_executor_get_debug_tools(
    const ailo_mnn_express_executor *self,
    const ailo_mnn_express_executor_debug_tools **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "self is required");
    *out = reinterpret_cast<const ailo_mnn_express_executor_debug_tools *>(
        reinterpret_cast<const MNN::Express::Executor *>(self)
            ->getDebugTools());
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_executor_get_global_executor(
    ailo_mnn_shared_ptr_express_executor **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    *out = reinterpret_cast<ailo_mnn_shared_ptr_express_executor *>(
        new std::shared_ptr<MNN::Express::Executor>(
            ::MNN::Express::Executor::getGlobalExecutor()));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_executor_get_last_gpu_time_ms(
    const ailo_mnn_express_executor *self, float *out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "self is required");
    *out = static_cast<float>(
        reinterpret_cast<const MNN::Express::Executor *>(self)
            ->getLastGpuTimeMs());
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_executor_get_lazy_mode(
    const ailo_mnn_express_executor *self, ailo_u32 *out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "self is required");
    *out = static_cast<ailo_u32>(
        reinterpret_cast<const MNN::Express::Executor *>(self)->getLazyMode());
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_executor_get_requirement(
    const ailo_mnn_express_executor *self, ailo_mnn_express_expr *expr,
    ailo_mnn_express_executor_requirement **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "self is required");
    *out = reinterpret_cast<ailo_mnn_express_executor_requirement *>(
        new MNN::Express::Executor::Requirement(
            reinterpret_cast<const MNN::Express::Executor *>(self)
                ->getRequirement(
                    reinterpret_cast<MNN::Express::Expr *>(expr))));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_executor_get_runtime(
    ailo_mnn_pair_map_mnn_forward_type_shared_ptr_runtime_shared_ptr_runtime *
        *out,
    ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    *out = reinterpret_cast<
        ailo_mnn_pair_map_mnn_forward_type_shared_ptr_runtime_shared_ptr_runtime
            *>(
        new std::pair<std::map<MNNForwardType, std::shared_ptr<MNN::Runtime>>,
                      std::shared_ptr<MNN::Runtime>>(
            ::MNN::Express::Executor::getRuntime()));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_executor_make_cache(
    ailo_mnn_express_executor *self,
    const ailo_mnn_vector_shared_ptr_express_expr *expr, ailo_bool force_cpu,
    ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(self, "self is required");
    require(expr, "expr is required");
    reinterpret_cast<MNN::Express::Executor *>(self)->makeCache(
        *reinterpret_cast<
            const std::vector<std::shared_ptr<MNN::Express::Expr>> *>(expr),
        static_cast<bool>(force_cpu));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_executor_new_executor(
    ailo_mnn_mnn_forward_type type, const ailo_mnn_backend_config *config,
    int number_thread, ailo_mnn_shared_ptr_express_executor **out,
    ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(config, "config is required");
    *out = reinterpret_cast<ailo_mnn_shared_ptr_express_executor *>(
        new std::shared_ptr<MNN::Express::Executor>(
            ::MNN::Express::Executor::newExecutor(
                static_cast<MNNForwardType>(type),
                *reinterpret_cast<const MNN::BackendConfig *>(config),
                static_cast<int>(number_thread))));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_executor_register_sub_graph(
    ailo_mnn_express_executor *self, const ailo_mnn_string *submodule_name,
    const ailo_mnn_vector_express_varp *outputs,
    const ailo_mnn_vector_express_varp *inputs, ailo_bool *out,
    ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "self is required");
    require(submodule_name, "submodule_name is required");
    require(outputs, "outputs is required");
    require(inputs, "inputs is required");
    *out = static_cast<ailo_bool>(
        reinterpret_cast<MNN::Express::Executor *>(self)->registerSubGraph(
            *reinterpret_cast<const std::string *>(submodule_name),
            *reinterpret_cast<const std::vector<MNN::Express::VARP> *>(outputs),
            *reinterpret_cast<const std::vector<MNN::Express::VARP> *>(
                inputs)));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_executor_reset_profile(
    ailo_mnn_express_executor *self, ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(self, "self is required");
    reinterpret_cast<MNN::Express::Executor *>(self)->resetProfile();
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_executor_set_call_back(
    ailo_mnn_express_executor *self, ailo_mnn_tensor_callback_op_info *before,
    ailo_mnn_tensor_callback_op_info *after, ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(self, "self is required");
    require(before, "before is required");
    require(after, "after is required");
    reinterpret_cast<MNN::Express::Executor *>(self)->setCallBack(
        std::move(*reinterpret_cast<
                  std::function<bool(const std::vector<MNN::Tensor *> &,
                                     const MNN::OperatorInfo *)> *>(before)),
        std::move(*reinterpret_cast<
                  std::function<bool(const std::vector<MNN::Tensor *> &,
                                     const MNN::OperatorInfo *)> *>(after)));
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_express_executor_set_global_executor_config(
    ailo_mnn_express_executor *self, ailo_mnn_mnn_forward_type type,
    const ailo_mnn_backend_config *config, int number_thread,
    ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(self, "self is required");
    require(config, "config is required");
    reinterpret_cast<MNN::Express::Executor *>(self)->setGlobalExecutorConfig(
        static_cast<MNNForwardType>(type),
        *reinterpret_cast<const MNN::BackendConfig *>(config),
        static_cast<int>(number_thread));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_executor_set_lazy_compute_mode(
    ailo_mnn_express_executor *self, ailo_u32 mode, ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(self, "self is required");
    reinterpret_cast<MNN::Express::Executor *>(self)->setLazyComputeMode(
        static_cast<uint32_t>(mode));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_executor_subgraph(
    ailo_mnn_express_executor *self,
    ailo_mnn_map_string_shared_ptr_express_executor_sub_graph **out,
    ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "self is required");
    *out = reinterpret_cast<
        ailo_mnn_map_string_shared_ptr_express_executor_sub_graph *>(
        &(reinterpret_cast<MNN::Express::Executor *>(self)->subgraph()));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_executor_free(
    ailo_mnn_express_executor *self, ailo_error *error) {
  return ailo::client::boundary(
      error, [&] { delete reinterpret_cast<MNN::Express::Executor *>(self); });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_executor_scope_current(
    const ailo_mnn_shared_ptr_express_executor **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    *out = reinterpret_cast<const ailo_mnn_shared_ptr_express_executor *>(
        new std::shared_ptr<MNN::Express::Executor>(
            ::MNN::Express::ExecutorScope::Current()));
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_express_executor_scope_new_const_std_shared_ptr_executor(
    const ailo_mnn_shared_ptr_express_executor *current,
    ailo_mnn_express_executor_scope **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(current, "current is required");
    *out = reinterpret_cast<ailo_mnn_express_executor_scope *>(
        new MNN::Express::ExecutorScope(
            *reinterpret_cast<const std::shared_ptr<MNN::Express::Executor> *>(
                current)));
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_express_executor_scope_new_const_std_string_const_std_shared_ptr_executor(
    const ailo_mnn_string *scope_name,
    const ailo_mnn_shared_ptr_express_executor *current,
    ailo_mnn_express_executor_scope **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(scope_name, "scope_name is required");
    require(current, "current is required");
    *out = reinterpret_cast<ailo_mnn_express_executor_scope *>(
        new MNN::Express::ExecutorScope(
            *reinterpret_cast<const std::string *>(scope_name),
            *reinterpret_cast<const std::shared_ptr<MNN::Express::Executor> *>(
                current)));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_executor_scope_free(
    ailo_mnn_express_executor_scope *self, ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    delete reinterpret_cast<MNN::Express::ExecutorScope *>(self);
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_expr_create_tensor_bool(
    ailo_mnn_tensor *tensor, ailo_bool own,
    ailo_mnn_shared_ptr_express_expr **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    *out = reinterpret_cast<ailo_mnn_shared_ptr_express_expr *>(
        new std::shared_ptr<MNN::Express::Expr>(::MNN::Express::Expr::create(
            reinterpret_cast<MNN::Tensor *>(tensor), static_cast<bool>(own))));
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_express_expr_create_variable_info_const_void_varp_input_type_memory_type(
    ailo_mnn_express_variable_info *info, const void *ptr,
    ailo_mnn_express_varp_input_type type,
    ailo_mnn_express_expr_memory_type copy,
    ailo_mnn_shared_ptr_express_expr **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(info, "info is required");
    *out = reinterpret_cast<ailo_mnn_shared_ptr_express_expr *>(
        new std::shared_ptr<MNN::Express::Expr>(::MNN::Express::Expr::create(
            std::move(*reinterpret_cast<MNN::Express::Variable::Info *>(info)),
            reinterpret_cast<const void *>(ptr),
            static_cast<MNN::Express::VARP::InputType>(type),
            static_cast<MNN::Express::Expr::MemoryType>(copy))));
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_express_expr_create_const_op_t_std_vector_varp_int(
    const ailo_mnn_op_t *op, const ailo_mnn_vector_express_varp *inputs,
    int output_size, ailo_mnn_shared_ptr_express_expr **out,
    ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(inputs, "inputs is required");
    *out = reinterpret_cast<ailo_mnn_shared_ptr_express_expr *>(
        new std::shared_ptr<MNN::Express::Expr>(::MNN::Express::Expr::create(
            reinterpret_cast<const MNN::OpT *>(op),
            *reinterpret_cast<const std::vector<MNN::Express::VARP> *>(inputs),
            static_cast<int>(output_size))));
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_express_expr_create_std_shared_ptr_buffer_storage_std_vector_varp_int(
    const ailo_mnn_shared_ptr_buffer_storage *extra,
    ailo_mnn_vector_express_varp *inputs, int output_size,
    ailo_mnn_shared_ptr_express_expr **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(extra, "extra is required");
    require(inputs, "inputs is required");
    *out = reinterpret_cast<ailo_mnn_shared_ptr_express_expr *>(
        new std::shared_ptr<MNN::Express::Expr>(::MNN::Express::Expr::create(
            *reinterpret_cast<const std::shared_ptr<MNN::BufferStorage> *>(
                extra),
            std::move(
                *reinterpret_cast<std::vector<MNN::Express::VARP> *>(inputs)),
            static_cast<int>(output_size))));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_expr_extra(
    const ailo_mnn_express_expr *self, ailo_mnn_shared_ptr_buffer_storage **out,
    ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "self is required");
    *out = reinterpret_cast<ailo_mnn_shared_ptr_buffer_storage *>(
        new std::shared_ptr<MNN::BufferStorage>(
            reinterpret_cast<const MNN::Express::Expr *>(self)->extra()));
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_express_expr_get(const ailo_mnn_express_expr *self,
                          const ailo_mnn_op **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "self is required");
    *out = reinterpret_cast<const ailo_mnn_op *>(
        reinterpret_cast<const MNN::Express::Expr *>(self)->get());
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_expr_input_type(
    const ailo_mnn_express_expr *self, ailo_mnn_express_varp_input_type *out,
    ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "self is required");
    *out = static_cast<ailo_mnn_express_varp_input_type>(
        reinterpret_cast<const MNN::Express::Expr *>(self)->inputType());
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_expr_inputs(
    const ailo_mnn_express_expr *self, const ailo_mnn_vector_express_varp **out,
    ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "self is required");
    *out = reinterpret_cast<const ailo_mnn_vector_express_varp *>(
        &(reinterpret_cast<const MNN::Express::Expr *>(self)->inputs()));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_expr_inside_view(
    const ailo_mnn_express_expr *self,
    ailo_mnn_shared_ptr_express_expr_inside **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "self is required");
    *out = reinterpret_cast<ailo_mnn_shared_ptr_express_expr_inside *>(
        new std::shared_ptr<MNN::Express::Expr::Inside>(
            reinterpret_cast<const MNN::Express::Expr *>(self)->inside()));
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_express_expr_name(const ailo_mnn_express_expr *self,
                           const ailo_mnn_string **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "self is required");
    *out = reinterpret_cast<const ailo_mnn_string *>(
        &(reinterpret_cast<const MNN::Express::Expr *>(self)->name()));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_expr_output_info(
    const ailo_mnn_express_expr *self, int index,
    ailo_mnn_express_variable_info **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "self is required");
    *out = reinterpret_cast<ailo_mnn_express_variable_info *>(
        reinterpret_cast<const MNN::Express::Expr *>(self)->outputInfo(
            static_cast<int>(index)));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_expr_output_name(
    ailo_mnn_express_expr *self, int index, const ailo_mnn_string **out,
    ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "self is required");
    *out = reinterpret_cast<const ailo_mnn_string *>(
        &(reinterpret_cast<MNN::Express::Expr *>(self)->outputName(
            static_cast<int>(index))));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_expr_output_size(
    const ailo_mnn_express_expr *self, int *out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "self is required");
    *out = static_cast<int>(
        reinterpret_cast<const MNN::Express::Expr *>(self)->outputSize());
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_expr_outputs(
    const ailo_mnn_express_expr *self,
    const ailo_mnn_vector_weak_ptr_express_expr **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "self is required");
    *out = reinterpret_cast<const ailo_mnn_vector_weak_ptr_express_expr *>(
        &(reinterpret_cast<const MNN::Express::Expr *>(self)->outputs()));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_expr_replace(
    const ailo_mnn_shared_ptr_express_expr *old_expr,
    const ailo_mnn_shared_ptr_express_expr *new_expr, ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(old_expr, "old_expr is required");
    require(new_expr, "new_expr is required");
    ::MNN::Express::Expr::replace(
        *reinterpret_cast<const std::shared_ptr<MNN::Express::Expr> *>(
            old_expr),
        *reinterpret_cast<const std::shared_ptr<MNN::Express::Expr> *>(
            new_expr));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_expr_require_info(
    ailo_mnn_express_expr *self, ailo_bool *out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "self is required");
    *out = static_cast<ailo_bool>(
        reinterpret_cast<MNN::Express::Expr *>(self)->requireInfo());
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_expr_set_info_dirty(
    ailo_mnn_express_expr *self, ailo_bool *out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "self is required");
    *out = static_cast<ailo_bool>(
        reinterpret_cast<MNN::Express::Expr *>(self)->setInfoDirty());
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_express_expr_set_name(ailo_mnn_express_expr *self,
                               const ailo_mnn_string *name, ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(self, "self is required");
    require(name, "name is required");
    reinterpret_cast<MNN::Express::Expr *>(self)->setName(
        *reinterpret_cast<const std::string *>(name));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_expr_set_visited(
    ailo_mnn_express_expr *self, ailo_bool visited, ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(self, "self is required");
    reinterpret_cast<MNN::Express::Expr *>(self)->setVisited(
        static_cast<bool>(visited));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_expr_valid(
    const ailo_mnn_express_expr *self, ailo_bool *out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "self is required");
    *out = static_cast<ailo_bool>(
        reinterpret_cast<const MNN::Express::Expr *>(self)->valid());
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_expr_visit(
    const ailo_mnn_shared_ptr_express_expr *expr,
    const ailo_mnn_expr_callback *before, const ailo_mnn_expr_callback *after,
    ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(expr, "expr is required");
    require(before, "before is required");
    require(after, "after is required");
    ::MNN::Express::Expr::visit(
        *reinterpret_cast<const std::shared_ptr<MNN::Express::Expr> *>(expr),
        *reinterpret_cast<
            const std::function<bool(std::shared_ptr<MNN::Express::Expr>)> *>(
            before),
        *reinterpret_cast<
            const std::function<bool(std::shared_ptr<MNN::Express::Expr>)> *>(
            after));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_expr_visit_outputs(
    ailo_mnn_express_expr *self, const ailo_mnn_expr_callback_index *visit,
    ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(self, "self is required");
    require(visit, "visit is required");
    reinterpret_cast<MNN::Express::Expr *>(self)->visitOutputs(
        *reinterpret_cast<const std::function<bool(
            std::shared_ptr<MNN::Express::Expr>, int)> *>(visit));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_expr_visited(
    const ailo_mnn_express_expr *self, ailo_bool *out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "self is required");
    *out = static_cast<ailo_bool>(
        reinterpret_cast<const MNN::Express::Expr *>(self)->visited());
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_express_expr_free(ailo_mnn_express_expr *self, ailo_error *error) {
  return ailo::client::boundary(
      error, [&] { delete reinterpret_cast<MNN::Express::Expr *>(self); });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_module_add_parameter(
    ailo_mnn_express_module *self, const ailo_mnn_express_varp *parameter,
    int *out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "self is required");
    require(parameter, "parameter is required");
    *out = static_cast<int>(
        reinterpret_cast<MNN::Express::Module *>(self)->addParameter(
            *reinterpret_cast<const MNN::Express::VARP *>(parameter)));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_module_clear_cache(
    ailo_mnn_express_module *self, ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(self, "self is required");
    reinterpret_cast<MNN::Express::Module *>(self)->clearCache();
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_module_clone_clone_context_const(
    const ailo_mnn_express_module *self,
    ailo_mnn_express_module_clone_context *ctx, ailo_mnn_express_module **out,
    ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "self is required");
    *out = reinterpret_cast<ailo_mnn_express_module *>(
        reinterpret_cast<const MNN::Express::Module *>(self)->clone(
            reinterpret_cast<MNN::Express::Module::CloneContext *>(ctx)));
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_express_module_clone_const_module_const_bool(
    const ailo_mnn_express_module *module, ailo_bool share_params,
    ailo_mnn_express_module **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    *out = reinterpret_cast<ailo_mnn_express_module *>(
        ::MNN::Express::Module::clone(
            reinterpret_cast<const MNN::Express::Module *>(module),
            static_cast<bool>(share_params)));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_module_create_empty(
    const ailo_mnn_vector_express_varp *parameters,
    ailo_mnn_express_module **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(parameters, "parameters is required");
    *out = reinterpret_cast<ailo_mnn_express_module *>(
        ::MNN::Express::Module::createEmpty(
            *reinterpret_cast<const std::vector<MNN::Express::VARP> *>(
                parameters)));
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_express_module_destroy(ailo_mnn_express_module *m, ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    ::MNN::Express::Module::destroy(
        reinterpret_cast<MNN::Express::Module *>(m));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_module_extract(
    const ailo_mnn_vector_express_varp *inputs,
    const ailo_mnn_vector_express_varp *outputs, ailo_bool fortrain,
    const ailo_mnn_map_string_express_sub_graph *sub_graph,
    ailo_mnn_express_module **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(inputs, "inputs is required");
    require(outputs, "outputs is required");
    require(sub_graph, "sub_graph is required");
    *out = reinterpret_cast<ailo_mnn_express_module *>(
        ::MNN::Express::Module::extract(
            *reinterpret_cast<const std::vector<MNN::Express::VARP> *>(inputs),
            *reinterpret_cast<const std::vector<MNN::Express::VARP> *>(outputs),
            static_cast<bool>(fortrain),
            *reinterpret_cast<
                const std::map<std::string, MNN::Express::SubGraph> *>(
                sub_graph)));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_module_forward(
    ailo_mnn_express_module *self, const ailo_mnn_express_varp *input,
    ailo_mnn_express_varp **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "self is required");
    require(input, "input is required");
    *out = reinterpret_cast<ailo_mnn_express_varp *>(new MNN::Express::VARP(
        reinterpret_cast<MNN::Express::Module *>(self)->forward(
            *reinterpret_cast<const MNN::Express::VARP *>(input))));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_module_get_children(
    const ailo_mnn_express_module *self,
    ailo_mnn_vector_shared_ptr_express_module **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "self is required");
    *out = reinterpret_cast<ailo_mnn_vector_shared_ptr_express_module *>(
        new std::vector<std::shared_ptr<MNN::Express::Module>>(
            reinterpret_cast<const MNN::Express::Module *>(self)
                ->getChildren()));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_module_get_info(
    const ailo_mnn_express_module *self,
    const ailo_mnn_express_module_info **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "self is required");
    *out = reinterpret_cast<const ailo_mnn_express_module_info *>(
        reinterpret_cast<const MNN::Express::Module *>(self)->getInfo());
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_module_get_is_training(
    ailo_mnn_express_module *self, ailo_bool *out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "self is required");
    *out = static_cast<ailo_bool>(
        reinterpret_cast<MNN::Express::Module *>(self)->getIsTraining());
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_express_module_load_const_std_vector_std_string_const_std_vector_std_string_const_char_const_config(
    const ailo_mnn_vector_string *inputs, const ailo_mnn_vector_string *outputs,
    const char *file_name, const ailo_mnn_express_module_config *config,
    ailo_mnn_express_module **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(inputs, "inputs is required");
    require(outputs, "outputs is required");
    *out = reinterpret_cast<ailo_mnn_express_module *>(
        ::MNN::Express::Module::load(
            *reinterpret_cast<const std::vector<std::string> *>(inputs),
            *reinterpret_cast<const std::vector<std::string> *>(outputs),
            reinterpret_cast<const char *>(file_name),
            reinterpret_cast<const MNN::Express::Module::Config *>(config)));
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_express_module_load_const_std_vector_std_string_const_std_vector_std_string_const_char_const_std_shared_ptr_mnn_express_executor_runtime_manager_const_config(
    const ailo_mnn_vector_string *inputs, const ailo_mnn_vector_string *outputs,
    const char *file_name,
    const ailo_mnn_shared_ptr_express_executor_runtime_manager *rt_mgr,
    const ailo_mnn_express_module_config *config, ailo_mnn_express_module **out,
    ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(inputs, "inputs is required");
    require(outputs, "outputs is required");
    require(rt_mgr, "rt_mgr is required");
    *out = reinterpret_cast<ailo_mnn_express_module *>(
        ::MNN::Express::Module::load(
            *reinterpret_cast<const std::vector<std::string> *>(inputs),
            *reinterpret_cast<const std::vector<std::string> *>(outputs),
            reinterpret_cast<const char *>(file_name),
            *reinterpret_cast<const std::shared_ptr<
                MNN::Express::Executor::RuntimeManager> *>(rt_mgr),
            reinterpret_cast<const MNN::Express::Module::Config *>(config)));
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_express_module_load_const_std_vector_std_string_const_std_vector_std_string_const_uint8_t_size_t_const_config(
    const ailo_mnn_vector_string *inputs, const ailo_mnn_vector_string *outputs,
    const unsigned char *buffer, size_t length,
    const ailo_mnn_express_module_config *config, ailo_mnn_express_module **out,
    ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(inputs, "inputs is required");
    require(outputs, "outputs is required");
    *out = reinterpret_cast<ailo_mnn_express_module *>(
        ::MNN::Express::Module::load(
            *reinterpret_cast<const std::vector<std::string> *>(inputs),
            *reinterpret_cast<const std::vector<std::string> *>(outputs),
            reinterpret_cast<const uint8_t *>(buffer),
            static_cast<size_t>(length),
            reinterpret_cast<const MNN::Express::Module::Config *>(config)));
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_express_module_load_const_std_vector_std_string_const_std_vector_std_string_const_uint8_t_size_t_const_std_shared_ptr_mnn_express_executor_runtime_manager_const_config(
    const ailo_mnn_vector_string *inputs, const ailo_mnn_vector_string *outputs,
    const unsigned char *buffer, size_t length,
    const ailo_mnn_shared_ptr_express_executor_runtime_manager *rt_mgr,
    const ailo_mnn_express_module_config *config, ailo_mnn_express_module **out,
    ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(inputs, "inputs is required");
    require(outputs, "outputs is required");
    require(rt_mgr, "rt_mgr is required");
    *out = reinterpret_cast<ailo_mnn_express_module *>(
        ::MNN::Express::Module::load(
            *reinterpret_cast<const std::vector<std::string> *>(inputs),
            *reinterpret_cast<const std::vector<std::string> *>(outputs),
            reinterpret_cast<const uint8_t *>(buffer),
            static_cast<size_t>(length),
            *reinterpret_cast<const std::shared_ptr<
                MNN::Express::Executor::RuntimeManager> *>(rt_mgr),
            reinterpret_cast<const MNN::Express::Module::Config *>(config)));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_module_load_parameters(
    ailo_mnn_express_module *self,
    const ailo_mnn_vector_express_varp *parameters, ailo_bool *out,
    ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "self is required");
    require(parameters, "parameters is required");
    *out = static_cast<ailo_bool>(
        reinterpret_cast<MNN::Express::Module *>(self)->loadParameters(
            *reinterpret_cast<const std::vector<MNN::Express::VARP> *>(
                parameters)));
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_express_module_name(const ailo_mnn_express_module *self,
                             const ailo_mnn_string **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "self is required");
    *out = reinterpret_cast<const ailo_mnn_string *>(
        &(reinterpret_cast<const MNN::Express::Module *>(self)->name()));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_module_on_forward(
    ailo_mnn_express_module *self, const ailo_mnn_vector_express_varp *inputs,
    ailo_mnn_vector_express_varp **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "self is required");
    require(inputs, "inputs is required");
    *out = reinterpret_cast<ailo_mnn_vector_express_varp *>(
        new std::vector<MNN::Express::VARP>(
            reinterpret_cast<MNN::Express::Module *>(self)->onForward(
                *reinterpret_cast<const std::vector<MNN::Express::VARP> *>(
                    inputs))));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_module_parameters(
    const ailo_mnn_express_module *self, ailo_mnn_vector_express_varp **out,
    ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "self is required");
    *out = reinterpret_cast<ailo_mnn_vector_express_varp *>(
        new std::vector<MNN::Express::VARP>(
            reinterpret_cast<const MNN::Express::Module *>(self)
                ->parameters()));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_module_register_model(
    ailo_mnn_express_module *self,
    const ailo_mnn_vector_shared_ptr_express_module *children,
    ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(self, "self is required");
    require(children, "children is required");
    reinterpret_cast<MNN::Express::Module *>(self)->registerModel(
        *reinterpret_cast<
            const std::vector<std::shared_ptr<MNN::Express::Module>> *>(
            children));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_module_set_is_training(
    ailo_mnn_express_module *self, ailo_bool is_training, ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(self, "self is required");
    reinterpret_cast<MNN::Express::Module *>(self)->setIsTraining(
        static_cast<bool>(is_training));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_module_set_name(
    ailo_mnn_express_module *self, const ailo_mnn_string *name,
    ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(self, "self is required");
    require(name, "name is required");
    reinterpret_cast<MNN::Express::Module *>(self)->setName(
        *reinterpret_cast<const std::string *>(name));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_module_set_parameter(
    ailo_mnn_express_module *self, const ailo_mnn_express_varp *parameter,
    int index, ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(self, "self is required");
    require(parameter, "parameter is required");
    reinterpret_cast<MNN::Express::Module *>(self)->setParameter(
        *reinterpret_cast<const MNN::Express::VARP *>(parameter),
        static_cast<int>(index));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_module_set_type(
    ailo_mnn_express_module *self, const ailo_mnn_string *type,
    ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(self, "self is required");
    require(type, "type is required");
    reinterpret_cast<MNN::Express::Module *>(self)->setType(
        *reinterpret_cast<const std::string *>(type));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_module_trace_or_optimize(
    ailo_mnn_express_module *self, ailo_mnn_interpreter_session_mode stage,
    int *out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "self is required");
    *out = static_cast<int>(
        reinterpret_cast<MNN::Express::Module *>(self)->traceOrOptimize(
            static_cast<MNN::Interpreter::SessionMode>(stage)));
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_express_module_type(const ailo_mnn_express_module *self,
                             const ailo_mnn_string **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "self is required");
    *out = reinterpret_cast<const ailo_mnn_string *>(new std::string(
        reinterpret_cast<const MNN::Express::Module *>(self)->type()));
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_express_module_free(ailo_mnn_express_module *self, ailo_error *error) {
  return ailo::client::boundary(
      error, [&] { delete reinterpret_cast<MNN::Express::Module *>(self); });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_optimizer_parameters_new(
    int n, ailo_mnn_express_optimizer_parameters **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    *out = reinterpret_cast<ailo_mnn_express_optimizer_parameters *>(
        new MNN::Express::Optimizer::Parameters(static_cast<int>(n)));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_optimizer_parameters_get(
    const ailo_mnn_express_optimizer_parameters *self, float **out,
    ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "self is required");
    *out = reinterpret_cast<float *>(
        reinterpret_cast<const MNN::Express::Optimizer::Parameters *>(self)
            ->get());
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_optimizer_parameters_size(
    const ailo_mnn_express_optimizer_parameters *self, int *out,
    ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "self is required");
    *out = static_cast<int>(
        reinterpret_cast<const MNN::Express::Optimizer::Parameters *>(self)
            ->size());
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_optimizer_parameters_free(
    ailo_mnn_express_optimizer_parameters *self, ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    delete reinterpret_cast<MNN::Express::Optimizer::Parameters *>(self);
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_optimizer_create(
    const ailo_mnn_express_optimizer_config *config,
    ailo_mnn_shared_ptr_express_optimizer **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(config, "config is required");
    *out = reinterpret_cast<ailo_mnn_shared_ptr_express_optimizer *>(
        new std::shared_ptr<MNN::Express::Optimizer>(
            ::MNN::Express::Optimizer::create(
                *reinterpret_cast<const MNN::Express::Optimizer::Config *>(
                    config))));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_optimizer_on_execute(
    ailo_mnn_express_optimizer *self,
    const ailo_mnn_vector_express_varp *outputs,
    const ailo_mnn_shared_ptr_express_optimizer_parameters *parameters,
    ailo_bool *out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "self is required");
    require(outputs, "outputs is required");
    require(parameters, "parameters is required");
    *out = static_cast<ailo_bool>(
        reinterpret_cast<MNN::Express::Optimizer *>(self)->onExecute(
            *reinterpret_cast<const std::vector<MNN::Express::VARP> *>(outputs),
            *reinterpret_cast<
                const std::shared_ptr<MNN::Express::Optimizer::Parameters> *>(
                parameters)));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_optimizer_on_get_parameters(
    ailo_mnn_express_optimizer *self,
    const ailo_mnn_vector_express_varp *outputs,
    ailo_mnn_shared_ptr_express_optimizer_parameters **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "self is required");
    require(outputs, "outputs is required");
    *out = reinterpret_cast<ailo_mnn_shared_ptr_express_optimizer_parameters *>(
        new std::shared_ptr<MNN::Express::Optimizer::Parameters>(
            reinterpret_cast<MNN::Express::Optimizer *>(self)->onGetParameters(
                *reinterpret_cast<const std::vector<MNN::Express::VARP> *>(
                    outputs))));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_optimizer_on_measure(
    ailo_mnn_express_optimizer *self,
    const ailo_mnn_vector_express_varp *outputs,
    const ailo_mnn_shared_ptr_express_optimizer_parameters *parameters,
    ailo_mnn_express_optimizer_cost **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "self is required");
    require(outputs, "outputs is required");
    require(parameters, "parameters is required");
    *out = reinterpret_cast<ailo_mnn_express_optimizer_cost *>(
        new MNN::Express::Optimizer::Cost(
            reinterpret_cast<MNN::Express::Optimizer *>(self)->onMeasure(
                *reinterpret_cast<const std::vector<MNN::Express::VARP> *>(
                    outputs),
                *reinterpret_cast<const std::shared_ptr<
                    MNN::Express::Optimizer::Parameters> *>(parameters))));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_optimizer_free(
    ailo_mnn_express_optimizer *self, ailo_error *error) {
  return ailo::client::boundary(
      error, [&] { delete reinterpret_cast<MNN::Express::Optimizer *>(self); });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_scope_content(
    const ailo_mnn_express_scope *self, void **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "self is required");
    *out = reinterpret_cast<void *>(
        reinterpret_cast<const MNN::Express::Scope<void *> *>(self)->Content());
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_scope_current(
    const ailo_mnn_express_scope *self,
    const ailo_mnn_express_scope_scoped_content **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "self is required");
    require(reinterpret_cast<const MNN::Express::Scope<void *> *>(self)
                    ->ScopedLevel() > 0,
            "Scope stack is empty", AILO_OUT_OF_RANGE);
    *out = reinterpret_cast<const ailo_mnn_express_scope_scoped_content *>(
        &(reinterpret_cast<const MNN::Express::Scope<void *> *>(self)
              ->Current()));
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_express_scope_enter_scope_const_scoped_content(
    ailo_mnn_express_scope *self,
    const ailo_mnn_express_scope_scoped_content *current, ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(self, "self is required");
    require(current, "current is required");
    reinterpret_cast<MNN::Express::Scope<void *> *>(self)->EnterScope(
        *reinterpret_cast<const MNN::Express::Scope<void *>::ScopedContent *>(
            current));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_scope_enter_scope_const_t(
    ailo_mnn_express_scope *self, void *current, ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(self, "self is required");
    reinterpret_cast<MNN::Express::Scope<void *> *>(self)->EnterScope(
        reinterpret_cast<void *>(current));
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_express_scope_enter_scope_const_std_string_const_t(
    ailo_mnn_express_scope *self, const ailo_mnn_string *scope_name,
    void *current, ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(self, "self is required");
    require(scope_name, "scope_name is required");
    reinterpret_cast<MNN::Express::Scope<void *> *>(self)->EnterScope(
        *reinterpret_cast<const std::string *>(scope_name),
        reinterpret_cast<void *>(current));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_scope_exit_scope(
    ailo_mnn_express_scope *self, ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(self, "self is required");
    require(reinterpret_cast<const MNN::Express::Scope<void *> *>(self)
                    ->ScopedLevel() > 0,
            "Scope stack is empty", AILO_OUT_OF_RANGE);
    reinterpret_cast<MNN::Express::Scope<void *> *>(self)->ExitScope();
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_express_scope_new(ailo_mnn_express_scope **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    *out = reinterpret_cast<ailo_mnn_express_scope *>(
        new MNN::Express::Scope<void *>());
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_scope_scoped_level(
    const ailo_mnn_express_scope *self, int *out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "self is required");
    *out = static_cast<int>(
        reinterpret_cast<const MNN::Express::Scope<void *> *>(self)
            ->ScopedLevel());
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_express_scope_free(ailo_mnn_express_scope *self, ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    delete reinterpret_cast<MNN::Express::Scope<void *> *>(self);
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_varp_new_default(
    ailo_mnn_express_varp **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    *out = reinterpret_cast<ailo_mnn_express_varp *>(new MNN::Express::VARP());
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_express_varp_new_varp(ailo_mnn_express_varp *var,
                               ailo_mnn_express_varp **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(var, "var is required");
    *out = reinterpret_cast<ailo_mnn_express_varp *>(new MNN::Express::VARP(
        std::move(*reinterpret_cast<MNN::Express::VARP *>(var))));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_varp_new_variable(
    ailo_mnn_express_variable *c, ailo_mnn_express_varp **out,
    ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    *out = reinterpret_cast<ailo_mnn_express_varp *>(
        new MNN::Express::VARP(reinterpret_cast<MNN::Express::Variable *>(c)));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_varp_new_const_varp(
    const ailo_mnn_express_varp *var, ailo_mnn_express_varp **out,
    ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(var, "var is required");
    *out = reinterpret_cast<ailo_mnn_express_varp *>(new MNN::Express::VARP(
        *reinterpret_cast<const MNN::Express::VARP *>(var)));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_varp_new_std_shared_ptr_variable(
    const ailo_mnn_shared_ptr_express_variable *c, ailo_mnn_express_varp **out,
    ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(c, "c is required");
    *out = reinterpret_cast<ailo_mnn_express_varp *>(new MNN::Express::VARP(
        *reinterpret_cast<const std::shared_ptr<MNN::Express::Variable> *>(c)));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_varp_fix(
    const ailo_mnn_express_varp *self, ailo_mnn_express_varp_input_type type,
    ailo_bool *out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "self is required");
    *out = static_cast<ailo_bool>(
        reinterpret_cast<const MNN::Express::VARP *>(self)->fix(
            static_cast<MNN::Express::VARP::InputType>(type)));
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_express_varp_get(const ailo_mnn_express_varp *self,
                          ailo_mnn_express_variable **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "self is required");
    *out = reinterpret_cast<ailo_mnn_express_variable *>(
        reinterpret_cast<const MNN::Express::VARP *>(self)->get());
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_varp_mean(
    const ailo_mnn_express_varp *self, const ailo_mnn_vector_int *dims,
    ailo_mnn_express_varp **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "self is required");
    require(dims, "dims is required");
    *out = reinterpret_cast<ailo_mnn_express_varp *>(new MNN::Express::VARP(
        reinterpret_cast<const MNN::Express::VARP *>(self)->mean(
            *reinterpret_cast<const std::vector<int> *>(dims))));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_varp_multiply(
    const ailo_mnn_express_varp *self, const ailo_mnn_express_varp *var,
    ailo_mnn_express_varp **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "self is required");
    require(var, "var is required");
    *out = reinterpret_cast<ailo_mnn_express_varp *>(new MNN::Express::VARP(
        reinterpret_cast<const MNN::Express::VARP *>(self)->operator*(
            *reinterpret_cast<const MNN::Express::VARP *>(var))));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_varp_add(
    const ailo_mnn_express_varp *self, const ailo_mnn_express_varp *var,
    ailo_mnn_express_varp **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "self is required");
    require(var, "var is required");
    *out = reinterpret_cast<ailo_mnn_express_varp *>(new MNN::Express::VARP(
        reinterpret_cast<const MNN::Express::VARP *>(self)->operator+(
            *reinterpret_cast<const MNN::Express::VARP *>(var))));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_varp_subtract(
    const ailo_mnn_express_varp *self, const ailo_mnn_express_varp *var,
    ailo_mnn_express_varp **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "self is required");
    require(var, "var is required");
    *out = reinterpret_cast<ailo_mnn_express_varp *>(new MNN::Express::VARP(
        reinterpret_cast<const MNN::Express::VARP *>(self)->operator-(
            *reinterpret_cast<const MNN::Express::VARP *>(var))));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_varp_pointer(
    const ailo_mnn_express_varp *self, ailo_mnn_express_variable **out,
    ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "self is required");
    *out = reinterpret_cast<ailo_mnn_express_variable *>(
        reinterpret_cast<const MNN::Express::VARP *>(self)->operator->());
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_varp_divide(
    const ailo_mnn_express_varp *self, const ailo_mnn_express_varp *var,
    ailo_mnn_express_varp **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "self is required");
    require(var, "var is required");
    *out = reinterpret_cast<ailo_mnn_express_varp *>(new MNN::Express::VARP(
        reinterpret_cast<const MNN::Express::VARP *>(self)->operator/(
            *reinterpret_cast<const MNN::Express::VARP *>(var))));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_varp_less(
    const ailo_mnn_express_varp *self, const ailo_mnn_express_varp *var,
    ailo_bool *out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "self is required");
    require(var, "var is required");
    *out = static_cast<ailo_bool>(
        reinterpret_cast<const MNN::Express::VARP *>(self)->operator<(
            *reinterpret_cast<const MNN::Express::VARP *>(var)));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_varp_less_equal(
    const ailo_mnn_express_varp *self, const ailo_mnn_express_varp *var,
    ailo_bool *out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "self is required");
    require(var, "var is required");
    *out = static_cast<ailo_bool>(
        reinterpret_cast<const MNN::Express::VARP *>(self)->operator<=(
            *reinterpret_cast<const MNN::Express::VARP *>(var)));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_varp_assign_variable(
    ailo_mnn_express_varp *self, ailo_mnn_express_variable *var,
    ailo_mnn_express_varp **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "self is required");
    *out = reinterpret_cast<ailo_mnn_express_varp *>(
        &(reinterpret_cast<MNN::Express::VARP *>(self)->operator=(
            reinterpret_cast<MNN::Express::Variable *>(var))));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_varp_assign_const_varp(
    ailo_mnn_express_varp *self, const ailo_mnn_express_varp *var,
    ailo_mnn_express_varp **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "self is required");
    require(var, "var is required");
    *out = reinterpret_cast<ailo_mnn_express_varp *>(
        &(reinterpret_cast<MNN::Express::VARP *>(self)->operator=(
            *reinterpret_cast<const MNN::Express::VARP *>(var))));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_varp_equal(
    const ailo_mnn_express_varp *self, const ailo_mnn_express_varp *var,
    ailo_bool *out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "self is required");
    require(var, "var is required");
    *out = static_cast<ailo_bool>(
        reinterpret_cast<const MNN::Express::VARP *>(self)->operator==(
            *reinterpret_cast<const MNN::Express::VARP *>(var)));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_varp_set_order(
    ailo_mnn_express_varp *self, ailo_mnn_express_dimensionformat format,
    ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(self, "self is required");
    reinterpret_cast<MNN::Express::VARP *>(self)->setOrder(
        static_cast<MNN::Express::Dimensionformat>(format));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_varp_sum(
    const ailo_mnn_express_varp *self, const ailo_mnn_vector_int *dims,
    ailo_mnn_express_varp **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "self is required");
    require(dims, "dims is required");
    *out = reinterpret_cast<ailo_mnn_express_varp *>(new MNN::Express::VARP(
        reinterpret_cast<const MNN::Express::VARP *>(self)->sum(
            *reinterpret_cast<const std::vector<int> *>(dims))));
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_express_varp_free(ailo_mnn_express_varp *self, ailo_error *error) {
  return ailo::client::boundary(
      error, [&] { delete reinterpret_cast<MNN::Express::VARP *>(self); });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_variable_info_sync_size(
    ailo_mnn_express_variable_info *self, ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(self, "self is required");
    reinterpret_cast<MNN::Express::Variable::Info *>(self)->syncSize();
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_express_variable_compute(const ailo_mnn_vector_express_varp *vars,
                                  ailo_bool force_cpu, ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(vars, "vars is required");
    ::MNN::Express::Variable::compute(
        *reinterpret_cast<const std::vector<MNN::Express::VARP> *>(vars),
        static_cast<bool>(force_cpu));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_variable_copy_to_device_ptr(
    ailo_mnn_express_variable *self, void *device_ptr, int memory_type,
    ailo_bool *out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "self is required");
    *out = static_cast<ailo_bool>(
        reinterpret_cast<MNN::Express::Variable *>(self)->copyToDevicePtr(
            reinterpret_cast<void *>(device_ptr),
            static_cast<int>(memory_type)));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_variable_create(
    const ailo_mnn_shared_ptr_express_expr *expr, int index,
    ailo_mnn_express_varp **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(expr, "expr is required");
    *out = reinterpret_cast<ailo_mnn_express_varp *>(
        new MNN::Express::VARP(::MNN::Express::Variable::create(
            *reinterpret_cast<const std::shared_ptr<MNN::Express::Expr> *>(
                expr),
            static_cast<int>(index))));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_variable_expr(
    const ailo_mnn_express_variable *self,
    ailo_mnn_pair_shared_ptr_express_expr_int **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "self is required");
    *out = reinterpret_cast<ailo_mnn_pair_shared_ptr_express_expr_int *>(
        new std::pair<std::shared_ptr<MNN::Express::Expr>, int>(
            reinterpret_cast<const MNN::Express::Variable *>(self)->expr()));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_variable_get_execute_order(
    const ailo_mnn_vector_express_varp *output,
    ailo_mnn_vector_shared_ptr_express_expr **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(output, "output is required");
    *out = reinterpret_cast<ailo_mnn_vector_shared_ptr_express_expr *>(
        new std::vector<std::shared_ptr<MNN::Express::Expr>>(
            ::MNN::Express::Variable::getExecuteOrder(
                *reinterpret_cast<const std::vector<MNN::Express::VARP> *>(
                    output))));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_variable_get_info(
    ailo_mnn_express_variable *self, const ailo_mnn_express_variable_info **out,
    ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "self is required");
    *out = reinterpret_cast<const ailo_mnn_express_variable_info *>(
        reinterpret_cast<MNN::Express::Variable *>(self)->getInfo());
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_variable_get_input_and_output(
    const ailo_mnn_map_string_express_varp *all_variable,
    ailo_mnn_pair_map_string_express_varp_map_string_express_varp **out,
    ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(all_variable, "all_variable is required");
    *out = reinterpret_cast<
        ailo_mnn_pair_map_string_express_varp_map_string_express_varp *>(
        new std::pair<std::map<std::string, MNN::Express::VARP>,
                      std::map<std::string, MNN::Express::VARP>>(
            ::MNN::Express::Variable::getInputAndOutput(
                *reinterpret_cast<
                    const std::map<std::string, MNN::Express::VARP> *>(
                    all_variable))));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_variable_get_tensor(
    const ailo_mnn_express_variable *self, const ailo_mnn_tensor **out,
    ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "self is required");
    *out = reinterpret_cast<const ailo_mnn_tensor *>(
        reinterpret_cast<const MNN::Express::Variable *>(self)->getTensor());
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_variable_input(
    ailo_mnn_express_variable *self, const ailo_mnn_express_varp *src,
    ailo_bool *out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "self is required");
    require(src, "src is required");
    *out = static_cast<ailo_bool>(
        reinterpret_cast<MNN::Express::Variable *>(self)->input(
            *reinterpret_cast<const MNN::Express::VARP *>(src)));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_variable_link_number(
    const ailo_mnn_express_variable *self, size_t *out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "self is required");
    *out = static_cast<size_t>(
        reinterpret_cast<const MNN::Express::Variable *>(self)->linkNumber());
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_variable_load_const_char(
    const char *file_name, ailo_mnn_vector_express_varp **out,
    ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    *out = reinterpret_cast<ailo_mnn_vector_express_varp *>(
        new std::vector<MNN::Express::VARP>(::MNN::Express::Variable::load(
            reinterpret_cast<const char *>(file_name))));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_variable_load_const_uint8_t_size_t(
    const unsigned char *buffer, size_t length,
    ailo_mnn_vector_express_varp **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    *out = reinterpret_cast<ailo_mnn_vector_express_varp *>(
        new std::vector<MNN::Express::VARP>(::MNN::Express::Variable::load(
            reinterpret_cast<const uint8_t *>(buffer),
            static_cast<size_t>(length))));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_variable_load_map_const_char(
    const char *file_name, ailo_mnn_map_string_express_varp **out,
    ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    *out = reinterpret_cast<ailo_mnn_map_string_express_varp *>(
        new std::map<std::string, MNN::Express::VARP>(
            ::MNN::Express::Variable::loadMap(
                reinterpret_cast<const char *>(file_name))));
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_express_variable_load_map_const_uint8_t_size_t(
    const unsigned char *buffer, size_t length,
    ailo_mnn_map_string_express_varp **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    *out = reinterpret_cast<ailo_mnn_map_string_express_varp *>(
        new std::map<std::string, MNN::Express::VARP>(
            ::MNN::Express::Variable::loadMap(
                reinterpret_cast<const uint8_t *>(buffer),
                static_cast<size_t>(length))));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_variable_map_to_sequence(
    const ailo_mnn_map_string_express_varp *source,
    ailo_mnn_vector_express_varp **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(source, "source is required");
    *out = reinterpret_cast<ailo_mnn_vector_express_varp *>(
        new std::vector<MNN::Express::VARP>(
            ::MNN::Express::Variable::mapToSequence(
                *reinterpret_cast<
                    const std::map<std::string, MNN::Express::VARP> *>(
                    source))));
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_express_variable_name(const ailo_mnn_express_variable *self,
                               const ailo_mnn_string **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "self is required");
    *out = reinterpret_cast<const ailo_mnn_string *>(
        &(reinterpret_cast<const MNN::Express::Variable *>(self)->name()));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_variable_prepare_compute(
    const ailo_mnn_vector_express_varp *vars, ailo_bool force_cpu,
    ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(vars, "vars is required");
    ::MNN::Express::Variable::prepareCompute(
        *reinterpret_cast<const std::vector<MNN::Express::VARP> *>(vars),
        static_cast<bool>(force_cpu));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_variable_read_map(
    ailo_mnn_express_variable *self, const void **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "self is required");
    *out = reinterpret_cast<const void *>(
        reinterpret_cast<MNN::Express::Variable *>(self)->readMap<void>());
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_variable_replace(
    const ailo_mnn_express_varp *dst, const ailo_mnn_express_varp *src,
    ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(dst, "dst is required");
    require(src, "src is required");
    ::MNN::Express::Variable::replace(
        *reinterpret_cast<const MNN::Express::VARP *>(dst),
        *reinterpret_cast<const MNN::Express::VARP *>(src));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_variable_resize(
    ailo_mnn_express_variable *self, const ailo_mnn_vector_int *dims,
    ailo_bool *out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "self is required");
    require(dims, "dims is required");
    *out = static_cast<ailo_bool>(
        reinterpret_cast<MNN::Express::Variable *>(self)->resize(
            *reinterpret_cast<const std::vector<int> *>(dims)));
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_express_variable_save_const_std_vector_varp(
    const ailo_mnn_vector_express_varp *vars, ailo_mnn_vector_signed_char **out,
    ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(vars, "vars is required");
    *out = reinterpret_cast<ailo_mnn_vector_signed_char *>(
        new std::vector<int8_t>(::MNN::Express::Variable::save(
            *reinterpret_cast<const std::vector<MNN::Express::VARP> *>(vars))));
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_express_variable_save_const_std_vector_varp_net_t(
    const ailo_mnn_vector_express_varp *vars, ailo_mnn_net_t *dest,
    ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(vars, "vars is required");
    ::MNN::Express::Variable::save(
        *reinterpret_cast<const std::vector<MNN::Express::VARP> *>(vars),
        reinterpret_cast<MNN::NetT *>(dest));
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_express_variable_save_const_std_vector_varp_const_char(
    const ailo_mnn_vector_express_varp *vars, const char *file_name,
    ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(vars, "vars is required");
    ::MNN::Express::Variable::save(
        *reinterpret_cast<const std::vector<MNN::Express::VARP> *>(vars),
        reinterpret_cast<const char *>(file_name));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_variable_set_device_ptr(
    ailo_mnn_express_variable *self, const void *device_ptr, int memory_type,
    ailo_bool *out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "self is required");
    *out = static_cast<ailo_bool>(
        reinterpret_cast<MNN::Express::Variable *>(self)->setDevicePtr(
            reinterpret_cast<const void *>(device_ptr),
            static_cast<int>(memory_type)));
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_express_variable_set_expr(ailo_mnn_express_variable *self,
                                   const ailo_mnn_shared_ptr_express_expr *expr,
                                   int index, ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(self, "self is required");
    require(expr, "expr is required");
    reinterpret_cast<MNN::Express::Variable *>(self)->setExpr(
        *reinterpret_cast<const std::shared_ptr<MNN::Express::Expr> *>(expr),
        static_cast<int>(index));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_variable_set_name(
    ailo_mnn_express_variable *self, const ailo_mnn_string *name,
    ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(self, "self is required");
    require(name, "name is required");
    reinterpret_cast<MNN::Express::Variable *>(self)->setName(
        *reinterpret_cast<const std::string *>(name));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_variable_to_exprs(
    const ailo_mnn_express_variable *self,
    const ailo_mnn_vector_weak_ptr_express_expr **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "self is required");
    *out = reinterpret_cast<const ailo_mnn_vector_weak_ptr_express_expr *>(
        &(reinterpret_cast<const MNN::Express::Variable *>(self)->toExprs()));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_variable_un_map(
    ailo_mnn_express_variable *self, ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(self, "self is required");
    reinterpret_cast<MNN::Express::Variable *>(self)->unMap();
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_variable_write_map(
    ailo_mnn_express_variable *self, void **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "self is required");
    *out = reinterpret_cast<void *>(
        reinterpret_cast<MNN::Express::Variable *>(self)->writeMap<void>());
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_variable_write_scale_map(
    ailo_mnn_express_variable *self, float scale_value, float zero_point,
    ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(self, "self is required");
    reinterpret_cast<MNN::Express::Variable *>(self)->writeScaleMap(
        static_cast<float>(scale_value), static_cast<float>(zero_point));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_abs(const ailo_mnn_express_varp *x,
                                                 ailo_mnn_express_varp **out,
                                                 ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(x, "x is required");
    *out = reinterpret_cast<ailo_mnn_express_varp *>(
        new MNN::Express::VARP(::MNN::Express::_Abs(
            *reinterpret_cast<const MNN::Express::VARP *>(x))));
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_express_acos(const ailo_mnn_express_varp *x,
                      ailo_mnn_express_varp **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(x, "x is required");
    *out = reinterpret_cast<ailo_mnn_express_varp *>(
        new MNN::Express::VARP(::MNN::Express::_Acos(
            *reinterpret_cast<const MNN::Express::VARP *>(x))));
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_express_acosh(const ailo_mnn_express_varp *x,
                       ailo_mnn_express_varp **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(x, "x is required");
    *out = reinterpret_cast<ailo_mnn_express_varp *>(
        new MNN::Express::VARP(::MNN::Express::_Acosh(
            *reinterpret_cast<const MNN::Express::VARP *>(x))));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_add(const ailo_mnn_express_varp *x,
                                                 const ailo_mnn_express_varp *y,
                                                 ailo_mnn_express_varp **out,
                                                 ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(x, "x is required");
    require(y, "y is required");
    *out = reinterpret_cast<ailo_mnn_express_varp *>(
        new MNN::Express::VARP(::MNN::Express::_Add(
            *reinterpret_cast<const MNN::Express::VARP *>(x),
            *reinterpret_cast<const MNN::Express::VARP *>(y))));
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_express_arg_max(const ailo_mnn_express_varp *input, int axis,
                         ailo_mnn_express_varp **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(input, "input is required");
    *out = reinterpret_cast<ailo_mnn_express_varp *>(
        new MNN::Express::VARP(::MNN::Express::_ArgMax(
            *reinterpret_cast<const MNN::Express::VARP *>(input),
            static_cast<int>(axis))));
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_express_arg_min(const ailo_mnn_express_varp *input, int axis,
                         ailo_mnn_express_varp **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(input, "input is required");
    *out = reinterpret_cast<ailo_mnn_express_varp *>(
        new MNN::Express::VARP(::MNN::Express::_ArgMin(
            *reinterpret_cast<const MNN::Express::VARP *>(input),
            static_cast<int>(axis))));
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_express_asin(const ailo_mnn_express_varp *x,
                      ailo_mnn_express_varp **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(x, "x is required");
    *out = reinterpret_cast<ailo_mnn_express_varp *>(
        new MNN::Express::VARP(::MNN::Express::_Asin(
            *reinterpret_cast<const MNN::Express::VARP *>(x))));
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_express_asinh(const ailo_mnn_express_varp *x,
                       ailo_mnn_express_varp **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(x, "x is required");
    *out = reinterpret_cast<ailo_mnn_express_varp *>(
        new MNN::Express::VARP(::MNN::Express::_Asinh(
            *reinterpret_cast<const MNN::Express::VARP *>(x))));
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_express_atan(const ailo_mnn_express_varp *x,
                      ailo_mnn_express_varp **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(x, "x is required");
    *out = reinterpret_cast<ailo_mnn_express_varp *>(
        new MNN::Express::VARP(::MNN::Express::_Atan(
            *reinterpret_cast<const MNN::Express::VARP *>(x))));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_atan2(
    const ailo_mnn_express_varp *x, const ailo_mnn_express_varp *y,
    ailo_mnn_express_varp **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(x, "x is required");
    require(y, "y is required");
    *out = reinterpret_cast<ailo_mnn_express_varp *>(
        new MNN::Express::VARP(::MNN::Express::_Atan2(
            *reinterpret_cast<const MNN::Express::VARP *>(x),
            *reinterpret_cast<const MNN::Express::VARP *>(y))));
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_express_atanh(const ailo_mnn_express_varp *x,
                       ailo_mnn_express_varp **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(x, "x is required");
    *out = reinterpret_cast<ailo_mnn_express_varp *>(
        new MNN::Express::VARP(::MNN::Express::_Atanh(
            *reinterpret_cast<const MNN::Express::VARP *>(x))));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_ave_pool(
    const ailo_mnn_express_varp *x, const ailo_mnn_vector_int *kernel,
    const ailo_mnn_vector_int *stride, ailo_mnn_express_padding_mode pad,
    const ailo_mnn_vector_int *pads, ailo_mnn_express_varp **out,
    ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(x, "x is required");
    require(kernel, "kernel is required");
    require(stride, "stride is required");
    require(pads, "pads is required");
    *out = reinterpret_cast<ailo_mnn_express_varp *>(
        new MNN::Express::VARP(::MNN::Express::_AvePool(
            *reinterpret_cast<const MNN::Express::VARP *>(x),
            *reinterpret_cast<const std::vector<int> *>(kernel),
            *reinterpret_cast<const std::vector<int> *>(stride),
            static_cast<MNN::Express::PaddingMode>(pad),
            *reinterpret_cast<const std::vector<int> *>(pads))));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_batch_mat_mul(
    const ailo_mnn_express_varp *x, const ailo_mnn_express_varp *y,
    ailo_bool adj_x, ailo_bool adj_y, ailo_mnn_express_varp **out,
    ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(x, "x is required");
    require(y, "y is required");
    *out = reinterpret_cast<ailo_mnn_express_varp *>(
        new MNN::Express::VARP(::MNN::Express::_BatchMatMul(
            *reinterpret_cast<const MNN::Express::VARP *>(x),
            *reinterpret_cast<const MNN::Express::VARP *>(y),
            static_cast<bool>(adj_x), static_cast<bool>(adj_y))));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_batch_to_space_nd(
    const ailo_mnn_express_varp *input,
    const ailo_mnn_express_varp *block_shape,
    const ailo_mnn_express_varp *crops, ailo_mnn_express_varp **out,
    ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(input, "input is required");
    require(block_shape, "block_shape is required");
    require(crops, "crops is required");
    *out = reinterpret_cast<ailo_mnn_express_varp *>(
        new MNN::Express::VARP(::MNN::Express::_BatchToSpaceND(
            *reinterpret_cast<const MNN::Express::VARP *>(input),
            *reinterpret_cast<const MNN::Express::VARP *>(block_shape),
            *reinterpret_cast<const MNN::Express::VARP *>(crops))));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_bias_add(
    const ailo_mnn_express_varp *value, const ailo_mnn_express_varp *bias,
    ailo_mnn_express_varp **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(value, "value is required");
    require(bias, "bias is required");
    *out = reinterpret_cast<ailo_mnn_express_varp *>(
        new MNN::Express::VARP(::MNN::Express::_BiasAdd(
            *reinterpret_cast<const MNN::Express::VARP *>(value),
            *reinterpret_cast<const MNN::Express::VARP *>(bias))));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_bitwise_and(
    const ailo_mnn_express_varp *x, const ailo_mnn_express_varp *y,
    ailo_mnn_express_varp **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(x, "x is required");
    require(y, "y is required");
    *out = reinterpret_cast<ailo_mnn_express_varp *>(
        new MNN::Express::VARP(::MNN::Express::_BitwiseAnd(
            *reinterpret_cast<const MNN::Express::VARP *>(x),
            *reinterpret_cast<const MNN::Express::VARP *>(y))));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_bitwise_or(
    const ailo_mnn_express_varp *x, const ailo_mnn_express_varp *y,
    ailo_mnn_express_varp **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(x, "x is required");
    require(y, "y is required");
    *out = reinterpret_cast<ailo_mnn_express_varp *>(
        new MNN::Express::VARP(::MNN::Express::_BitwiseOr(
            *reinterpret_cast<const MNN::Express::VARP *>(x),
            *reinterpret_cast<const MNN::Express::VARP *>(y))));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_bitwise_xor(
    const ailo_mnn_express_varp *x, const ailo_mnn_express_varp *y,
    ailo_mnn_express_varp **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(x, "x is required");
    require(y, "y is required");
    *out = reinterpret_cast<ailo_mnn_express_varp *>(
        new MNN::Express::VARP(::MNN::Express::_BitwiseXor(
            *reinterpret_cast<const MNN::Express::VARP *>(x),
            *reinterpret_cast<const MNN::Express::VARP *>(y))));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_broadcast_to(
    const ailo_mnn_express_varp *a, const ailo_mnn_express_varp *shape,
    ailo_mnn_express_varp **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(a, "a is required");
    require(shape, "shape is required");
    *out = reinterpret_cast<ailo_mnn_express_varp *>(
        new MNN::Express::VARP(::MNN::Express::_BroadcastTo(
            *reinterpret_cast<const MNN::Express::VARP *>(a),
            *reinterpret_cast<const MNN::Express::VARP *>(shape))));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_cast_varp_halide_type_t(
    const ailo_mnn_express_varp *x, const ailo_mnn_halide_type_t *dtype,
    ailo_mnn_express_varp **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(x, "x is required");
    require(dtype, "dtype is required");
    *out = reinterpret_cast<ailo_mnn_express_varp *>(
        new MNN::Express::VARP(::MNN::Express::_Cast(
            *reinterpret_cast<const MNN::Express::VARP *>(x),
            *reinterpret_cast<const halide_type_t *>(dtype))));
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_express_ceil(const ailo_mnn_express_varp *x,
                      ailo_mnn_express_varp **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(x, "x is required");
    *out = reinterpret_cast<ailo_mnn_express_varp *>(
        new MNN::Express::VARP(::MNN::Express::_Ceil(
            *reinterpret_cast<const MNN::Express::VARP *>(x))));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_change_input_format(
    const ailo_mnn_express_varp *input, ailo_mnn_express_dimensionformat format,
    ailo_mnn_express_varp **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(input, "input is required");
    *out = reinterpret_cast<ailo_mnn_express_varp *>(
        new MNN::Express::VARP(::MNN::Express::_ChangeInputFormat(
            *reinterpret_cast<const MNN::Express::VARP *>(input),
            static_cast<MNN::Express::Dimensionformat>(format))));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_channel_shuffle(
    const ailo_mnn_express_varp *x, int group, ailo_mnn_express_varp **out,
    ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(x, "x is required");
    *out = reinterpret_cast<ailo_mnn_express_varp *>(
        new MNN::Express::VARP(::MNN::Express::_ChannelShuffle(
            *reinterpret_cast<const MNN::Express::VARP *>(x),
            static_cast<int>(group))));
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_express_clone(const ailo_mnn_express_varp *source, ailo_bool deep_copy,
                       ailo_mnn_express_varp **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(source, "source is required");
    *out = reinterpret_cast<ailo_mnn_express_varp *>(
        new MNN::Express::VARP(::MNN::Express::_Clone(
            *reinterpret_cast<const MNN::Express::VARP *>(source),
            static_cast<bool>(deep_copy))));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_col2_im(
    const ailo_mnn_express_varp *x, const ailo_mnn_express_varp *output_shape,
    const ailo_mnn_vector_int *kernel_size, const ailo_mnn_vector_int *dilate,
    const ailo_mnn_vector_int *pads, const ailo_mnn_vector_int *stride,
    ailo_mnn_express_varp **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(x, "x is required");
    require(output_shape, "output_shape is required");
    require(kernel_size, "kernel_size is required");
    require(dilate, "dilate is required");
    require(pads, "pads is required");
    require(stride, "stride is required");
    *out = reinterpret_cast<ailo_mnn_express_varp *>(
        new MNN::Express::VARP(::MNN::Express::_Col2Im(
            *reinterpret_cast<const MNN::Express::VARP *>(x),
            *reinterpret_cast<const MNN::Express::VARP *>(output_shape),
            *reinterpret_cast<const std::vector<int> *>(kernel_size),
            *reinterpret_cast<const std::vector<int> *>(dilate),
            *reinterpret_cast<const std::vector<int> *>(pads),
            *reinterpret_cast<const std::vector<int> *>(stride))));
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_express_concat(const ailo_mnn_vector_express_varp *values, int axis,
                        ailo_mnn_express_varp **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(values, "values is required");
    *out = reinterpret_cast<ailo_mnn_express_varp *>(
        new MNN::Express::VARP(::MNN::Express::_Concat(
            *reinterpret_cast<const std::vector<MNN::Express::VARP> *>(values),
            static_cast<int>(axis))));
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_express_const_const_void_ints_dimensionformat_halide_type_t(
    const void *ptr, const ailo_mnn_vector_int *shape,
    ailo_mnn_express_dimensionformat format, const ailo_mnn_halide_type_t *type,
    ailo_mnn_express_varp **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(shape, "shape is required");
    require(type, "type is required");
    *out = reinterpret_cast<ailo_mnn_express_varp *>(
        new MNN::Express::VARP(::MNN::Express::_Const(
            reinterpret_cast<const void *>(ptr),
            *reinterpret_cast<const std::vector<int> *>(shape),
            static_cast<MNN::Express::Dimensionformat>(format),
            *reinterpret_cast<const halide_type_t *>(type))));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_const_float_ints_dimensionformat(
    float value, const ailo_mnn_vector_int *shape,
    ailo_mnn_express_dimensionformat format, ailo_mnn_express_varp **out,
    ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(shape, "shape is required");
    *out = reinterpret_cast<ailo_mnn_express_varp *>(
        new MNN::Express::VARP(::MNN::Express::_Const(
            static_cast<float>(value),
            *reinterpret_cast<const std::vector<int> *>(shape),
            static_cast<MNN::Express::Dimensionformat>(format))));
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_express_conv_varp_varp_varp_padding_mode_ints_ints_int_ints(
    const ailo_mnn_express_varp *weight, const ailo_mnn_express_varp *bias,
    const ailo_mnn_express_varp *x, ailo_mnn_express_padding_mode pad,
    const ailo_mnn_vector_int *stride, const ailo_mnn_vector_int *dilate,
    int group, const ailo_mnn_vector_int *pads, ailo_mnn_express_varp **out,
    ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(weight, "weight is required");
    require(bias, "bias is required");
    require(x, "x is required");
    require(stride, "stride is required");
    require(dilate, "dilate is required");
    require(pads, "pads is required");
    *out = reinterpret_cast<ailo_mnn_express_varp *>(
        new MNN::Express::VARP(::MNN::Express::_Conv(
            *reinterpret_cast<const MNN::Express::VARP *>(weight),
            *reinterpret_cast<const MNN::Express::VARP *>(bias),
            *reinterpret_cast<const MNN::Express::VARP *>(x),
            static_cast<MNN::Express::PaddingMode>(pad),
            *reinterpret_cast<const std::vector<int> *>(stride),
            *reinterpret_cast<const std::vector<int> *>(dilate),
            static_cast<int>(group),
            *reinterpret_cast<const std::vector<int> *>(pads))));
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_express_conv_float_float_varp_ints_ints_padding_mode_ints_ints_int(
    float weight, float bias, const ailo_mnn_express_varp *x,
    const ailo_mnn_vector_int *channel, const ailo_mnn_vector_int *kernel_size,
    ailo_mnn_express_padding_mode pad, const ailo_mnn_vector_int *stride,
    const ailo_mnn_vector_int *dilate, int group, ailo_mnn_express_varp **out,
    ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(x, "x is required");
    require(channel, "channel is required");
    require(kernel_size, "kernel_size is required");
    require(stride, "stride is required");
    require(dilate, "dilate is required");
    *out = reinterpret_cast<ailo_mnn_express_varp *>(
        new MNN::Express::VARP(::MNN::Express::_Conv(
            static_cast<float>(weight), static_cast<float>(bias),
            *reinterpret_cast<const MNN::Express::VARP *>(x),
            *reinterpret_cast<const std::vector<int> *>(channel),
            *reinterpret_cast<const std::vector<int> *>(kernel_size),
            static_cast<MNN::Express::PaddingMode>(pad),
            *reinterpret_cast<const std::vector<int> *>(stride),
            *reinterpret_cast<const std::vector<int> *>(dilate),
            static_cast<int>(group))));
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_express_conv_std_vector_float_std_vector_float_varp_ints_ints_padding_mode_ints_ints_int_ints_bool_bool(
    ailo_mnn_vector_float *weight, ailo_mnn_vector_float *bias,
    const ailo_mnn_express_varp *x, const ailo_mnn_vector_int *channel,
    const ailo_mnn_vector_int *kernel_size, ailo_mnn_express_padding_mode pad,
    const ailo_mnn_vector_int *stride, const ailo_mnn_vector_int *dilate,
    int group, const ailo_mnn_vector_int *pads, ailo_bool relu, ailo_bool relu6,
    ailo_mnn_express_varp **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(weight, "weight is required");
    require(bias, "bias is required");
    require(x, "x is required");
    require(channel, "channel is required");
    require(kernel_size, "kernel_size is required");
    require(stride, "stride is required");
    require(dilate, "dilate is required");
    require(pads, "pads is required");
    *out = reinterpret_cast<ailo_mnn_express_varp *>(
        new MNN::Express::VARP(::MNN::Express::_Conv(
            std::move(*reinterpret_cast<std::vector<float> *>(weight)),
            std::move(*reinterpret_cast<std::vector<float> *>(bias)),
            *reinterpret_cast<const MNN::Express::VARP *>(x),
            *reinterpret_cast<const std::vector<int> *>(channel),
            *reinterpret_cast<const std::vector<int> *>(kernel_size),
            static_cast<MNN::Express::PaddingMode>(pad),
            *reinterpret_cast<const std::vector<int> *>(stride),
            *reinterpret_cast<const std::vector<int> *>(dilate),
            static_cast<int>(group),
            *reinterpret_cast<const std::vector<int> *>(pads),
            static_cast<bool>(relu), static_cast<bool>(relu6))));
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_express_conv_std_vector_int8_t_std_vector_float_varp_ints_ints_padding_mode_ints_ints_int_ints_bool_bool_int(
    ailo_mnn_vector_signed_char *weight, ailo_mnn_vector_float *bias,
    const ailo_mnn_express_varp *x, const ailo_mnn_vector_int *channel,
    const ailo_mnn_vector_int *kernel_size, ailo_mnn_express_padding_mode pad,
    const ailo_mnn_vector_int *stride, const ailo_mnn_vector_int *dilate,
    int group, const ailo_mnn_vector_int *pads, ailo_bool relu, ailo_bool relu6,
    int nbits, ailo_mnn_express_varp **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(weight, "weight is required");
    require(bias, "bias is required");
    require(x, "x is required");
    require(channel, "channel is required");
    require(kernel_size, "kernel_size is required");
    require(stride, "stride is required");
    require(dilate, "dilate is required");
    require(pads, "pads is required");
    *out = reinterpret_cast<ailo_mnn_express_varp *>(
        new MNN::Express::VARP(::MNN::Express::_Conv(
            std::move(*reinterpret_cast<std::vector<int8_t> *>(weight)),
            std::move(*reinterpret_cast<std::vector<float> *>(bias)),
            *reinterpret_cast<const MNN::Express::VARP *>(x),
            *reinterpret_cast<const std::vector<int> *>(channel),
            *reinterpret_cast<const std::vector<int> *>(kernel_size),
            static_cast<MNN::Express::PaddingMode>(pad),
            *reinterpret_cast<const std::vector<int> *>(stride),
            *reinterpret_cast<const std::vector<int> *>(dilate),
            static_cast<int>(group),
            *reinterpret_cast<const std::vector<int> *>(pads),
            static_cast<bool>(relu), static_cast<bool>(relu6),
            static_cast<int>(nbits))));
  });
}

AILO_MNN_PUBLIC ailo_status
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
    ailo_mnn_express_varp **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(weight, "weight is required");
    require(bias, "bias is required");
    require(weight_scale, "weight_scale is required");
    require(x, "x is required");
    require(channel, "channel is required");
    require(kernel_size, "kernel_size is required");
    require(stride, "stride is required");
    require(dilate, "dilate is required");
    require(pads, "pads is required");
    *out = reinterpret_cast<ailo_mnn_express_varp *>(
        new MNN::Express::VARP(::MNN::Express::_Conv(
            std::move(*reinterpret_cast<std::vector<int8_t> *>(weight)),
            std::move(*reinterpret_cast<std::vector<float> *>(bias)),
            std::move(*reinterpret_cast<std::vector<float> *>(weight_scale)),
            *reinterpret_cast<const MNN::Express::VARP *>(x),
            *reinterpret_cast<const std::vector<int> *>(channel),
            *reinterpret_cast<const std::vector<int> *>(kernel_size),
            static_cast<MNN::Express::PaddingMode>(pad),
            *reinterpret_cast<const std::vector<int> *>(stride),
            *reinterpret_cast<const std::vector<int> *>(dilate),
            static_cast<int>(group),
            *reinterpret_cast<const std::vector<int> *>(pads),
            static_cast<bool>(relu), static_cast<float>(scale_in),
            static_cast<float>(scale_out),
            static_cast<int8_t>(input_zero_point),
            static_cast<int8_t>(output_zero_point),
            static_cast<int8_t>(min_value), static_cast<int8_t>(max_value),
            static_cast<float>(weight_clamp_value),
            static_cast<bool>(accumulate_to_int16))));
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_express_conv_std_vector_int8_t_std_vector_int_std_vector_float_varp_ints_ints_padding_mode_ints_ints_int_ints_bool_int(
    ailo_mnn_vector_signed_char *weight, ailo_mnn_vector_int *bias,
    ailo_mnn_vector_float *scale, const ailo_mnn_express_varp *x,
    const ailo_mnn_vector_int *channel, const ailo_mnn_vector_int *kernel_size,
    ailo_mnn_express_padding_mode pad, const ailo_mnn_vector_int *stride,
    const ailo_mnn_vector_int *dilate, int group,
    const ailo_mnn_vector_int *pads, ailo_bool relu, int nbits,
    ailo_mnn_express_varp **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(weight, "weight is required");
    require(bias, "bias is required");
    require(scale, "scale is required");
    require(x, "x is required");
    require(channel, "channel is required");
    require(kernel_size, "kernel_size is required");
    require(stride, "stride is required");
    require(dilate, "dilate is required");
    require(pads, "pads is required");
    *out = reinterpret_cast<ailo_mnn_express_varp *>(
        new MNN::Express::VARP(::MNN::Express::_Conv(
            std::move(*reinterpret_cast<std::vector<int8_t> *>(weight)),
            std::move(*reinterpret_cast<std::vector<int> *>(bias)),
            std::move(*reinterpret_cast<std::vector<float> *>(scale)),
            *reinterpret_cast<const MNN::Express::VARP *>(x),
            *reinterpret_cast<const std::vector<int> *>(channel),
            *reinterpret_cast<const std::vector<int> *>(kernel_size),
            static_cast<MNN::Express::PaddingMode>(pad),
            *reinterpret_cast<const std::vector<int> *>(stride),
            *reinterpret_cast<const std::vector<int> *>(dilate),
            static_cast<int>(group),
            *reinterpret_cast<const std::vector<int> *>(pads),
            static_cast<bool>(relu), static_cast<int>(nbits))));
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_express_conv_std_vector_int8_t_std_vector_int_std_vector_float_varp_ints_ints_padding_mode_ints_ints_int_ints_bool_int8_t_int8_t_int8_t_int8_t_bool(
    ailo_mnn_vector_signed_char *weight, ailo_mnn_vector_int *bias,
    ailo_mnn_vector_float *scale, const ailo_mnn_express_varp *x,
    const ailo_mnn_vector_int *channel, const ailo_mnn_vector_int *kernel_size,
    ailo_mnn_express_padding_mode pad, const ailo_mnn_vector_int *stride,
    const ailo_mnn_vector_int *dilate, int group,
    const ailo_mnn_vector_int *pads, ailo_bool relu,
    signed char input_zero_point, signed char output_zero_point,
    signed char min_value, signed char max_value, ailo_bool accumulate_to_int16,
    ailo_mnn_express_varp **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(weight, "weight is required");
    require(bias, "bias is required");
    require(scale, "scale is required");
    require(x, "x is required");
    require(channel, "channel is required");
    require(kernel_size, "kernel_size is required");
    require(stride, "stride is required");
    require(dilate, "dilate is required");
    require(pads, "pads is required");
    *out = reinterpret_cast<ailo_mnn_express_varp *>(
        new MNN::Express::VARP(::MNN::Express::_Conv(
            std::move(*reinterpret_cast<std::vector<int8_t> *>(weight)),
            std::move(*reinterpret_cast<std::vector<int> *>(bias)),
            std::move(*reinterpret_cast<std::vector<float> *>(scale)),
            *reinterpret_cast<const MNN::Express::VARP *>(x),
            *reinterpret_cast<const std::vector<int> *>(channel),
            *reinterpret_cast<const std::vector<int> *>(kernel_size),
            static_cast<MNN::Express::PaddingMode>(pad),
            *reinterpret_cast<const std::vector<int> *>(stride),
            *reinterpret_cast<const std::vector<int> *>(dilate),
            static_cast<int>(group),
            *reinterpret_cast<const std::vector<int> *>(pads),
            static_cast<bool>(relu), static_cast<int8_t>(input_zero_point),
            static_cast<int8_t>(output_zero_point),
            static_cast<int8_t>(min_value), static_cast<int8_t>(max_value),
            static_cast<bool>(accumulate_to_int16))));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_convert(
    const ailo_mnn_express_varp *input, ailo_mnn_express_dimensionformat format,
    ailo_mnn_express_varp **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(input, "input is required");
    *out = reinterpret_cast<ailo_mnn_express_varp *>(
        new MNN::Express::VARP(::MNN::Express::_Convert(
            *reinterpret_cast<const MNN::Express::VARP *>(input),
            static_cast<MNN::Express::Dimensionformat>(format))));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_cos(const ailo_mnn_express_varp *x,
                                                 ailo_mnn_express_varp **out,
                                                 ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(x, "x is required");
    *out = reinterpret_cast<ailo_mnn_express_varp *>(
        new MNN::Express::VARP(::MNN::Express::_Cos(
            *reinterpret_cast<const MNN::Express::VARP *>(x))));
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_express_cosh(const ailo_mnn_express_varp *x,
                      ailo_mnn_express_varp **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(x, "x is required");
    *out = reinterpret_cast<ailo_mnn_express_varp *>(
        new MNN::Express::VARP(::MNN::Express::_Cosh(
            *reinterpret_cast<const MNN::Express::VARP *>(x))));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_cosine_similarity(
    const ailo_mnn_express_varp *input0, const ailo_mnn_express_varp *input1,
    const ailo_mnn_express_varp *input_dim, ailo_mnn_express_varp **out,
    ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(input0, "input0 is required");
    require(input1, "input1 is required");
    require(input_dim, "input_dim is required");
    *out = reinterpret_cast<ailo_mnn_express_varp *>(
        new MNN::Express::VARP(::MNN::Express::_CosineSimilarity(
            *reinterpret_cast<const MNN::Express::VARP *>(input0),
            *reinterpret_cast<const MNN::Express::VARP *>(input1),
            *reinterpret_cast<const MNN::Express::VARP *>(input_dim))));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_crop(
    const ailo_mnn_express_varp *images, const ailo_mnn_express_varp *size,
    int axis, const ailo_mnn_vector_int *offset, ailo_mnn_express_varp **out,
    ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(images, "images is required");
    require(size, "size is required");
    require(offset, "offset is required");
    *out = reinterpret_cast<ailo_mnn_express_varp *>(
        new MNN::Express::VARP(::MNN::Express::_Crop(
            *reinterpret_cast<const MNN::Express::VARP *>(images),
            *reinterpret_cast<const MNN::Express::VARP *>(size),
            static_cast<int>(axis),
            *reinterpret_cast<const std::vector<int> *>(offset))));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_crop_and_resize(
    const ailo_mnn_express_varp *image, const ailo_mnn_express_varp *boxes,
    const ailo_mnn_express_varp *box_ind,
    const ailo_mnn_express_varp *crop_size,
    ailo_mnn_express_interpolation_method method, float extrapolation_value,
    ailo_mnn_express_varp **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(image, "image is required");
    require(boxes, "boxes is required");
    require(box_ind, "box_ind is required");
    require(crop_size, "crop_size is required");
    *out = reinterpret_cast<ailo_mnn_express_varp *>(
        new MNN::Express::VARP(::MNN::Express::_CropAndResize(
            *reinterpret_cast<const MNN::Express::VARP *>(image),
            *reinterpret_cast<const MNN::Express::VARP *>(boxes),
            *reinterpret_cast<const MNN::Express::VARP *>(box_ind),
            *reinterpret_cast<const MNN::Express::VARP *>(crop_size),
            static_cast<MNN::Express::InterpolationMethod>(method),
            static_cast<float>(extrapolation_value))));
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_express_cum_prod(const ailo_mnn_express_varp *x, int axis,
                          ailo_mnn_express_varp **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(x, "x is required");
    *out = reinterpret_cast<ailo_mnn_express_varp *>(
        new MNN::Express::VARP(::MNN::Express::_CumProd(
            *reinterpret_cast<const MNN::Express::VARP *>(x),
            static_cast<int>(axis))));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_cum_sum(
    const ailo_mnn_express_varp *x, int axis, ailo_bool exclusive,
    ailo_bool reverse, ailo_mnn_express_varp **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(x, "x is required");
    *out = reinterpret_cast<ailo_mnn_express_varp *>(
        new MNN::Express::VARP(::MNN::Express::_CumSum(
            *reinterpret_cast<const MNN::Express::VARP *>(x),
            static_cast<int>(axis), static_cast<bool>(exclusive),
            static_cast<bool>(reverse))));
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_express_deconv_varp_varp_varp_padding_mode_ints_ints_int_ints(
    const ailo_mnn_express_varp *weight, const ailo_mnn_express_varp *bias,
    const ailo_mnn_express_varp *x, ailo_mnn_express_padding_mode pad,
    const ailo_mnn_vector_int *stride, const ailo_mnn_vector_int *dilate,
    int group, const ailo_mnn_vector_int *pads, ailo_mnn_express_varp **out,
    ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(weight, "weight is required");
    require(bias, "bias is required");
    require(x, "x is required");
    require(stride, "stride is required");
    require(dilate, "dilate is required");
    require(pads, "pads is required");
    *out = reinterpret_cast<ailo_mnn_express_varp *>(
        new MNN::Express::VARP(::MNN::Express::_Deconv(
            *reinterpret_cast<const MNN::Express::VARP *>(weight),
            *reinterpret_cast<const MNN::Express::VARP *>(bias),
            *reinterpret_cast<const MNN::Express::VARP *>(x),
            static_cast<MNN::Express::PaddingMode>(pad),
            *reinterpret_cast<const std::vector<int> *>(stride),
            *reinterpret_cast<const std::vector<int> *>(dilate),
            static_cast<int>(group),
            *reinterpret_cast<const std::vector<int> *>(pads))));
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_express_deconv_std_vector_float_std_vector_float_varp_ints_ints_padding_mode_ints_ints_int_ints_bool_bool(
    ailo_mnn_vector_float *weight, ailo_mnn_vector_float *bias,
    const ailo_mnn_express_varp *x, const ailo_mnn_vector_int *channel,
    const ailo_mnn_vector_int *kernel_size, ailo_mnn_express_padding_mode pad,
    const ailo_mnn_vector_int *stride, const ailo_mnn_vector_int *dilate,
    int group, const ailo_mnn_vector_int *pads, ailo_bool relu, ailo_bool relu6,
    ailo_mnn_express_varp **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(weight, "weight is required");
    require(bias, "bias is required");
    require(x, "x is required");
    require(channel, "channel is required");
    require(kernel_size, "kernel_size is required");
    require(stride, "stride is required");
    require(dilate, "dilate is required");
    require(pads, "pads is required");
    *out = reinterpret_cast<ailo_mnn_express_varp *>(
        new MNN::Express::VARP(::MNN::Express::_Deconv(
            std::move(*reinterpret_cast<std::vector<float> *>(weight)),
            std::move(*reinterpret_cast<std::vector<float> *>(bias)),
            *reinterpret_cast<const MNN::Express::VARP *>(x),
            *reinterpret_cast<const std::vector<int> *>(channel),
            *reinterpret_cast<const std::vector<int> *>(kernel_size),
            static_cast<MNN::Express::PaddingMode>(pad),
            *reinterpret_cast<const std::vector<int> *>(stride),
            *reinterpret_cast<const std::vector<int> *>(dilate),
            static_cast<int>(group),
            *reinterpret_cast<const std::vector<int> *>(pads),
            static_cast<bool>(relu), static_cast<bool>(relu6))));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_depth_to_space(
    const ailo_mnn_express_varp *input, int block_size,
    ailo_mnn_express_varp **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(input, "input is required");
    *out = reinterpret_cast<ailo_mnn_express_varp *>(
        new MNN::Express::VARP(::MNN::Express::_DepthToSpace(
            *reinterpret_cast<const MNN::Express::VARP *>(input),
            static_cast<int>(block_size))));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_detection_output(
    const ailo_mnn_express_varp *location,
    const ailo_mnn_express_varp *confidence,
    const ailo_mnn_express_varp *priorbox, unsigned int num_classes,
    ailo_bool share_location, int background_label_id, float nms_threshhold,
    int nms_topk, int code_type, ailo_bool variance_encoded_in_target,
    int keep_top_k, float confidence_threshold, float visualize_threshold,
    ailo_mnn_express_varp **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(location, "location is required");
    require(confidence, "confidence is required");
    require(priorbox, "priorbox is required");
    *out = reinterpret_cast<ailo_mnn_express_varp *>(
        new MNN::Express::VARP(::MNN::Express::_DetectionOutput(
            *reinterpret_cast<const MNN::Express::VARP *>(location),
            *reinterpret_cast<const MNN::Express::VARP *>(confidence),
            *reinterpret_cast<const MNN::Express::VARP *>(priorbox),
            static_cast<unsigned int>(num_classes),
            static_cast<bool>(share_location),
            static_cast<int>(background_label_id),
            static_cast<float>(nms_threshhold), static_cast<int>(nms_topk),
            static_cast<int>(code_type),
            static_cast<bool>(variance_encoded_in_target),
            static_cast<int>(keep_top_k),
            static_cast<float>(confidence_threshold),
            static_cast<float>(visualize_threshold))));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_detection_post_process(
    const ailo_mnn_express_varp *encode_boxes,
    const ailo_mnn_express_varp *class_predictions,
    const ailo_mnn_express_varp *anchors, int num_classes, int max_detections,
    int max_class_per_detection, int detections_per_class, float nms_threshold,
    float iou_threshold, ailo_bool use_regular_nms,
    const ailo_mnn_vector_float *centersize_encoding,
    ailo_mnn_vector_express_varp **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(encode_boxes, "encode_boxes is required");
    require(class_predictions, "class_predictions is required");
    require(anchors, "anchors is required");
    require(centersize_encoding, "centersize_encoding is required");
    *out = reinterpret_cast<ailo_mnn_vector_express_varp *>(
        new std::vector<MNN::Express::VARP>(
            ::MNN::Express::_DetectionPostProcess(
                *reinterpret_cast<const MNN::Express::VARP *>(encode_boxes),
                *reinterpret_cast<const MNN::Express::VARP *>(
                    class_predictions),
                *reinterpret_cast<const MNN::Express::VARP *>(anchors),
                static_cast<int>(num_classes), static_cast<int>(max_detections),
                static_cast<int>(max_class_per_detection),
                static_cast<int>(detections_per_class),
                static_cast<float>(nms_threshold),
                static_cast<float>(iou_threshold),
                static_cast<bool>(use_regular_nms),
                *reinterpret_cast<const std::vector<float> *>(
                    centersize_encoding))));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_divide(
    const ailo_mnn_express_varp *x, const ailo_mnn_express_varp *y,
    ailo_mnn_express_varp **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(x, "x is required");
    require(y, "y is required");
    *out = reinterpret_cast<ailo_mnn_express_varp *>(
        new MNN::Express::VARP(::MNN::Express::_Divide(
            *reinterpret_cast<const MNN::Express::VARP *>(x),
            *reinterpret_cast<const MNN::Express::VARP *>(y))));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_eltwise_max_int8(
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
    ailo_mnn_express_varp **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(x, "x is required");
    require(y, "y is required");
    require(x_weight, "x_weight is required");
    require(x_bias, "x_bias is required");
    require(x_scale, "x_scale is required");
    require(x_tensor_scale, "x_tensor_scale is required");
    require(y_weight, "y_weight is required");
    require(y_bias, "y_bias is required");
    require(y_scale, "y_scale is required");
    require(y_tensor_scale, "y_tensor_scale is required");
    require(output_weight, "output_weight is required");
    require(output_bias, "output_bias is required");
    require(output_scale, "output_scale is required");
    require(output_tensor_scale, "output_tensor_scale is required");
    *out = reinterpret_cast<ailo_mnn_express_varp *>(
        new MNN::Express::VARP(::MNN::Express::_EltwiseMaxInt8(
            *reinterpret_cast<const MNN::Express::VARP *>(x),
            *reinterpret_cast<const MNN::Express::VARP *>(y),
            *reinterpret_cast<const std::vector<int8_t> *>(x_weight),
            *reinterpret_cast<const std::vector<int32_t> *>(x_bias),
            *reinterpret_cast<const std::vector<float> *>(x_scale),
            *reinterpret_cast<const std::vector<float> *>(x_tensor_scale),
            *reinterpret_cast<const std::vector<int8_t> *>(y_weight),
            *reinterpret_cast<const std::vector<int32_t> *>(y_bias),
            *reinterpret_cast<const std::vector<float> *>(y_scale),
            *reinterpret_cast<const std::vector<float> *>(y_tensor_scale),
            *reinterpret_cast<const std::vector<int8_t> *>(output_weight),
            *reinterpret_cast<const std::vector<int32_t> *>(output_bias),
            *reinterpret_cast<const std::vector<float> *>(output_scale),
            *reinterpret_cast<const std::vector<float> *>(
                output_tensor_scale))));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_eltwise_prod_int8(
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
    ailo_mnn_express_varp **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(x, "x is required");
    require(y, "y is required");
    require(x_weight, "x_weight is required");
    require(x_bias, "x_bias is required");
    require(x_scale, "x_scale is required");
    require(x_tensor_scale, "x_tensor_scale is required");
    require(y_weight, "y_weight is required");
    require(y_bias, "y_bias is required");
    require(y_scale, "y_scale is required");
    require(y_tensor_scale, "y_tensor_scale is required");
    require(output_weight, "output_weight is required");
    require(output_bias, "output_bias is required");
    require(output_scale, "output_scale is required");
    require(output_tensor_scale, "output_tensor_scale is required");
    *out = reinterpret_cast<ailo_mnn_express_varp *>(
        new MNN::Express::VARP(::MNN::Express::_EltwiseProdInt8(
            *reinterpret_cast<const MNN::Express::VARP *>(x),
            *reinterpret_cast<const MNN::Express::VARP *>(y),
            *reinterpret_cast<const std::vector<int8_t> *>(x_weight),
            *reinterpret_cast<const std::vector<int32_t> *>(x_bias),
            *reinterpret_cast<const std::vector<float> *>(x_scale),
            *reinterpret_cast<const std::vector<float> *>(x_tensor_scale),
            *reinterpret_cast<const std::vector<int8_t> *>(y_weight),
            *reinterpret_cast<const std::vector<int32_t> *>(y_bias),
            *reinterpret_cast<const std::vector<float> *>(y_scale),
            *reinterpret_cast<const std::vector<float> *>(y_tensor_scale),
            *reinterpret_cast<const std::vector<int8_t> *>(output_weight),
            *reinterpret_cast<const std::vector<int32_t> *>(output_bias),
            *reinterpret_cast<const std::vector<float> *>(output_scale),
            *reinterpret_cast<const std::vector<float> *>(
                output_tensor_scale))));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_eltwise_sub_int8(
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
    ailo_mnn_express_varp **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(x, "x is required");
    require(y, "y is required");
    require(x_weight, "x_weight is required");
    require(x_bias, "x_bias is required");
    require(x_scale, "x_scale is required");
    require(x_tensor_scale, "x_tensor_scale is required");
    require(y_weight, "y_weight is required");
    require(y_bias, "y_bias is required");
    require(y_scale, "y_scale is required");
    require(y_tensor_scale, "y_tensor_scale is required");
    require(output_weight, "output_weight is required");
    require(output_bias, "output_bias is required");
    require(output_scale, "output_scale is required");
    require(output_tensor_scale, "output_tensor_scale is required");
    *out = reinterpret_cast<ailo_mnn_express_varp *>(
        new MNN::Express::VARP(::MNN::Express::_EltwiseSubInt8(
            *reinterpret_cast<const MNN::Express::VARP *>(x),
            *reinterpret_cast<const MNN::Express::VARP *>(y),
            *reinterpret_cast<const std::vector<int8_t> *>(x_weight),
            *reinterpret_cast<const std::vector<int32_t> *>(x_bias),
            *reinterpret_cast<const std::vector<float> *>(x_scale),
            *reinterpret_cast<const std::vector<float> *>(x_tensor_scale),
            *reinterpret_cast<const std::vector<int8_t> *>(y_weight),
            *reinterpret_cast<const std::vector<int32_t> *>(y_bias),
            *reinterpret_cast<const std::vector<float> *>(y_scale),
            *reinterpret_cast<const std::vector<float> *>(y_tensor_scale),
            *reinterpret_cast<const std::vector<int8_t> *>(output_weight),
            *reinterpret_cast<const std::vector<int32_t> *>(output_bias),
            *reinterpret_cast<const std::vector<float> *>(output_scale),
            *reinterpret_cast<const std::vector<float> *>(
                output_tensor_scale))));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_eltwise_sum_int8(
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
    ailo_mnn_express_varp **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(x, "x is required");
    require(y, "y is required");
    require(x_weight, "x_weight is required");
    require(x_bias, "x_bias is required");
    require(x_scale, "x_scale is required");
    require(x_tensor_scale, "x_tensor_scale is required");
    require(y_weight, "y_weight is required");
    require(y_bias, "y_bias is required");
    require(y_scale, "y_scale is required");
    require(y_tensor_scale, "y_tensor_scale is required");
    require(output_weight, "output_weight is required");
    require(output_bias, "output_bias is required");
    require(output_scale, "output_scale is required");
    require(output_tensor_scale, "output_tensor_scale is required");
    *out = reinterpret_cast<ailo_mnn_express_varp *>(
        new MNN::Express::VARP(::MNN::Express::_EltwiseSumInt8(
            *reinterpret_cast<const MNN::Express::VARP *>(x),
            *reinterpret_cast<const MNN::Express::VARP *>(y),
            *reinterpret_cast<const std::vector<int8_t> *>(x_weight),
            *reinterpret_cast<const std::vector<int32_t> *>(x_bias),
            *reinterpret_cast<const std::vector<float> *>(x_scale),
            *reinterpret_cast<const std::vector<float> *>(x_tensor_scale),
            *reinterpret_cast<const std::vector<int8_t> *>(y_weight),
            *reinterpret_cast<const std::vector<int32_t> *>(y_bias),
            *reinterpret_cast<const std::vector<float> *>(y_scale),
            *reinterpret_cast<const std::vector<float> *>(y_tensor_scale),
            *reinterpret_cast<const std::vector<int8_t> *>(output_weight),
            *reinterpret_cast<const std::vector<int32_t> *>(output_bias),
            *reinterpret_cast<const std::vector<float> *>(output_scale),
            *reinterpret_cast<const std::vector<float> *>(
                output_tensor_scale))));
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_express_elu(const ailo_mnn_express_varp *features, float alpha,
                     ailo_mnn_express_varp **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(features, "features is required");
    *out = reinterpret_cast<ailo_mnn_express_varp *>(
        new MNN::Express::VARP(::MNN::Express::_Elu(
            *reinterpret_cast<const MNN::Express::VARP *>(features),
            static_cast<float>(alpha))));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_equal_varp_varp(
    const ailo_mnn_express_varp *x, const ailo_mnn_express_varp *y,
    ailo_mnn_express_varp **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(x, "x is required");
    require(y, "y is required");
    *out = reinterpret_cast<ailo_mnn_express_varp *>(
        new MNN::Express::VARP(::MNN::Express::_Equal(
            *reinterpret_cast<const MNN::Express::VARP *>(x),
            *reinterpret_cast<const MNN::Express::VARP *>(y))));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_erf(const ailo_mnn_express_varp *x,
                                                 ailo_mnn_express_varp **out,
                                                 ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(x, "x is required");
    *out = reinterpret_cast<ailo_mnn_express_varp *>(
        new MNN::Express::VARP(::MNN::Express::_Erf(
            *reinterpret_cast<const MNN::Express::VARP *>(x))));
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_express_erfc(const ailo_mnn_express_varp *x,
                      ailo_mnn_express_varp **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(x, "x is required");
    *out = reinterpret_cast<ailo_mnn_express_varp *>(
        new MNN::Express::VARP(::MNN::Express::_Erfc(
            *reinterpret_cast<const MNN::Express::VARP *>(x))));
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_express_erfinv(const ailo_mnn_express_varp *x,
                        ailo_mnn_express_varp **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(x, "x is required");
    *out = reinterpret_cast<ailo_mnn_express_varp *>(
        new MNN::Express::VARP(::MNN::Express::_Erfinv(
            *reinterpret_cast<const MNN::Express::VARP *>(x))));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_exp(const ailo_mnn_express_varp *x,
                                                 ailo_mnn_express_varp **out,
                                                 ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(x, "x is required");
    *out = reinterpret_cast<ailo_mnn_express_varp *>(
        new MNN::Express::VARP(::MNN::Express::_Exp(
            *reinterpret_cast<const MNN::Express::VARP *>(x))));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_expand_dims_varp_varp(
    const ailo_mnn_express_varp *input, const ailo_mnn_express_varp *axis,
    ailo_mnn_express_varp **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(input, "input is required");
    require(axis, "axis is required");
    *out = reinterpret_cast<ailo_mnn_express_varp *>(
        new MNN::Express::VARP(::MNN::Express::_ExpandDims(
            *reinterpret_cast<const MNN::Express::VARP *>(input),
            *reinterpret_cast<const MNN::Express::VARP *>(axis))));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_expand_dims_varp_int(
    const ailo_mnn_express_varp *input, int axis, ailo_mnn_express_varp **out,
    ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(input, "input is required");
    *out = reinterpret_cast<ailo_mnn_express_varp *>(
        new MNN::Express::VARP(::MNN::Express::_ExpandDims(
            *reinterpret_cast<const MNN::Express::VARP *>(input),
            static_cast<int>(axis))));
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_express_expm1(const ailo_mnn_express_varp *x,
                       ailo_mnn_express_varp **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(x, "x is required");
    *out = reinterpret_cast<ailo_mnn_express_varp *>(
        new MNN::Express::VARP(::MNN::Express::_Expm1(
            *reinterpret_cast<const MNN::Express::VARP *>(x))));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_fill(
    const ailo_mnn_express_varp *dims, const ailo_mnn_express_varp *value,
    ailo_mnn_express_varp **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(dims, "dims is required");
    require(value, "value is required");
    *out = reinterpret_cast<ailo_mnn_express_varp *>(
        new MNN::Express::VARP(::MNN::Express::_Fill(
            *reinterpret_cast<const MNN::Express::VARP *>(dims),
            *reinterpret_cast<const MNN::Express::VARP *>(value))));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_float_to_int8_varp_varp_char_char(
    const ailo_mnn_express_varp *x, const ailo_mnn_express_varp *scale,
    char min_value, char max_value, ailo_mnn_express_varp **out,
    ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(x, "x is required");
    require(scale, "scale is required");
    *out = reinterpret_cast<ailo_mnn_express_varp *>(
        new MNN::Express::VARP(::MNN::Express::_FloatToInt8(
            *reinterpret_cast<const MNN::Express::VARP *>(x),
            *reinterpret_cast<const MNN::Express::VARP *>(scale),
            static_cast<char>(min_value), static_cast<char>(max_value))));
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_express_float_to_int8_varp_varp_int8_t_int8_t_int8_t(
    const ailo_mnn_express_varp *x, const ailo_mnn_express_varp *scale,
    signed char min_value, signed char max_value, signed char zero_point,
    ailo_mnn_express_varp **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(x, "x is required");
    require(scale, "scale is required");
    *out = reinterpret_cast<ailo_mnn_express_varp *>(
        new MNN::Express::VARP(::MNN::Express::_FloatToInt8(
            *reinterpret_cast<const MNN::Express::VARP *>(x),
            *reinterpret_cast<const MNN::Express::VARP *>(scale),
            static_cast<int8_t>(min_value), static_cast<int8_t>(max_value),
            static_cast<int8_t>(zero_point))));
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_express_floor(const ailo_mnn_express_varp *x,
                       ailo_mnn_express_varp **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(x, "x is required");
    *out = reinterpret_cast<ailo_mnn_express_varp *>(
        new MNN::Express::VARP(::MNN::Express::_Floor(
            *reinterpret_cast<const MNN::Express::VARP *>(x))));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_floor_div(
    const ailo_mnn_express_varp *x, const ailo_mnn_express_varp *y,
    ailo_mnn_express_varp **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(x, "x is required");
    require(y, "y is required");
    *out = reinterpret_cast<ailo_mnn_express_varp *>(
        new MNN::Express::VARP(::MNN::Express::_FloorDiv(
            *reinterpret_cast<const MNN::Express::VARP *>(x),
            *reinterpret_cast<const MNN::Express::VARP *>(y))));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_floor_mod(
    const ailo_mnn_express_varp *x, const ailo_mnn_express_varp *y,
    ailo_mnn_express_varp **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(x, "x is required");
    require(y, "y is required");
    *out = reinterpret_cast<ailo_mnn_express_varp *>(
        new MNN::Express::VARP(::MNN::Express::_FloorMod(
            *reinterpret_cast<const MNN::Express::VARP *>(x),
            *reinterpret_cast<const MNN::Express::VARP *>(y))));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_gather(
    const ailo_mnn_express_varp *params, const ailo_mnn_express_varp *indices,
    ailo_mnn_express_varp **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(params, "params is required");
    require(indices, "indices is required");
    *out = reinterpret_cast<ailo_mnn_express_varp *>(
        new MNN::Express::VARP(::MNN::Express::_Gather(
            *reinterpret_cast<const MNN::Express::VARP *>(params),
            *reinterpret_cast<const MNN::Express::VARP *>(indices))));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_gather_elements_varp_varp(
    const ailo_mnn_express_varp *params, const ailo_mnn_express_varp *indices,
    ailo_mnn_express_varp **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(params, "params is required");
    require(indices, "indices is required");
    *out = reinterpret_cast<ailo_mnn_express_varp *>(
        new MNN::Express::VARP(::MNN::Express::_GatherElements(
            *reinterpret_cast<const MNN::Express::VARP *>(params),
            *reinterpret_cast<const MNN::Express::VARP *>(indices))));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_gather_elements_varp_varp_varp(
    const ailo_mnn_express_varp *params, const ailo_mnn_express_varp *indices,
    const ailo_mnn_express_varp *axis, ailo_mnn_express_varp **out,
    ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(params, "params is required");
    require(indices, "indices is required");
    require(axis, "axis is required");
    *out = reinterpret_cast<ailo_mnn_express_varp *>(
        new MNN::Express::VARP(::MNN::Express::_GatherElements(
            *reinterpret_cast<const MNN::Express::VARP *>(params),
            *reinterpret_cast<const MNN::Express::VARP *>(indices),
            *reinterpret_cast<const MNN::Express::VARP *>(axis))));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_gather_nd(
    const ailo_mnn_express_varp *params, const ailo_mnn_express_varp *indices,
    ailo_mnn_express_varp **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(params, "params is required");
    require(indices, "indices is required");
    *out = reinterpret_cast<ailo_mnn_express_varp *>(
        new MNN::Express::VARP(::MNN::Express::_GatherND(
            *reinterpret_cast<const MNN::Express::VARP *>(params),
            *reinterpret_cast<const MNN::Express::VARP *>(indices))));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_gather_v2(
    const ailo_mnn_express_varp *params, const ailo_mnn_express_varp *indices,
    const ailo_mnn_express_varp *axis, ailo_mnn_express_varp **out,
    ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(params, "params is required");
    require(indices, "indices is required");
    require(axis, "axis is required");
    *out = reinterpret_cast<ailo_mnn_express_varp *>(
        new MNN::Express::VARP(::MNN::Express::_GatherV2(
            *reinterpret_cast<const MNN::Express::VARP *>(params),
            *reinterpret_cast<const MNN::Express::VARP *>(indices),
            *reinterpret_cast<const MNN::Express::VARP *>(axis))));
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_express_gelu(const ailo_mnn_express_varp *x,
                      ailo_mnn_express_varp **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(x, "x is required");
    *out = reinterpret_cast<ailo_mnn_express_varp *>(
        new MNN::Express::VARP(::MNN::Express::_Gelu(
            *reinterpret_cast<const MNN::Express::VARP *>(x))));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_greater(
    const ailo_mnn_express_varp *x, const ailo_mnn_express_varp *y,
    ailo_mnn_express_varp **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(x, "x is required");
    require(y, "y is required");
    *out = reinterpret_cast<ailo_mnn_express_varp *>(
        new MNN::Express::VARP(::MNN::Express::_Greater(
            *reinterpret_cast<const MNN::Express::VARP *>(x),
            *reinterpret_cast<const MNN::Express::VARP *>(y))));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_greater_equal(
    const ailo_mnn_express_varp *x, const ailo_mnn_express_varp *y,
    ailo_mnn_express_varp **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(x, "x is required");
    require(y, "y is required");
    *out = reinterpret_cast<ailo_mnn_express_varp *>(
        new MNN::Express::VARP(::MNN::Express::_GreaterEqual(
            *reinterpret_cast<const MNN::Express::VARP *>(x),
            *reinterpret_cast<const MNN::Express::VARP *>(y))));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_grid_sample(
    const ailo_mnn_express_varp *input, const ailo_mnn_express_varp *grid,
    ailo_mnn_express_interpolation_method mode,
    ailo_mnn_express_grid_sample_padding_mode padding_mode,
    ailo_bool align_corners, ailo_mnn_express_varp **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(input, "input is required");
    require(grid, "grid is required");
    *out = reinterpret_cast<ailo_mnn_express_varp *>(
        new MNN::Express::VARP(::MNN::Express::_GridSample(
            *reinterpret_cast<const MNN::Express::VARP *>(input),
            *reinterpret_cast<const MNN::Express::VARP *>(grid),
            static_cast<MNN::Express::InterpolationMethod>(mode),
            static_cast<MNN::Express::GridSamplePaddingMode>(padding_mode),
            static_cast<bool>(align_corners))));
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_express_hardswish(const ailo_mnn_express_varp *x,
                           ailo_mnn_express_varp **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(x, "x is required");
    *out = reinterpret_cast<ailo_mnn_express_varp *>(
        new MNN::Express::VARP(::MNN::Express::_Hardswish(
            *reinterpret_cast<const MNN::Express::VARP *>(x))));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_histogram(
    const ailo_mnn_express_varp *x, int bin, int min, int max, int channel,
    ailo_mnn_express_varp **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(x, "x is required");
    *out = reinterpret_cast<ailo_mnn_express_varp *>(
        new MNN::Express::VARP(::MNN::Express::_Histogram(
            *reinterpret_cast<const MNN::Express::VARP *>(x),
            static_cast<int>(bin), static_cast<int>(min), static_cast<int>(max),
            static_cast<int>(channel))));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_im2_col(
    const ailo_mnn_express_varp *x, const ailo_mnn_vector_int *kernel_size,
    const ailo_mnn_vector_int *dilate, const ailo_mnn_vector_int *pads,
    const ailo_mnn_vector_int *stride, ailo_mnn_express_varp **out,
    ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(x, "x is required");
    require(kernel_size, "kernel_size is required");
    require(dilate, "dilate is required");
    require(pads, "pads is required");
    require(stride, "stride is required");
    *out = reinterpret_cast<ailo_mnn_express_varp *>(
        new MNN::Express::VARP(::MNN::Express::_Im2Col(
            *reinterpret_cast<const MNN::Express::VARP *>(x),
            *reinterpret_cast<const std::vector<int> *>(kernel_size),
            *reinterpret_cast<const std::vector<int> *>(dilate),
            *reinterpret_cast<const std::vector<int> *>(pads),
            *reinterpret_cast<const std::vector<int> *>(stride))));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_image_process(
    const ailo_mnn_express_varp *input,
    const ailo_mnn_cv_image_process_config *config,
    const ailo_mnn_cv_matrix *matrix, int oh, int ow, int oc, int dtype,
    unsigned char pad_val, ailo_mnn_express_varp **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(input, "input is required");
    require(config, "config is required");
    require(matrix, "matrix is required");
    *out = reinterpret_cast<ailo_mnn_express_varp *>(
        new MNN::Express::VARP(::MNN::Express::_ImageProcess(
            *reinterpret_cast<const MNN::Express::VARP *>(input),
            *reinterpret_cast<const MNN::CV::ImageProcess::Config *>(config),
            *reinterpret_cast<const MNN::CV::Matrix *>(matrix),
            static_cast<int>(oh), static_cast<int>(ow), static_cast<int>(oc),
            static_cast<int>(dtype), static_cast<uint8_t>(pad_val))));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_inner_product(
    ailo_mnn_vector_float *weight, ailo_mnn_vector_float *bias,
    const ailo_mnn_express_varp *x, const ailo_mnn_vector_int *output_shape,
    ailo_mnn_express_varp **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(weight, "weight is required");
    require(bias, "bias is required");
    require(x, "x is required");
    require(output_shape, "output_shape is required");
    *out = reinterpret_cast<ailo_mnn_express_varp *>(
        new MNN::Express::VARP(::MNN::Express::_InnerProduct(
            std::move(*reinterpret_cast<std::vector<float> *>(weight)),
            std::move(*reinterpret_cast<std::vector<float> *>(bias)),
            *reinterpret_cast<const MNN::Express::VARP *>(x),
            *reinterpret_cast<const std::vector<int> *>(output_shape))));
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_express_input(const ailo_mnn_vector_int *shape,
                       ailo_mnn_express_dimensionformat data_format,
                       const ailo_mnn_halide_type_t *dtype,
                       ailo_mnn_express_varp **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(shape, "shape is required");
    require(dtype, "dtype is required");
    *out = reinterpret_cast<ailo_mnn_express_varp *>(
        new MNN::Express::VARP(::MNN::Express::_Input(
            *reinterpret_cast<const std::vector<int> *>(shape),
            static_cast<MNN::Express::Dimensionformat>(data_format),
            *reinterpret_cast<const halide_type_t *>(dtype))));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_int8_to_float_varp_varp(
    const ailo_mnn_express_varp *x, const ailo_mnn_express_varp *scale,
    ailo_mnn_express_varp **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(x, "x is required");
    require(scale, "scale is required");
    *out = reinterpret_cast<ailo_mnn_express_varp *>(
        new MNN::Express::VARP(::MNN::Express::_Int8ToFloat(
            *reinterpret_cast<const MNN::Express::VARP *>(x),
            *reinterpret_cast<const MNN::Express::VARP *>(scale))));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_int8_to_float_varp_varp_int8_t(
    const ailo_mnn_express_varp *x, const ailo_mnn_express_varp *scale,
    signed char zero_point, ailo_mnn_express_varp **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(x, "x is required");
    require(scale, "scale is required");
    *out = reinterpret_cast<ailo_mnn_express_varp *>(
        new MNN::Express::VARP(::MNN::Express::_Int8ToFloat(
            *reinterpret_cast<const MNN::Express::VARP *>(x),
            *reinterpret_cast<const MNN::Express::VARP *>(scale),
            static_cast<int8_t>(zero_point))));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_interp(
    const ailo_mnn_vector_express_varp *xs, float width_scale,
    float height_scale, int output_width, int output_height, int resize_type,
    ailo_bool align_corners, ailo_mnn_express_varp **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(xs, "xs is required");
    *out = reinterpret_cast<ailo_mnn_express_varp *>(
        new MNN::Express::VARP(::MNN::Express::_Interp(
            *reinterpret_cast<const std::vector<MNN::Express::VARP> *>(xs),
            static_cast<float>(width_scale), static_cast<float>(height_scale),
            static_cast<int>(output_width), static_cast<int>(output_height),
            static_cast<int>(resize_type), static_cast<bool>(align_corners))));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_json_op(
    const ailo_mnn_vector_express_varp *x, const char *op_describe,
    int output_number, ailo_mnn_vector_express_varp **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(x, "x is required");
    *out = reinterpret_cast<ailo_mnn_vector_express_varp *>(
        new std::vector<MNN::Express::VARP>(::MNN::Express::_JSONOp(
            *reinterpret_cast<const std::vector<MNN::Express::VARP> *>(x),
            reinterpret_cast<const char *>(op_describe),
            static_cast<int>(output_number))));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_less(
    const ailo_mnn_express_varp *x, const ailo_mnn_express_varp *y,
    ailo_mnn_express_varp **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(x, "x is required");
    require(y, "y is required");
    *out = reinterpret_cast<ailo_mnn_express_varp *>(
        new MNN::Express::VARP(::MNN::Express::_Less(
            *reinterpret_cast<const MNN::Express::VARP *>(x),
            *reinterpret_cast<const MNN::Express::VARP *>(y))));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_less_equal(
    const ailo_mnn_express_varp *x, const ailo_mnn_express_varp *y,
    ailo_mnn_express_varp **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(x, "x is required");
    require(y, "y is required");
    *out = reinterpret_cast<ailo_mnn_express_varp *>(
        new MNN::Express::VARP(::MNN::Express::_LessEqual(
            *reinterpret_cast<const MNN::Express::VARP *>(x),
            *reinterpret_cast<const MNN::Express::VARP *>(y))));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_lin_space(
    const ailo_mnn_express_varp *start, const ailo_mnn_express_varp *stop,
    const ailo_mnn_express_varp *num, ailo_mnn_express_varp **out,
    ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(start, "start is required");
    require(stop, "stop is required");
    require(num, "num is required");
    *out = reinterpret_cast<ailo_mnn_express_varp *>(
        new MNN::Express::VARP(::MNN::Express::_LinSpace(
            *reinterpret_cast<const MNN::Express::VARP *>(start),
            *reinterpret_cast<const MNN::Express::VARP *>(stop),
            *reinterpret_cast<const MNN::Express::VARP *>(num))));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_log(const ailo_mnn_express_varp *x,
                                                 ailo_mnn_express_varp **out,
                                                 ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(x, "x is required");
    *out = reinterpret_cast<ailo_mnn_express_varp *>(
        new MNN::Express::VARP(::MNN::Express::_Log(
            *reinterpret_cast<const MNN::Express::VARP *>(x))));
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_express_log1p(const ailo_mnn_express_varp *x,
                       ailo_mnn_express_varp **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(x, "x is required");
    *out = reinterpret_cast<ailo_mnn_express_varp *>(
        new MNN::Express::VARP(::MNN::Express::_Log1p(
            *reinterpret_cast<const MNN::Express::VARP *>(x))));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_logical_or(
    const ailo_mnn_express_varp *x, const ailo_mnn_express_varp *y,
    ailo_mnn_express_varp **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(x, "x is required");
    require(y, "y is required");
    *out = reinterpret_cast<ailo_mnn_express_varp *>(
        new MNN::Express::VARP(::MNN::Express::_LogicalOr(
            *reinterpret_cast<const MNN::Express::VARP *>(x),
            *reinterpret_cast<const MNN::Express::VARP *>(y))));
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_express_loop(const ailo_mnn_vector_express_varp *x,
                      const ailo_mnn_string *submodule_name,
                      ailo_mnn_vector_express_varp **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(x, "x is required");
    require(submodule_name, "submodule_name is required");
    *out = reinterpret_cast<ailo_mnn_vector_express_varp *>(
        new std::vector<MNN::Express::VARP>(::MNN::Express::_Loop(
            *reinterpret_cast<const std::vector<MNN::Express::VARP> *>(x),
            *reinterpret_cast<const std::string *>(submodule_name))));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_mat_mul(
    const ailo_mnn_express_varp *a, const ailo_mnn_express_varp *b,
    ailo_bool tranpose_a, ailo_bool tranpose_b, ailo_mnn_express_varp **out,
    ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(a, "a is required");
    require(b, "b is required");
    *out = reinterpret_cast<ailo_mnn_express_varp *>(
        new MNN::Express::VARP(::MNN::Express::_MatMul(
            *reinterpret_cast<const MNN::Express::VARP *>(a),
            *reinterpret_cast<const MNN::Express::VARP *>(b),
            static_cast<bool>(tranpose_a), static_cast<bool>(tranpose_b))));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_matrix_band_part(
    const ailo_mnn_express_varp *input, const ailo_mnn_express_varp *num_lower,
    const ailo_mnn_express_varp *num_upper, ailo_mnn_express_varp **out,
    ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(input, "input is required");
    require(num_lower, "num_lower is required");
    require(num_upper, "num_upper is required");
    *out = reinterpret_cast<ailo_mnn_express_varp *>(
        new MNN::Express::VARP(::MNN::Express::_MatrixBandPart(
            *reinterpret_cast<const MNN::Express::VARP *>(input),
            *reinterpret_cast<const MNN::Express::VARP *>(num_lower),
            *reinterpret_cast<const MNN::Express::VARP *>(num_upper))));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_max(
    const ailo_mnn_express_varp *a, const ailo_mnn_express_varp *b,
    const ailo_mnn_vector_float *coeff, ailo_mnn_express_varp **out,
    ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(a, "a is required");
    require(b, "b is required");
    require(coeff, "coeff is required");
    *out = reinterpret_cast<ailo_mnn_express_varp *>(
        new MNN::Express::VARP(::MNN::Express::_Max(
            *reinterpret_cast<const MNN::Express::VARP *>(a),
            *reinterpret_cast<const MNN::Express::VARP *>(b),
            *reinterpret_cast<const std::vector<float> *>(coeff))));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_max_pool(
    const ailo_mnn_express_varp *x, const ailo_mnn_vector_int *kernel,
    const ailo_mnn_vector_int *stride, ailo_mnn_express_padding_mode pad,
    const ailo_mnn_vector_int *pads, ailo_mnn_express_varp **out,
    ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(x, "x is required");
    require(kernel, "kernel is required");
    require(stride, "stride is required");
    require(pads, "pads is required");
    *out = reinterpret_cast<ailo_mnn_express_varp *>(
        new MNN::Express::VARP(::MNN::Express::_MaxPool(
            *reinterpret_cast<const MNN::Express::VARP *>(x),
            *reinterpret_cast<const std::vector<int> *>(kernel),
            *reinterpret_cast<const std::vector<int> *>(stride),
            static_cast<MNN::Express::PaddingMode>(pad),
            *reinterpret_cast<const std::vector<int> *>(pads))));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_maximum(
    const ailo_mnn_express_varp *x, const ailo_mnn_express_varp *y,
    ailo_mnn_express_varp **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(x, "x is required");
    require(y, "y is required");
    *out = reinterpret_cast<ailo_mnn_express_varp *>(
        new MNN::Express::VARP(::MNN::Express::_Maximum(
            *reinterpret_cast<const MNN::Express::VARP *>(x),
            *reinterpret_cast<const MNN::Express::VARP *>(y))));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_minimum(
    const ailo_mnn_express_varp *x, const ailo_mnn_express_varp *y,
    ailo_mnn_express_varp **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(x, "x is required");
    require(y, "y is required");
    *out = reinterpret_cast<ailo_mnn_express_varp *>(
        new MNN::Express::VARP(::MNN::Express::_Minimum(
            *reinterpret_cast<const MNN::Express::VARP *>(x),
            *reinterpret_cast<const MNN::Express::VARP *>(y))));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_mod(const ailo_mnn_express_varp *x,
                                                 const ailo_mnn_express_varp *y,
                                                 ailo_mnn_express_varp **out,
                                                 ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(x, "x is required");
    require(y, "y is required");
    *out = reinterpret_cast<ailo_mnn_express_varp *>(
        new MNN::Express::VARP(::MNN::Express::_Mod(
            *reinterpret_cast<const MNN::Express::VARP *>(x),
            *reinterpret_cast<const MNN::Express::VARP *>(y))));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_moments(
    const ailo_mnn_express_varp *x, const ailo_mnn_vector_int *axis,
    const ailo_mnn_express_varp *shift, ailo_bool keep_dims,
    ailo_mnn_vector_express_varp **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(x, "x is required");
    require(axis, "axis is required");
    require(shift, "shift is required");
    *out = reinterpret_cast<ailo_mnn_vector_express_varp *>(
        new std::vector<MNN::Express::VARP>(::MNN::Express::_Moments(
            *reinterpret_cast<const MNN::Express::VARP *>(x),
            *reinterpret_cast<const std::vector<int> *>(axis),
            *reinterpret_cast<const MNN::Express::VARP *>(shift),
            static_cast<bool>(keep_dims))));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_mul_silu(
    const ailo_mnn_express_varp *x, const ailo_mnn_express_varp *y,
    ailo_mnn_express_varp **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(x, "x is required");
    require(y, "y is required");
    *out = reinterpret_cast<ailo_mnn_express_varp *>(
        new MNN::Express::VARP(::MNN::Express::_MulSilu(
            *reinterpret_cast<const MNN::Express::VARP *>(x),
            *reinterpret_cast<const MNN::Express::VARP *>(y))));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_multiply(
    const ailo_mnn_express_varp *x, const ailo_mnn_express_varp *y,
    ailo_mnn_express_varp **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(x, "x is required");
    require(y, "y is required");
    *out = reinterpret_cast<ailo_mnn_express_varp *>(
        new MNN::Express::VARP(::MNN::Express::_Multiply(
            *reinterpret_cast<const MNN::Express::VARP *>(x),
            *reinterpret_cast<const MNN::Express::VARP *>(y))));
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_express_negative(const ailo_mnn_express_varp *x,
                          ailo_mnn_express_varp **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(x, "x is required");
    *out = reinterpret_cast<ailo_mnn_express_varp *>(
        new MNN::Express::VARP(::MNN::Express::_Negative(
            *reinterpret_cast<const MNN::Express::VARP *>(x))));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_nms(
    const ailo_mnn_express_varp *boxes, const ailo_mnn_express_varp *scores,
    int max_detections, float iou_threshold, float score_threshold,
    ailo_mnn_express_varp **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(boxes, "boxes is required");
    require(scores, "scores is required");
    *out = reinterpret_cast<ailo_mnn_express_varp *>(
        new MNN::Express::VARP(::MNN::Express::_Nms(
            *reinterpret_cast<const MNN::Express::VARP *>(boxes),
            *reinterpret_cast<const MNN::Express::VARP *>(scores),
            static_cast<int>(max_detections), static_cast<float>(iou_threshold),
            static_cast<float>(score_threshold))));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_normalize(
    const ailo_mnn_express_varp *x, ailo_i32 across_spatial,
    ailo_i32 channel_shared, float eps, const ailo_mnn_vector_float *scale,
    ailo_mnn_express_varp **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(x, "x is required");
    require(scale, "scale is required");
    *out = reinterpret_cast<ailo_mnn_express_varp *>(
        new MNN::Express::VARP(::MNN::Express::_Normalize(
            *reinterpret_cast<const MNN::Express::VARP *>(x),
            static_cast<int32_t>(across_spatial),
            static_cast<int32_t>(channel_shared), static_cast<float>(eps),
            *reinterpret_cast<const std::vector<float> *>(scale))));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_not_equal_varp_varp(
    const ailo_mnn_express_varp *x, const ailo_mnn_express_varp *y,
    ailo_mnn_express_varp **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(x, "x is required");
    require(y, "y is required");
    *out = reinterpret_cast<ailo_mnn_express_varp *>(
        new MNN::Express::VARP(::MNN::Express::_NotEqual(
            *reinterpret_cast<const MNN::Express::VARP *>(x),
            *reinterpret_cast<const MNN::Express::VARP *>(y))));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_one_hot(
    const ailo_mnn_express_varp *indices, const ailo_mnn_express_varp *depth,
    const ailo_mnn_express_varp *on_value,
    const ailo_mnn_express_varp *off_value, int axis,
    ailo_mnn_express_varp **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(indices, "indices is required");
    require(depth, "depth is required");
    require(on_value, "on_value is required");
    require(off_value, "off_value is required");
    *out = reinterpret_cast<ailo_mnn_express_varp *>(
        new MNN::Express::VARP(::MNN::Express::_OneHot(
            *reinterpret_cast<const MNN::Express::VARP *>(indices),
            *reinterpret_cast<const MNN::Express::VARP *>(depth),
            *reinterpret_cast<const MNN::Express::VARP *>(on_value),
            *reinterpret_cast<const MNN::Express::VARP *>(off_value),
            static_cast<int>(axis))));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_p_relu(
    const ailo_mnn_express_varp *x, ailo_mnn_vector_float *slopes,
    ailo_mnn_express_varp **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(x, "x is required");
    require(slopes, "slopes is required");
    *out = reinterpret_cast<ailo_mnn_express_varp *>(
        new MNN::Express::VARP(::MNN::Express::_PRelu(
            *reinterpret_cast<const MNN::Express::VARP *>(x),
            std::move(*reinterpret_cast<std::vector<float> *>(slopes)))));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_pad(
    const ailo_mnn_express_varp *x, const ailo_mnn_express_varp *paddings,
    ailo_mnn_express_pad_value_mode mode, ailo_mnn_express_varp **out,
    ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(x, "x is required");
    require(paddings, "paddings is required");
    *out = reinterpret_cast<ailo_mnn_express_varp *>(
        new MNN::Express::VARP(::MNN::Express::_Pad(
            *reinterpret_cast<const MNN::Express::VARP *>(x),
            *reinterpret_cast<const MNN::Express::VARP *>(paddings),
            static_cast<MNN::Express::PadValueMode>(mode))));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_permute(
    const ailo_mnn_express_varp *input, const ailo_mnn_vector_int *dims,
    ailo_mnn_express_varp **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(input, "input is required");
    require(dims, "dims is required");
    *out = reinterpret_cast<ailo_mnn_express_varp *>(
        new MNN::Express::VARP(::MNN::Express::_Permute(
            *reinterpret_cast<const MNN::Express::VARP *>(input),
            *reinterpret_cast<const std::vector<int> *>(dims))));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_pow(const ailo_mnn_express_varp *x,
                                                 const ailo_mnn_express_varp *y,
                                                 ailo_mnn_express_varp **out,
                                                 ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(x, "x is required");
    require(y, "y is required");
    *out = reinterpret_cast<ailo_mnn_express_varp *>(
        new MNN::Express::VARP(::MNN::Express::_Pow(
            *reinterpret_cast<const MNN::Express::VARP *>(x),
            *reinterpret_cast<const MNN::Express::VARP *>(y))));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_prior_box(
    const ailo_mnn_express_varp *feature, const ailo_mnn_express_varp *image,
    const ailo_mnn_vector_float *min_size,
    const ailo_mnn_vector_float *max_size,
    const ailo_mnn_vector_float *aspect_ratio, ailo_bool flip, ailo_bool clip,
    const ailo_mnn_vector_float *variance, unsigned int img_h,
    unsigned int img_w, float step_h, float step_w, float offset,
    ailo_mnn_express_varp **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(feature, "feature is required");
    require(image, "image is required");
    require(min_size, "min_size is required");
    require(max_size, "max_size is required");
    require(aspect_ratio, "aspect_ratio is required");
    require(variance, "variance is required");
    *out = reinterpret_cast<ailo_mnn_express_varp *>(
        new MNN::Express::VARP(::MNN::Express::_PriorBox(
            *reinterpret_cast<const MNN::Express::VARP *>(feature),
            *reinterpret_cast<const MNN::Express::VARP *>(image),
            *reinterpret_cast<const std::vector<float> *>(min_size),
            *reinterpret_cast<const std::vector<float> *>(max_size),
            *reinterpret_cast<const std::vector<float> *>(aspect_ratio),
            static_cast<bool>(flip), static_cast<bool>(clip),
            *reinterpret_cast<const std::vector<float> *>(variance),
            static_cast<unsigned int>(img_h), static_cast<unsigned int>(img_w),
            static_cast<float>(step_h), static_cast<float>(step_w),
            static_cast<float>(offset))));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_prod(
    const ailo_mnn_express_varp *a, const ailo_mnn_express_varp *b,
    const ailo_mnn_vector_float *coeff, ailo_mnn_express_varp **out,
    ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(a, "a is required");
    require(b, "b is required");
    require(coeff, "coeff is required");
    *out = reinterpret_cast<ailo_mnn_express_varp *>(
        new MNN::Express::VARP(::MNN::Express::_Prod(
            *reinterpret_cast<const MNN::Express::VARP *>(a),
            *reinterpret_cast<const MNN::Express::VARP *>(b),
            *reinterpret_cast<const std::vector<float> *>(coeff))));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_roi_align(
    const ailo_mnn_express_varp *input, const ailo_mnn_express_varp *roi,
    int pooled_height, int pooled_width, float spatial_scale,
    int sampling_ratio, ailo_bool aligned,
    ailo_mnn_express_pooling_mode pool_type, ailo_bool output_grad,
    const ailo_mnn_express_varp *backward_diff, ailo_mnn_express_varp **out,
    ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(input, "input is required");
    require(roi, "roi is required");
    require(backward_diff, "backward_diff is required");
    *out = reinterpret_cast<ailo_mnn_express_varp *>(
        new MNN::Express::VARP(::MNN::Express::_ROIAlign(
            *reinterpret_cast<const MNN::Express::VARP *>(input),
            *reinterpret_cast<const MNN::Express::VARP *>(roi),
            static_cast<int>(pooled_height), static_cast<int>(pooled_width),
            static_cast<float>(spatial_scale), static_cast<int>(sampling_ratio),
            static_cast<bool>(aligned),
            static_cast<MNN::Express::PoolingMode>(pool_type),
            static_cast<bool>(output_grad),
            *reinterpret_cast<const MNN::Express::VARP *>(backward_diff))));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_roi_pooling(
    const ailo_mnn_express_varp *input, const ailo_mnn_express_varp *roi,
    int pooled_height, int pooled_width, float spatial_scale,
    ailo_bool output_grad, const ailo_mnn_express_varp *backward_diff,
    ailo_mnn_express_varp **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(input, "input is required");
    require(roi, "roi is required");
    require(backward_diff, "backward_diff is required");
    *out = reinterpret_cast<ailo_mnn_express_varp *>(
        new MNN::Express::VARP(::MNN::Express::_ROIPooling(
            *reinterpret_cast<const MNN::Express::VARP *>(input),
            *reinterpret_cast<const MNN::Express::VARP *>(roi),
            static_cast<int>(pooled_height), static_cast<int>(pooled_width),
            static_cast<float>(spatial_scale), static_cast<bool>(output_grad),
            *reinterpret_cast<const MNN::Express::VARP *>(backward_diff))));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_random_unifom(
    const ailo_mnn_express_varp *shape, const ailo_mnn_halide_type_t *dtype,
    float low, float high, int seed0, int seed1, ailo_mnn_express_varp **out,
    ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(shape, "shape is required");
    require(dtype, "dtype is required");
    *out = reinterpret_cast<ailo_mnn_express_varp *>(
        new MNN::Express::VARP(::MNN::Express::_RandomUnifom(
            *reinterpret_cast<const MNN::Express::VARP *>(shape),
            *reinterpret_cast<const halide_type_t *>(dtype),
            static_cast<float>(low), static_cast<float>(high),
            static_cast<int>(seed0), static_cast<int>(seed1))));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_range(
    const ailo_mnn_express_varp *start, const ailo_mnn_express_varp *limit,
    const ailo_mnn_express_varp *delta, ailo_mnn_express_varp **out,
    ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(start, "start is required");
    require(limit, "limit is required");
    require(delta, "delta is required");
    *out = reinterpret_cast<ailo_mnn_express_varp *>(
        new MNN::Express::VARP(::MNN::Express::_Range(
            *reinterpret_cast<const MNN::Express::VARP *>(start),
            *reinterpret_cast<const MNN::Express::VARP *>(limit),
            *reinterpret_cast<const MNN::Express::VARP *>(delta))));
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_express_rank(const ailo_mnn_express_varp *input,
                      ailo_mnn_express_varp **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(input, "input is required");
    *out = reinterpret_cast<ailo_mnn_express_varp *>(
        new MNN::Express::VARP(::MNN::Express::_Rank(
            *reinterpret_cast<const MNN::Express::VARP *>(input))));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_raster(
    const ailo_mnn_vector_express_varp *vars,
    const ailo_mnn_vector_int *regions, const ailo_mnn_vector_int *shape,
    ailo_mnn_express_varp **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(vars, "vars is required");
    require(regions, "regions is required");
    require(shape, "shape is required");
    *out = reinterpret_cast<ailo_mnn_express_varp *>(
        new MNN::Express::VARP(::MNN::Express::_Raster(
            *reinterpret_cast<const std::vector<MNN::Express::VARP> *>(vars),
            *reinterpret_cast<const std::vector<int> *>(regions),
            *reinterpret_cast<const std::vector<int> *>(shape))));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_raster_raw(
    const ailo_mnn_vector_express_varp *vars, const ailo_mnn_vector_int *region,
    const ailo_mnn_vector_int *shape, const ailo_mnn_halide_type_t *data_type,
    ailo_mnn_express_dimensionformat format, ailo_mnn_express_varp **out,
    ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(vars, "vars is required");
    require(region, "region is required");
    require(shape, "shape is required");
    require(data_type, "data_type is required");
    *out = reinterpret_cast<ailo_mnn_express_varp *>(
        new MNN::Express::VARP(::MNN::Express::_RasterRaw(
            *reinterpret_cast<const std::vector<MNN::Express::VARP> *>(vars),
            *reinterpret_cast<const std::vector<int> *>(region),
            *reinterpret_cast<const std::vector<int> *>(shape),
            *reinterpret_cast<const halide_type_t *>(data_type),
            static_cast<MNN::Express::Dimensionformat>(format))));
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_express_reciprocal(const ailo_mnn_express_varp *x,
                            ailo_mnn_express_varp **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(x, "x is required");
    *out = reinterpret_cast<ailo_mnn_express_varp *>(
        new MNN::Express::VARP(::MNN::Express::_Reciprocal(
            *reinterpret_cast<const MNN::Express::VARP *>(x))));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_reduce_all(
    const ailo_mnn_express_varp *input_variable,
    const ailo_mnn_vector_int *axis, ailo_bool keep_dims,
    ailo_mnn_express_varp **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(input_variable, "input_variable is required");
    require(axis, "axis is required");
    *out = reinterpret_cast<ailo_mnn_express_varp *>(
        new MNN::Express::VARP(::MNN::Express::_ReduceAll(
            *reinterpret_cast<const MNN::Express::VARP *>(input_variable),
            *reinterpret_cast<const std::vector<int> *>(axis),
            static_cast<bool>(keep_dims))));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_reduce_all_mutable(
    const ailo_mnn_express_varp *input_variable,
    const ailo_mnn_express_varp *axis, ailo_bool keep_dims,
    ailo_mnn_express_varp **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(input_variable, "input_variable is required");
    require(axis, "axis is required");
    *out = reinterpret_cast<ailo_mnn_express_varp *>(
        new MNN::Express::VARP(::MNN::Express::_ReduceAllMutable(
            *reinterpret_cast<const MNN::Express::VARP *>(input_variable),
            *reinterpret_cast<const MNN::Express::VARP *>(axis),
            static_cast<bool>(keep_dims))));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_reduce_any(
    const ailo_mnn_express_varp *input_variable,
    const ailo_mnn_vector_int *axis, ailo_bool keep_dims,
    ailo_mnn_express_varp **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(input_variable, "input_variable is required");
    require(axis, "axis is required");
    *out = reinterpret_cast<ailo_mnn_express_varp *>(
        new MNN::Express::VARP(::MNN::Express::_ReduceAny(
            *reinterpret_cast<const MNN::Express::VARP *>(input_variable),
            *reinterpret_cast<const std::vector<int> *>(axis),
            static_cast<bool>(keep_dims))));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_reduce_any_mutable(
    const ailo_mnn_express_varp *input_variable,
    const ailo_mnn_express_varp *axis, ailo_bool keep_dims,
    ailo_mnn_express_varp **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(input_variable, "input_variable is required");
    require(axis, "axis is required");
    *out = reinterpret_cast<ailo_mnn_express_varp *>(
        new MNN::Express::VARP(::MNN::Express::_ReduceAnyMutable(
            *reinterpret_cast<const MNN::Express::VARP *>(input_variable),
            *reinterpret_cast<const MNN::Express::VARP *>(axis),
            static_cast<bool>(keep_dims))));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_reduce_max(
    const ailo_mnn_express_varp *input_variable,
    const ailo_mnn_vector_int *axis, ailo_bool keep_dims,
    ailo_mnn_express_varp **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(input_variable, "input_variable is required");
    require(axis, "axis is required");
    *out = reinterpret_cast<ailo_mnn_express_varp *>(
        new MNN::Express::VARP(::MNN::Express::_ReduceMax(
            *reinterpret_cast<const MNN::Express::VARP *>(input_variable),
            *reinterpret_cast<const std::vector<int> *>(axis),
            static_cast<bool>(keep_dims))));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_reduce_max_mutable(
    const ailo_mnn_express_varp *input_variable,
    const ailo_mnn_express_varp *axis, ailo_bool keep_dims,
    ailo_mnn_express_varp **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(input_variable, "input_variable is required");
    require(axis, "axis is required");
    *out = reinterpret_cast<ailo_mnn_express_varp *>(
        new MNN::Express::VARP(::MNN::Express::_ReduceMaxMutable(
            *reinterpret_cast<const MNN::Express::VARP *>(input_variable),
            *reinterpret_cast<const MNN::Express::VARP *>(axis),
            static_cast<bool>(keep_dims))));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_reduce_mean(
    const ailo_mnn_express_varp *input_variable,
    const ailo_mnn_vector_int *axis, ailo_bool keep_dims,
    ailo_mnn_express_varp **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(input_variable, "input_variable is required");
    require(axis, "axis is required");
    *out = reinterpret_cast<ailo_mnn_express_varp *>(
        new MNN::Express::VARP(::MNN::Express::_ReduceMean(
            *reinterpret_cast<const MNN::Express::VARP *>(input_variable),
            *reinterpret_cast<const std::vector<int> *>(axis),
            static_cast<bool>(keep_dims))));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_reduce_mean_mutable(
    const ailo_mnn_express_varp *input_variable,
    const ailo_mnn_express_varp *axis, ailo_bool keep_dims,
    ailo_mnn_express_varp **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(input_variable, "input_variable is required");
    require(axis, "axis is required");
    *out = reinterpret_cast<ailo_mnn_express_varp *>(
        new MNN::Express::VARP(::MNN::Express::_ReduceMeanMutable(
            *reinterpret_cast<const MNN::Express::VARP *>(input_variable),
            *reinterpret_cast<const MNN::Express::VARP *>(axis),
            static_cast<bool>(keep_dims))));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_reduce_min(
    const ailo_mnn_express_varp *input_variable,
    const ailo_mnn_vector_int *axis, ailo_bool keep_dims,
    ailo_mnn_express_varp **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(input_variable, "input_variable is required");
    require(axis, "axis is required");
    *out = reinterpret_cast<ailo_mnn_express_varp *>(
        new MNN::Express::VARP(::MNN::Express::_ReduceMin(
            *reinterpret_cast<const MNN::Express::VARP *>(input_variable),
            *reinterpret_cast<const std::vector<int> *>(axis),
            static_cast<bool>(keep_dims))));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_reduce_min_mutable(
    const ailo_mnn_express_varp *input_variable,
    const ailo_mnn_express_varp *axis, ailo_bool keep_dims,
    ailo_mnn_express_varp **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(input_variable, "input_variable is required");
    require(axis, "axis is required");
    *out = reinterpret_cast<ailo_mnn_express_varp *>(
        new MNN::Express::VARP(::MNN::Express::_ReduceMinMutable(
            *reinterpret_cast<const MNN::Express::VARP *>(input_variable),
            *reinterpret_cast<const MNN::Express::VARP *>(axis),
            static_cast<bool>(keep_dims))));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_reduce_prod(
    const ailo_mnn_express_varp *input_variable,
    const ailo_mnn_vector_int *axis, ailo_bool keep_dims,
    ailo_mnn_express_varp **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(input_variable, "input_variable is required");
    require(axis, "axis is required");
    *out = reinterpret_cast<ailo_mnn_express_varp *>(
        new MNN::Express::VARP(::MNN::Express::_ReduceProd(
            *reinterpret_cast<const MNN::Express::VARP *>(input_variable),
            *reinterpret_cast<const std::vector<int> *>(axis),
            static_cast<bool>(keep_dims))));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_reduce_prod_mutable(
    const ailo_mnn_express_varp *input_variable,
    const ailo_mnn_express_varp *axis, ailo_bool keep_dims,
    ailo_mnn_express_varp **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(input_variable, "input_variable is required");
    require(axis, "axis is required");
    *out = reinterpret_cast<ailo_mnn_express_varp *>(
        new MNN::Express::VARP(::MNN::Express::_ReduceProdMutable(
            *reinterpret_cast<const MNN::Express::VARP *>(input_variable),
            *reinterpret_cast<const MNN::Express::VARP *>(axis),
            static_cast<bool>(keep_dims))));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_reduce_sum(
    const ailo_mnn_express_varp *input_variable,
    const ailo_mnn_vector_int *axis, ailo_bool keep_dims,
    ailo_mnn_express_varp **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(input_variable, "input_variable is required");
    require(axis, "axis is required");
    *out = reinterpret_cast<ailo_mnn_express_varp *>(
        new MNN::Express::VARP(::MNN::Express::_ReduceSum(
            *reinterpret_cast<const MNN::Express::VARP *>(input_variable),
            *reinterpret_cast<const std::vector<int> *>(axis),
            static_cast<bool>(keep_dims))));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_reduce_sum_mutable(
    const ailo_mnn_express_varp *input_variable,
    const ailo_mnn_express_varp *axis, ailo_bool keep_dims,
    ailo_mnn_express_varp **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(input_variable, "input_variable is required");
    require(axis, "axis is required");
    *out = reinterpret_cast<ailo_mnn_express_varp *>(
        new MNN::Express::VARP(::MNN::Express::_ReduceSumMutable(
            *reinterpret_cast<const MNN::Express::VARP *>(input_variable),
            *reinterpret_cast<const MNN::Express::VARP *>(axis),
            static_cast<bool>(keep_dims))));
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_express_relu(const ailo_mnn_express_varp *x, float slope,
                      ailo_mnn_express_varp **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(x, "x is required");
    *out = reinterpret_cast<ailo_mnn_express_varp *>(new MNN::Express::VARP(
        ::MNN::Express::_Relu(*reinterpret_cast<const MNN::Express::VARP *>(x),
                              static_cast<float>(slope))));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_relu6(
    const ailo_mnn_express_varp *x, float min_value, float max_value,
    ailo_mnn_express_varp **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(x, "x is required");
    *out = reinterpret_cast<ailo_mnn_express_varp *>(new MNN::Express::VARP(
        ::MNN::Express::_Relu6(*reinterpret_cast<const MNN::Express::VARP *>(x),
                               static_cast<float>(min_value),
                               static_cast<float>(max_value))));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_reshape_varp_ints_dimensionformat(
    const ailo_mnn_express_varp *x, const ailo_mnn_vector_int *shape,
    ailo_mnn_express_dimensionformat original_format,
    ailo_mnn_express_varp **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(x, "x is required");
    require(shape, "shape is required");
    *out = reinterpret_cast<ailo_mnn_express_varp *>(
        new MNN::Express::VARP(::MNN::Express::_Reshape(
            *reinterpret_cast<const MNN::Express::VARP *>(x),
            *reinterpret_cast<const std::vector<int> *>(shape),
            static_cast<MNN::Express::Dimensionformat>(original_format))));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_reshape_varp_varp(
    const ailo_mnn_express_varp *x, const ailo_mnn_express_varp *shape,
    ailo_mnn_express_varp **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(x, "x is required");
    require(shape, "shape is required");
    *out = reinterpret_cast<ailo_mnn_express_varp *>(
        new MNN::Express::VARP(::MNN::Express::_Reshape(
            *reinterpret_cast<const MNN::Express::VARP *>(x),
            *reinterpret_cast<const MNN::Express::VARP *>(shape))));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_resize(
    const ailo_mnn_express_varp *images, float x_scale, float y_scale,
    ailo_mnn_express_varp **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(images, "images is required");
    *out = reinterpret_cast<ailo_mnn_express_varp *>(
        new MNN::Express::VARP(::MNN::Express::_Resize(
            *reinterpret_cast<const MNN::Express::VARP *>(images),
            static_cast<float>(x_scale), static_cast<float>(y_scale))));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_reverse(
    const ailo_mnn_express_varp *x, const ailo_mnn_express_varp *axis,
    ailo_mnn_express_varp **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(x, "x is required");
    require(axis, "axis is required");
    *out = reinterpret_cast<ailo_mnn_express_varp *>(
        new MNN::Express::VARP(::MNN::Express::_Reverse(
            *reinterpret_cast<const MNN::Express::VARP *>(x),
            *reinterpret_cast<const MNN::Express::VARP *>(axis))));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_reverse_sequence(
    const ailo_mnn_express_varp *x, const ailo_mnn_express_varp *y,
    int batch_dim, int seq_dim, ailo_mnn_express_varp **out,
    ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(x, "x is required");
    require(y, "y is required");
    *out = reinterpret_cast<ailo_mnn_express_varp *>(
        new MNN::Express::VARP(::MNN::Express::_ReverseSequence(
            *reinterpret_cast<const MNN::Express::VARP *>(x),
            *reinterpret_cast<const MNN::Express::VARP *>(y),
            static_cast<int>(batch_dim), static_cast<int>(seq_dim))));
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_express_round(const ailo_mnn_express_varp *x,
                       ailo_mnn_express_varp **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(x, "x is required");
    *out = reinterpret_cast<ailo_mnn_express_varp *>(
        new MNN::Express::VARP(::MNN::Express::_Round(
            *reinterpret_cast<const MNN::Express::VARP *>(x))));
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_express_rsqrt(const ailo_mnn_express_varp *x,
                       ailo_mnn_express_varp **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(x, "x is required");
    *out = reinterpret_cast<ailo_mnn_express_varp *>(
        new MNN::Express::VARP(::MNN::Express::_Rsqrt(
            *reinterpret_cast<const MNN::Express::VARP *>(x))));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_scalar_const_void_halide_type_t(
    const void *ptr, const ailo_mnn_halide_type_t *type,
    ailo_mnn_express_varp **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(type, "type is required");
    *out = reinterpret_cast<ailo_mnn_express_varp *>(
        new MNN::Express::VARP(::MNN::Express::_Scalar(
            reinterpret_cast<const void *>(ptr),
            *reinterpret_cast<const halide_type_t *>(type))));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_scale(
    const ailo_mnn_express_varp *x, int channels, ailo_mnn_vector_float *scales,
    ailo_mnn_vector_float *bias, ailo_mnn_express_varp **out,
    ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(x, "x is required");
    require(scales, "scales is required");
    require(bias, "bias is required");
    *out = reinterpret_cast<ailo_mnn_express_varp *>(
        new MNN::Express::VARP(::MNN::Express::_Scale(
            *reinterpret_cast<const MNN::Express::VARP *>(x),
            static_cast<int>(channels),
            std::move(*reinterpret_cast<std::vector<float> *>(scales)),
            std::move(*reinterpret_cast<std::vector<float> *>(bias)))));
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_express_scatter_elements_varp_varp_varp_varp_int(
    const ailo_mnn_express_varp *data, const ailo_mnn_express_varp *indices,
    const ailo_mnn_express_varp *updates, const ailo_mnn_express_varp *axis,
    int reduction, ailo_mnn_express_varp **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(data, "data is required");
    require(indices, "indices is required");
    require(updates, "updates is required");
    require(axis, "axis is required");
    *out = reinterpret_cast<ailo_mnn_express_varp *>(
        new MNN::Express::VARP(::MNN::Express::_ScatterElements(
            *reinterpret_cast<const MNN::Express::VARP *>(data),
            *reinterpret_cast<const MNN::Express::VARP *>(indices),
            *reinterpret_cast<const MNN::Express::VARP *>(updates),
            *reinterpret_cast<const MNN::Express::VARP *>(axis),
            static_cast<int>(reduction))));
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_express_scatter_elements_varp_varp_varp_int(
    const ailo_mnn_express_varp *data, const ailo_mnn_express_varp *indices,
    const ailo_mnn_express_varp *updates, int reduction,
    ailo_mnn_express_varp **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(data, "data is required");
    require(indices, "indices is required");
    require(updates, "updates is required");
    *out = reinterpret_cast<ailo_mnn_express_varp *>(
        new MNN::Express::VARP(::MNN::Express::_ScatterElements(
            *reinterpret_cast<const MNN::Express::VARP *>(data),
            *reinterpret_cast<const MNN::Express::VARP *>(indices),
            *reinterpret_cast<const MNN::Express::VARP *>(updates),
            static_cast<int>(reduction))));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_scatter_nd_varp_varp_varp(
    const ailo_mnn_express_varp *indices, const ailo_mnn_express_varp *updates,
    const ailo_mnn_express_varp *shape, ailo_mnn_express_varp **out,
    ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(indices, "indices is required");
    require(updates, "updates is required");
    require(shape, "shape is required");
    *out = reinterpret_cast<ailo_mnn_express_varp *>(
        new MNN::Express::VARP(::MNN::Express::_ScatterNd(
            *reinterpret_cast<const MNN::Express::VARP *>(indices),
            *reinterpret_cast<const MNN::Express::VARP *>(updates),
            *reinterpret_cast<const MNN::Express::VARP *>(shape))));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_scatter_nd_varp_varp_varp_varp(
    const ailo_mnn_express_varp *indices, const ailo_mnn_express_varp *updates,
    const ailo_mnn_express_varp *shape, const ailo_mnn_express_varp *input,
    ailo_mnn_express_varp **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(indices, "indices is required");
    require(updates, "updates is required");
    require(shape, "shape is required");
    require(input, "input is required");
    *out = reinterpret_cast<ailo_mnn_express_varp *>(
        new MNN::Express::VARP(::MNN::Express::_ScatterNd(
            *reinterpret_cast<const MNN::Express::VARP *>(indices),
            *reinterpret_cast<const MNN::Express::VARP *>(updates),
            *reinterpret_cast<const MNN::Express::VARP *>(shape),
            *reinterpret_cast<const MNN::Express::VARP *>(input))));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_scatter_nd_varp_varp_varp_varp_int(
    const ailo_mnn_express_varp *indices, const ailo_mnn_express_varp *updates,
    const ailo_mnn_express_varp *shape, const ailo_mnn_express_varp *input,
    int reduction, ailo_mnn_express_varp **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(indices, "indices is required");
    require(updates, "updates is required");
    require(shape, "shape is required");
    require(input, "input is required");
    *out = reinterpret_cast<ailo_mnn_express_varp *>(
        new MNN::Express::VARP(::MNN::Express::_ScatterNd(
            *reinterpret_cast<const MNN::Express::VARP *>(indices),
            *reinterpret_cast<const MNN::Express::VARP *>(updates),
            *reinterpret_cast<const MNN::Express::VARP *>(shape),
            *reinterpret_cast<const MNN::Express::VARP *>(input),
            static_cast<int>(reduction))));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_scatter_nd_varp_varp_varp_int(
    const ailo_mnn_express_varp *indices, const ailo_mnn_express_varp *updates,
    const ailo_mnn_express_varp *shape, int reduction,
    ailo_mnn_express_varp **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(indices, "indices is required");
    require(updates, "updates is required");
    require(shape, "shape is required");
    *out = reinterpret_cast<ailo_mnn_express_varp *>(
        new MNN::Express::VARP(::MNN::Express::_ScatterNd(
            *reinterpret_cast<const MNN::Express::VARP *>(indices),
            *reinterpret_cast<const MNN::Express::VARP *>(updates),
            *reinterpret_cast<const MNN::Express::VARP *>(shape),
            static_cast<int>(reduction))));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_select(
    const ailo_mnn_express_varp *select, const ailo_mnn_express_varp *input0,
    const ailo_mnn_express_varp *input1, ailo_mnn_express_varp **out,
    ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(select, "select is required");
    require(input0, "input0 is required");
    require(input1, "input1 is required");
    *out = reinterpret_cast<ailo_mnn_express_varp *>(
        new MNN::Express::VARP(::MNN::Express::_Select(
            *reinterpret_cast<const MNN::Express::VARP *>(select),
            *reinterpret_cast<const MNN::Express::VARP *>(input0),
            *reinterpret_cast<const MNN::Express::VARP *>(input1))));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_selu(
    const ailo_mnn_express_varp *features, float scale, float alpha,
    ailo_mnn_express_varp **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(features, "features is required");
    *out = reinterpret_cast<ailo_mnn_express_varp *>(
        new MNN::Express::VARP(::MNN::Express::_Selu(
            *reinterpret_cast<const MNN::Express::VARP *>(features),
            static_cast<float>(scale), static_cast<float>(alpha))));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_set_diff1_d(
    const ailo_mnn_express_varp *x, const ailo_mnn_express_varp *y,
    ailo_mnn_express_varp **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(x, "x is required");
    require(y, "y is required");
    *out = reinterpret_cast<ailo_mnn_express_varp *>(
        new MNN::Express::VARP(::MNN::Express::_SetDiff1D(
            *reinterpret_cast<const MNN::Express::VARP *>(x),
            *reinterpret_cast<const MNN::Express::VARP *>(y))));
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_express_shape(const ailo_mnn_express_varp *input, ailo_bool nchw,
                       ailo_mnn_express_varp **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(input, "input is required");
    *out = reinterpret_cast<ailo_mnn_express_varp *>(
        new MNN::Express::VARP(::MNN::Express::_Shape(
            *reinterpret_cast<const MNN::Express::VARP *>(input),
            static_cast<bool>(nchw))));
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_express_sigmoid(const ailo_mnn_express_varp *x,
                         ailo_mnn_express_varp **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(x, "x is required");
    *out = reinterpret_cast<ailo_mnn_express_varp *>(
        new MNN::Express::VARP(::MNN::Express::_Sigmoid(
            *reinterpret_cast<const MNN::Express::VARP *>(x))));
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_express_sign(const ailo_mnn_express_varp *a,
                      ailo_mnn_express_varp **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(a, "a is required");
    *out = reinterpret_cast<ailo_mnn_express_varp *>(
        new MNN::Express::VARP(::MNN::Express::_Sign(
            *reinterpret_cast<const MNN::Express::VARP *>(a))));
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_express_silu(const ailo_mnn_express_varp *x,
                      ailo_mnn_express_varp **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(x, "x is required");
    *out = reinterpret_cast<ailo_mnn_express_varp *>(
        new MNN::Express::VARP(::MNN::Express::_Silu(
            *reinterpret_cast<const MNN::Express::VARP *>(x))));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_sin(const ailo_mnn_express_varp *x,
                                                 ailo_mnn_express_varp **out,
                                                 ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(x, "x is required");
    *out = reinterpret_cast<ailo_mnn_express_varp *>(
        new MNN::Express::VARP(::MNN::Express::_Sin(
            *reinterpret_cast<const MNN::Express::VARP *>(x))));
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_express_sinh(const ailo_mnn_express_varp *x,
                      ailo_mnn_express_varp **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(x, "x is required");
    *out = reinterpret_cast<ailo_mnn_express_varp *>(
        new MNN::Express::VARP(::MNN::Express::_Sinh(
            *reinterpret_cast<const MNN::Express::VARP *>(x))));
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_express_size(const ailo_mnn_express_varp *input,
                      ailo_mnn_express_varp **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(input, "input is required");
    *out = reinterpret_cast<ailo_mnn_express_varp *>(
        new MNN::Express::VARP(::MNN::Express::_Size(
            *reinterpret_cast<const MNN::Express::VARP *>(input))));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_slice(
    const ailo_mnn_express_varp *x, const ailo_mnn_express_varp *starts,
    const ailo_mnn_express_varp *sizes, ailo_mnn_express_varp **out,
    ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(x, "x is required");
    require(starts, "starts is required");
    require(sizes, "sizes is required");
    *out = reinterpret_cast<ailo_mnn_express_varp *>(
        new MNN::Express::VARP(::MNN::Express::_Slice(
            *reinterpret_cast<const MNN::Express::VARP *>(x),
            *reinterpret_cast<const MNN::Express::VARP *>(starts),
            *reinterpret_cast<const MNN::Express::VARP *>(sizes))));
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_express_softmax(const ailo_mnn_express_varp *logits, int axis,
                         ailo_mnn_express_varp **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(logits, "logits is required");
    *out = reinterpret_cast<ailo_mnn_express_varp *>(
        new MNN::Express::VARP(::MNN::Express::_Softmax(
            *reinterpret_cast<const MNN::Express::VARP *>(logits),
            static_cast<int>(axis))));
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_express_softplus(const ailo_mnn_express_varp *features,
                          ailo_mnn_express_varp **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(features, "features is required");
    *out = reinterpret_cast<ailo_mnn_express_varp *>(
        new MNN::Express::VARP(::MNN::Express::_Softplus(
            *reinterpret_cast<const MNN::Express::VARP *>(features))));
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_express_softsign(const ailo_mnn_express_varp *features,
                          ailo_mnn_express_varp **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(features, "features is required");
    *out = reinterpret_cast<ailo_mnn_express_varp *>(
        new MNN::Express::VARP(::MNN::Express::_Softsign(
            *reinterpret_cast<const MNN::Express::VARP *>(features))));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_sort(
    const ailo_mnn_express_varp *x, int axis, ailo_bool arg, ailo_bool descend,
    ailo_mnn_express_varp **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(x, "x is required");
    *out = reinterpret_cast<ailo_mnn_express_varp *>(new MNN::Express::VARP(
        ::MNN::Express::_Sort(*reinterpret_cast<const MNN::Express::VARP *>(x),
                              static_cast<int>(axis), static_cast<bool>(arg),
                              static_cast<bool>(descend))));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_space_to_batch_nd(
    const ailo_mnn_express_varp *input,
    const ailo_mnn_express_varp *block_shape,
    const ailo_mnn_express_varp *paddings, ailo_mnn_express_varp **out,
    ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(input, "input is required");
    require(block_shape, "block_shape is required");
    require(paddings, "paddings is required");
    *out = reinterpret_cast<ailo_mnn_express_varp *>(
        new MNN::Express::VARP(::MNN::Express::_SpaceToBatchND(
            *reinterpret_cast<const MNN::Express::VARP *>(input),
            *reinterpret_cast<const MNN::Express::VARP *>(block_shape),
            *reinterpret_cast<const MNN::Express::VARP *>(paddings))));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_space_to_depth(
    const ailo_mnn_express_varp *input, int block_size,
    ailo_mnn_express_varp **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(input, "input is required");
    *out = reinterpret_cast<ailo_mnn_express_varp *>(
        new MNN::Express::VARP(::MNN::Express::_SpaceToDepth(
            *reinterpret_cast<const MNN::Express::VARP *>(input),
            static_cast<int>(block_size))));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_split(
    const ailo_mnn_express_varp *value, const ailo_mnn_vector_int *size_splits,
    int axis, ailo_mnn_vector_express_varp **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(value, "value is required");
    require(size_splits, "size_splits is required");
    *out = reinterpret_cast<ailo_mnn_vector_express_varp *>(
        new std::vector<MNN::Express::VARP>(::MNN::Express::_Split(
            *reinterpret_cast<const MNN::Express::VARP *>(value),
            *reinterpret_cast<const std::vector<int> *>(size_splits),
            static_cast<int>(axis))));
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_express_sqrt(const ailo_mnn_express_varp *x,
                      ailo_mnn_express_varp **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(x, "x is required");
    *out = reinterpret_cast<ailo_mnn_express_varp *>(
        new MNN::Express::VARP(::MNN::Express::_Sqrt(
            *reinterpret_cast<const MNN::Express::VARP *>(x))));
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_express_square(const ailo_mnn_express_varp *x,
                        ailo_mnn_express_varp **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(x, "x is required");
    *out = reinterpret_cast<ailo_mnn_express_varp *>(
        new MNN::Express::VARP(::MNN::Express::_Square(
            *reinterpret_cast<const MNN::Express::VARP *>(x))));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_squared_difference(
    const ailo_mnn_express_varp *x, const ailo_mnn_express_varp *y,
    ailo_mnn_express_varp **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(x, "x is required");
    require(y, "y is required");
    *out = reinterpret_cast<ailo_mnn_express_varp *>(
        new MNN::Express::VARP(::MNN::Express::_SquaredDifference(
            *reinterpret_cast<const MNN::Express::VARP *>(x),
            *reinterpret_cast<const MNN::Express::VARP *>(y))));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_squeeze(
    const ailo_mnn_express_varp *input, const ailo_mnn_vector_int *axis,
    ailo_mnn_express_varp **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(input, "input is required");
    require(axis, "axis is required");
    *out = reinterpret_cast<ailo_mnn_express_varp *>(
        new MNN::Express::VARP(::MNN::Express::_Squeeze(
            *reinterpret_cast<const MNN::Express::VARP *>(input),
            *reinterpret_cast<const std::vector<int> *>(axis))));
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_express_stack(const ailo_mnn_vector_express_varp *values, int axis,
                       ailo_mnn_express_varp **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(values, "values is required");
    *out = reinterpret_cast<ailo_mnn_express_varp *>(
        new MNN::Express::VARP(::MNN::Express::_Stack(
            *reinterpret_cast<const std::vector<MNN::Express::VARP> *>(values),
            static_cast<int>(axis))));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_strided_slice(
    const ailo_mnn_express_varp *input, const ailo_mnn_express_varp *begin,
    const ailo_mnn_express_varp *end, const ailo_mnn_express_varp *strided,
    ailo_i32 begin_mask, ailo_i32 end_mask, ailo_i32 ellipsis_mask,
    ailo_i32 new_axis_mask, ailo_i32 shrink_axis_mask,
    ailo_mnn_express_varp **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(input, "input is required");
    require(begin, "begin is required");
    require(end, "end is required");
    require(strided, "strided is required");
    *out = reinterpret_cast<ailo_mnn_express_varp *>(
        new MNN::Express::VARP(::MNN::Express::_StridedSlice(
            *reinterpret_cast<const MNN::Express::VARP *>(input),
            *reinterpret_cast<const MNN::Express::VARP *>(begin),
            *reinterpret_cast<const MNN::Express::VARP *>(end),
            *reinterpret_cast<const MNN::Express::VARP *>(strided),
            static_cast<int32_t>(begin_mask), static_cast<int32_t>(end_mask),
            static_cast<int32_t>(ellipsis_mask),
            static_cast<int32_t>(new_axis_mask),
            static_cast<int32_t>(shrink_axis_mask))));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_strided_slice_write(
    const ailo_mnn_express_varp *input, const ailo_mnn_express_varp *begin,
    const ailo_mnn_express_varp *end, const ailo_mnn_express_varp *strided,
    const ailo_mnn_express_varp *write, ailo_i32 begin_mask, ailo_i32 end_mask,
    ailo_i32 ellipsis_mask, ailo_i32 new_axis_mask, ailo_i32 shrink_axis_mask,
    ailo_mnn_express_varp **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(input, "input is required");
    require(begin, "begin is required");
    require(end, "end is required");
    require(strided, "strided is required");
    require(write, "write is required");
    *out = reinterpret_cast<ailo_mnn_express_varp *>(
        new MNN::Express::VARP(::MNN::Express::_StridedSliceWrite(
            *reinterpret_cast<const MNN::Express::VARP *>(input),
            *reinterpret_cast<const MNN::Express::VARP *>(begin),
            *reinterpret_cast<const MNN::Express::VARP *>(end),
            *reinterpret_cast<const MNN::Express::VARP *>(strided),
            *reinterpret_cast<const MNN::Express::VARP *>(write),
            static_cast<int32_t>(begin_mask), static_cast<int32_t>(end_mask),
            static_cast<int32_t>(ellipsis_mask),
            static_cast<int32_t>(new_axis_mask),
            static_cast<int32_t>(shrink_axis_mask))));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_sub(
    const ailo_mnn_express_varp *a, const ailo_mnn_express_varp *b,
    const ailo_mnn_vector_float *coeff, ailo_mnn_express_varp **out,
    ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(a, "a is required");
    require(b, "b is required");
    require(coeff, "coeff is required");
    *out = reinterpret_cast<ailo_mnn_express_varp *>(
        new MNN::Express::VARP(::MNN::Express::_Sub(
            *reinterpret_cast<const MNN::Express::VARP *>(a),
            *reinterpret_cast<const MNN::Express::VARP *>(b),
            *reinterpret_cast<const std::vector<float> *>(coeff))));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_subtract(
    const ailo_mnn_express_varp *x, const ailo_mnn_express_varp *y,
    ailo_mnn_express_varp **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(x, "x is required");
    require(y, "y is required");
    *out = reinterpret_cast<ailo_mnn_express_varp *>(
        new MNN::Express::VARP(::MNN::Express::_Subtract(
            *reinterpret_cast<const MNN::Express::VARP *>(x),
            *reinterpret_cast<const MNN::Express::VARP *>(y))));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_sum(
    const ailo_mnn_express_varp *a, const ailo_mnn_express_varp *b,
    const ailo_mnn_vector_float *coeff, ailo_mnn_express_varp **out,
    ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(a, "a is required");
    require(b, "b is required");
    require(coeff, "coeff is required");
    *out = reinterpret_cast<ailo_mnn_express_varp *>(
        new MNN::Express::VARP(::MNN::Express::_Sum(
            *reinterpret_cast<const MNN::Express::VARP *>(a),
            *reinterpret_cast<const MNN::Express::VARP *>(b),
            *reinterpret_cast<const std::vector<float> *>(coeff))));
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_express_svd(const ailo_mnn_express_varp *x,
                     ailo_mnn_vector_express_varp **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(x, "x is required");
    *out = reinterpret_cast<ailo_mnn_vector_express_varp *>(
        new std::vector<MNN::Express::VARP>(::MNN::Express::_Svd(
            *reinterpret_cast<const MNN::Express::VARP *>(x))));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_tan(const ailo_mnn_express_varp *x,
                                                 ailo_mnn_express_varp **out,
                                                 ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(x, "x is required");
    *out = reinterpret_cast<ailo_mnn_express_varp *>(
        new MNN::Express::VARP(::MNN::Express::_Tan(
            *reinterpret_cast<const MNN::Express::VARP *>(x))));
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_express_tanh(const ailo_mnn_express_varp *x,
                      ailo_mnn_express_varp **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(x, "x is required");
    *out = reinterpret_cast<ailo_mnn_express_varp *>(
        new MNN::Express::VARP(::MNN::Express::_Tanh(
            *reinterpret_cast<const MNN::Express::VARP *>(x))));
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_express_threshold(const ailo_mnn_express_varp *features, float alpha,
                           ailo_mnn_express_varp **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(features, "features is required");
    *out = reinterpret_cast<ailo_mnn_express_varp *>(
        new MNN::Express::VARP(::MNN::Express::_Threshold(
            *reinterpret_cast<const MNN::Express::VARP *>(features),
            static_cast<float>(alpha))));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_tile(
    const ailo_mnn_express_varp *input, const ailo_mnn_express_varp *multiples,
    ailo_mnn_express_varp **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(input, "input is required");
    require(multiples, "multiples is required");
    *out = reinterpret_cast<ailo_mnn_express_varp *>(
        new MNN::Express::VARP(::MNN::Express::_Tile(
            *reinterpret_cast<const MNN::Express::VARP *>(input),
            *reinterpret_cast<const MNN::Express::VARP *>(multiples))));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_top_kv2(
    const ailo_mnn_express_varp *input0, const ailo_mnn_express_varp *input1,
    ailo_mnn_vector_express_varp **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(input0, "input0 is required");
    require(input1, "input1 is required");
    *out = reinterpret_cast<ailo_mnn_vector_express_varp *>(
        new std::vector<MNN::Express::VARP>(::MNN::Express::_TopKV2(
            *reinterpret_cast<const MNN::Express::VARP *>(input0),
            *reinterpret_cast<const MNN::Express::VARP *>(input1))));
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_express_trainable_param_const_void_ints_dimensionformat_halide_type_t(
    const void *ptr, const ailo_mnn_vector_int *dims,
    ailo_mnn_express_dimensionformat format, const ailo_mnn_halide_type_t *type,
    ailo_mnn_express_varp **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(dims, "dims is required");
    require(type, "type is required");
    *out = reinterpret_cast<ailo_mnn_express_varp *>(
        new MNN::Express::VARP(::MNN::Express::_TrainableParam(
            reinterpret_cast<const void *>(ptr),
            *reinterpret_cast<const std::vector<int> *>(dims),
            static_cast<MNN::Express::Dimensionformat>(format),
            *reinterpret_cast<const halide_type_t *>(type))));
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_express_trainable_param_float_ints_dimensionformat(
    float value, const ailo_mnn_vector_int *dims,
    ailo_mnn_express_dimensionformat format, ailo_mnn_express_varp **out,
    ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(dims, "dims is required");
    *out = reinterpret_cast<ailo_mnn_express_varp *>(
        new MNN::Express::VARP(::MNN::Express::_TrainableParam(
            static_cast<float>(value),
            *reinterpret_cast<const std::vector<int> *>(dims),
            static_cast<MNN::Express::Dimensionformat>(format))));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_transpose_varp_ints(
    const ailo_mnn_express_varp *x, const ailo_mnn_vector_int *perm,
    ailo_mnn_express_varp **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(x, "x is required");
    require(perm, "perm is required");
    *out = reinterpret_cast<ailo_mnn_express_varp *>(
        new MNN::Express::VARP(::MNN::Express::_Transpose(
            *reinterpret_cast<const MNN::Express::VARP *>(x),
            *reinterpret_cast<const std::vector<int> *>(perm))));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_transpose_varp_varp(
    const ailo_mnn_express_varp *x, const ailo_mnn_express_varp *perm,
    ailo_mnn_express_varp **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(x, "x is required");
    require(perm, "perm is required");
    *out = reinterpret_cast<ailo_mnn_express_varp *>(
        new MNN::Express::VARP(::MNN::Express::_Transpose(
            *reinterpret_cast<const MNN::Express::VARP *>(x),
            *reinterpret_cast<const MNN::Express::VARP *>(perm))));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_unravel_index(
    const ailo_mnn_express_varp *indices, const ailo_mnn_express_varp *dims,
    ailo_mnn_express_varp **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(indices, "indices is required");
    require(dims, "dims is required");
    *out = reinterpret_cast<ailo_mnn_express_varp *>(
        new MNN::Express::VARP(::MNN::Express::_UnravelIndex(
            *reinterpret_cast<const MNN::Express::VARP *>(indices),
            *reinterpret_cast<const MNN::Express::VARP *>(dims))));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_unsqueeze(
    const ailo_mnn_express_varp *input, const ailo_mnn_vector_int *axis,
    ailo_mnn_express_varp **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(input, "input is required");
    require(axis, "axis is required");
    *out = reinterpret_cast<ailo_mnn_express_varp *>(
        new MNN::Express::VARP(::MNN::Express::_Unsqueeze(
            *reinterpret_cast<const MNN::Express::VARP *>(input),
            *reinterpret_cast<const std::vector<int> *>(axis))));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_unstack(
    const ailo_mnn_express_varp *value, int axis,
    ailo_mnn_vector_express_varp **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(value, "value is required");
    *out = reinterpret_cast<ailo_mnn_vector_express_varp *>(
        new std::vector<MNN::Express::VARP>(::MNN::Express::_Unstack(
            *reinterpret_cast<const MNN::Express::VARP *>(value),
            static_cast<int>(axis))));
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_express_where(const ailo_mnn_express_varp *x,
                       ailo_mnn_express_varp **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(x, "x is required");
    *out = reinterpret_cast<ailo_mnn_express_varp *>(
        new MNN::Express::VARP(::MNN::Express::_Where(
            *reinterpret_cast<const MNN::Express::VARP *>(x))));
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_express_zero_grad(const ailo_mnn_express_varp *x,
                           ailo_mnn_express_varp **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(x, "x is required");
    *out = reinterpret_cast<ailo_mnn_express_varp *>(
        new MNN::Express::VARP(::MNN::Express::_ZeroGrad(
            *reinterpret_cast<const MNN::Express::VARP *>(x))));
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_express_zeros_like(const ailo_mnn_express_varp *input,
                            ailo_mnn_express_varp **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(input, "input is required");
    *out = reinterpret_cast<ailo_mnn_express_varp *>(
        new MNN::Express::VARP(::MNN::Express::_ZerosLike(
            *reinterpret_cast<const MNN::Express::VARP *>(input))));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_not_equal_variable_varp(
    ailo_mnn_express_variable *src, const ailo_mnn_express_varp *dst,
    ailo_bool *out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(dst, "dst is required");
    *out = static_cast<ailo_bool>(::MNN::Express::operator!=(
        reinterpret_cast<MNN::Express::Variable *>(src),
        *reinterpret_cast<const MNN::Express::VARP *>(dst)));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_equal_variable_varp(
    ailo_mnn_express_variable *src, const ailo_mnn_express_varp *dst,
    ailo_bool *out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(dst, "dst is required");
    *out = static_cast<ailo_bool>(::MNN::Express::operator==(
        reinterpret_cast<MNN::Express::Variable *>(src),
        *reinterpret_cast<const MNN::Express::VARP *>(dst)));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_interpreter_biz_code(
    const ailo_mnn_interpreter *self, const char **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "self is required");
    *out = reinterpret_cast<const char *>(
        reinterpret_cast<const MNN::Interpreter *>(self)->bizCode());
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_interpreter_create_from_buffer(
    const void *buffer, size_t size, ailo_mnn_interpreter **out,
    ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    *out = reinterpret_cast<ailo_mnn_interpreter *>(
        ::MNN::Interpreter::createFromBuffer(
            reinterpret_cast<const void *>(buffer), static_cast<size_t>(size)));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_interpreter_create_from_file(
    const char *file, ailo_mnn_interpreter **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    *out = reinterpret_cast<ailo_mnn_interpreter *>(
        ::MNN::Interpreter::createFromFile(
            reinterpret_cast<const char *>(file)));
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_interpreter_create_multi_path_session_const_std_vector_schedule_config(
    ailo_mnn_interpreter *self, const ailo_mnn_vector_schedule_config *configs,
    ailo_mnn_session **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "self is required");
    require(configs, "configs is required");
    *out = reinterpret_cast<ailo_mnn_session *>(
        reinterpret_cast<MNN::Interpreter *>(self)->createMultiPathSession(
            *reinterpret_cast<const std::vector<MNN::ScheduleConfig> *>(
                configs)));
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_interpreter_create_multi_path_session_const_std_vector_schedule_config_const_runtime_info(
    ailo_mnn_interpreter *self, const ailo_mnn_vector_schedule_config *configs,
    const ailo_mnn_pair_map_mnn_forward_type_shared_ptr_runtime_shared_ptr_runtime
        *runtime,
    ailo_mnn_session **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "self is required");
    require(configs, "configs is required");
    require(runtime, "runtime is required");
    *out = reinterpret_cast<ailo_mnn_session *>(
        reinterpret_cast<MNN::Interpreter *>(self)->createMultiPathSession(
            *reinterpret_cast<const std::vector<MNN::ScheduleConfig> *>(
                configs),
            *reinterpret_cast<const std::pair<
                std::map<MNNForwardType, std::shared_ptr<MNN::Runtime>>,
                std::shared_ptr<MNN::Runtime>> *>(runtime)));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_interpreter_create_runtime(
    const ailo_mnn_vector_schedule_config *configs,
    ailo_mnn_pair_map_mnn_forward_type_shared_ptr_runtime_shared_ptr_runtime *
        *out,
    ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(configs, "configs is required");
    *out = reinterpret_cast<
        ailo_mnn_pair_map_mnn_forward_type_shared_ptr_runtime_shared_ptr_runtime
            *>(
        new std::pair<std::map<MNNForwardType, std::shared_ptr<MNN::Runtime>>,
                      std::shared_ptr<MNN::Runtime>>(
            ::MNN::Interpreter::createRuntime(
                *reinterpret_cast<const std::vector<MNN::ScheduleConfig> *>(
                    configs))));
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_interpreter_create_session_const_schedule_config(
    ailo_mnn_interpreter *self, const ailo_mnn_schedule_config *config,
    ailo_mnn_session **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "self is required");
    require(config, "config is required");
    *out = reinterpret_cast<ailo_mnn_session *>(
        reinterpret_cast<MNN::Interpreter *>(self)->createSession(
            *reinterpret_cast<const MNN::ScheduleConfig *>(config)));
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_interpreter_create_session_const_schedule_config_const_runtime_info(
    ailo_mnn_interpreter *self, const ailo_mnn_schedule_config *config,
    const ailo_mnn_pair_map_mnn_forward_type_shared_ptr_runtime_shared_ptr_runtime
        *runtime,
    ailo_mnn_session **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "self is required");
    require(config, "config is required");
    require(runtime, "runtime is required");
    *out = reinterpret_cast<ailo_mnn_session *>(
        reinterpret_cast<MNN::Interpreter *>(self)->createSession(
            *reinterpret_cast<const MNN::ScheduleConfig *>(config),
            *reinterpret_cast<const std::pair<
                std::map<MNNForwardType, std::shared_ptr<MNN::Runtime>>,
                std::shared_ptr<MNN::Runtime>> *>(runtime)));
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_interpreter_destroy(ailo_mnn_interpreter *net, ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    ::MNN::Interpreter::destroy(reinterpret_cast<MNN::Interpreter *>(net));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_interpreter_get_backend(
    const ailo_mnn_interpreter *self, const ailo_mnn_session *session,
    const ailo_mnn_tensor *tensor, const ailo_mnn_backend **out,
    ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "self is required");
    *out = reinterpret_cast<const ailo_mnn_backend *>(
        reinterpret_cast<const MNN::Interpreter *>(self)->getBackend(
            reinterpret_cast<const MNN::Session *>(session),
            reinterpret_cast<const MNN::Tensor *>(tensor)));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_interpreter_get_model_buffer(
    const ailo_mnn_interpreter *self, ailo_mnn_pair_void_const_ptr_size_t **out,
    ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "self is required");
    *out = reinterpret_cast<ailo_mnn_pair_void_const_ptr_size_t *>(
        new std::pair<const void *, size_t>(
            reinterpret_cast<const MNN::Interpreter *>(self)
                ->getModelBuffer()));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_interpreter_get_model_version(
    const ailo_mnn_interpreter *self, const char **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "self is required");
    *out = reinterpret_cast<const char *>(
        reinterpret_cast<const MNN::Interpreter *>(self)->getModelVersion());
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_interpreter_get_session_info(
    ailo_mnn_interpreter *self, const ailo_mnn_session *session,
    ailo_mnn_interpreter_session_info_code code, void *ptr, ailo_bool *out,
    ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "self is required");
    *out = static_cast<ailo_bool>(
        reinterpret_cast<MNN::Interpreter *>(self)->getSessionInfo(
            reinterpret_cast<const MNN::Session *>(session),
            static_cast<MNN::Interpreter::SessionInfoCode>(code),
            reinterpret_cast<void *>(ptr)));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_interpreter_get_session_input(
    ailo_mnn_interpreter *self, const ailo_mnn_session *session,
    const char *name, ailo_mnn_tensor **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "self is required");
    *out = reinterpret_cast<ailo_mnn_tensor *>(
        reinterpret_cast<MNN::Interpreter *>(self)->getSessionInput(
            reinterpret_cast<const MNN::Session *>(session),
            reinterpret_cast<const char *>(name)));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_interpreter_get_session_input_all(
    const ailo_mnn_interpreter *self, const ailo_mnn_session *session,
    const ailo_mnn_map_string_tensor_ptr **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "self is required");
    *out = reinterpret_cast<const ailo_mnn_map_string_tensor_ptr *>(
        &(reinterpret_cast<const MNN::Interpreter *>(self)->getSessionInputAll(
            reinterpret_cast<const MNN::Session *>(session))));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_interpreter_get_session_output(
    ailo_mnn_interpreter *self, const ailo_mnn_session *session,
    const char *name, ailo_mnn_tensor **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "self is required");
    *out = reinterpret_cast<ailo_mnn_tensor *>(
        reinterpret_cast<MNN::Interpreter *>(self)->getSessionOutput(
            reinterpret_cast<const MNN::Session *>(session),
            reinterpret_cast<const char *>(name)));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_interpreter_get_session_output_all(
    const ailo_mnn_interpreter *self, const ailo_mnn_session *session,
    const ailo_mnn_map_string_tensor_ptr **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "self is required");
    *out = reinterpret_cast<const ailo_mnn_map_string_tensor_ptr *>(
        &(reinterpret_cast<const MNN::Interpreter *>(self)->getSessionOutputAll(
            reinterpret_cast<const MNN::Session *>(session))));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_interpreter_release_model(
    ailo_mnn_interpreter *self, ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(self, "self is required");
    reinterpret_cast<MNN::Interpreter *>(self)->releaseModel();
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_interpreter_release_session(
    ailo_mnn_interpreter *self, ailo_mnn_session *session, ailo_bool *out,
    ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "self is required");
    *out = static_cast<ailo_bool>(
        reinterpret_cast<MNN::Interpreter *>(self)->releaseSession(
            reinterpret_cast<MNN::Session *>(session)));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_interpreter_resize_session_session(
    ailo_mnn_interpreter *self, ailo_mnn_session *session, ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(self, "self is required");
    reinterpret_cast<MNN::Interpreter *>(self)->resizeSession(
        reinterpret_cast<MNN::Session *>(session));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_interpreter_resize_session_session_int(
    ailo_mnn_interpreter *self, ailo_mnn_session *session, int need_relloc,
    ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(self, "self is required");
    reinterpret_cast<MNN::Interpreter *>(self)->resizeSession(
        reinterpret_cast<MNN::Session *>(session),
        static_cast<int>(need_relloc));
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_interpreter_resize_tensor_tensor_const_std_vector_int(
    ailo_mnn_interpreter *self, ailo_mnn_tensor *tensor,
    const ailo_mnn_vector_int *dims, ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(self, "self is required");
    require(dims, "dims is required");
    reinterpret_cast<MNN::Interpreter *>(self)->resizeTensor(
        reinterpret_cast<MNN::Tensor *>(tensor),
        *reinterpret_cast<const std::vector<int> *>(dims));
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_interpreter_resize_tensor_tensor_int_int_int_int(
    ailo_mnn_interpreter *self, ailo_mnn_tensor *tensor, int batch, int channel,
    int height, int width, ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(self, "self is required");
    reinterpret_cast<MNN::Interpreter *>(self)->resizeTensor(
        reinterpret_cast<MNN::Tensor *>(tensor), static_cast<int>(batch),
        static_cast<int>(channel), static_cast<int>(height),
        static_cast<int>(width));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_interpreter_run_session(
    const ailo_mnn_interpreter *self, ailo_mnn_session *session,
    ailo_mnn_error_code *out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "self is required");
    *out = static_cast<ailo_mnn_error_code>(
        reinterpret_cast<const MNN::Interpreter *>(self)->runSession(
            reinterpret_cast<MNN::Session *>(session)));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_interpreter_run_session_with_call_back(
    const ailo_mnn_interpreter *self, const ailo_mnn_session *session,
    const ailo_mnn_tensor_callback_op_name *before,
    const ailo_mnn_tensor_callback_op_name *end, ailo_bool sync,
    ailo_mnn_error_code *out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "self is required");
    require(before, "before is required");
    require(end, "end is required");
    *out = static_cast<ailo_mnn_error_code>(
        reinterpret_cast<const MNN::Interpreter *>(self)
            ->runSessionWithCallBack(
                reinterpret_cast<const MNN::Session *>(session),
                *reinterpret_cast<
                    const std::function<bool(const std::vector<MNN::Tensor *> &,
                                             const std::string &)> *>(before),
                *reinterpret_cast<
                    const std::function<bool(const std::vector<MNN::Tensor *> &,
                                             const std::string &)> *>(end),
                static_cast<bool>(sync)));
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_interpreter_run_session_with_call_back_info(
    const ailo_mnn_interpreter *self, const ailo_mnn_session *session,
    const ailo_mnn_tensor_callback_op_info *before,
    const ailo_mnn_tensor_callback_op_info *end, ailo_bool sync,
    ailo_mnn_error_code *out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "self is required");
    require(before, "before is required");
    require(end, "end is required");
    *out = static_cast<ailo_mnn_error_code>(
        reinterpret_cast<const MNN::Interpreter *>(self)
            ->runSessionWithCallBackInfo(
                reinterpret_cast<const MNN::Session *>(session),
                *reinterpret_cast<
                    const std::function<bool(const std::vector<MNN::Tensor *> &,
                                             const MNN::OperatorInfo *)> *>(
                    before),
                *reinterpret_cast<
                    const std::function<bool(const std::vector<MNN::Tensor *> &,
                                             const MNN::OperatorInfo *)> *>(
                    end),
                static_cast<bool>(sync)));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_interpreter_set_cache_file(
    ailo_mnn_interpreter *self, const char *cache_file, size_t key_size,
    ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(self, "self is required");
    reinterpret_cast<MNN::Interpreter *>(self)->setCacheFile(
        reinterpret_cast<const char *>(cache_file),
        static_cast<size_t>(key_size));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_interpreter_set_external_file(
    ailo_mnn_interpreter *self, const char *file, size_t flag,
    ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(self, "self is required");
    reinterpret_cast<MNN::Interpreter *>(self)->setExternalFile(
        reinterpret_cast<const char *>(file), static_cast<size_t>(flag));
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_interpreter_set_session_hint_hint_mode_int_size_t(
    ailo_mnn_interpreter *self, ailo_mnn_interpreter_hint_mode hint, int *value,
    size_t size, ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(self, "self is required");
    reinterpret_cast<MNN::Interpreter *>(self)->setSessionHint(
        static_cast<MNN::Interpreter::HintMode>(hint),
        reinterpret_cast<int *>(value), static_cast<size_t>(size));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_interpreter_set_session_hint_hint_mode_int(
    ailo_mnn_interpreter *self, ailo_mnn_interpreter_hint_mode hint, int value,
    ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(self, "self is required");
    reinterpret_cast<MNN::Interpreter *>(self)->setSessionHint(
        static_cast<MNN::Interpreter::HintMode>(hint), static_cast<int>(value));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_interpreter_set_session_mode(
    ailo_mnn_interpreter *self, ailo_mnn_interpreter_session_mode mode,
    ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(self, "self is required");
    reinterpret_cast<MNN::Interpreter *>(self)->setSessionMode(
        static_cast<MNN::Interpreter::SessionMode>(mode));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_interpreter_update_cache_file(
    ailo_mnn_interpreter *self, ailo_mnn_session *session, int flag,
    ailo_mnn_error_code *out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "self is required");
    *out = static_cast<ailo_mnn_error_code>(
        reinterpret_cast<MNN::Interpreter *>(self)->updateCacheFile(
            reinterpret_cast<MNN::Session *>(session), static_cast<int>(flag)));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_interpreter_update_session_to_model(
    ailo_mnn_interpreter *self, ailo_mnn_session *session,
    ailo_mnn_error_code *out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "self is required");
    *out = static_cast<ailo_mnn_error_code>(
        reinterpret_cast<MNN::Interpreter *>(self)->updateSessionToModel(
            reinterpret_cast<MNN::Session *>(session)));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_interpreter_uuid(
    const ailo_mnn_interpreter *self, const char **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "self is required");
    *out = reinterpret_cast<const char *>(
        reinterpret_cast<const MNN::Interpreter *>(self)->uuid());
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_interpreter_free(ailo_mnn_interpreter *self, ailo_error *error) {
  return ailo::client::boundary(
      error, [&] { delete reinterpret_cast<MNN::Interpreter *>(self); });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_operator_info_flops(
    const ailo_mnn_operator_info *self, float *out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "self is required");
    *out = static_cast<float>(
        reinterpret_cast<const MNN::OperatorInfo *>(self)->flops());
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_operator_info_name(const ailo_mnn_operator_info *self,
                            const ailo_mnn_string **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "self is required");
    *out = reinterpret_cast<const ailo_mnn_string *>(
        &(reinterpret_cast<const MNN::OperatorInfo *>(self)->name()));
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_operator_info_type(const ailo_mnn_operator_info *self,
                            const ailo_mnn_string **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "self is required");
    *out = reinterpret_cast<const ailo_mnn_string *>(
        &(reinterpret_cast<const MNN::OperatorInfo *>(self)->type()));
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_tensor_new_const_tensor_dimension_type_bool(
    const ailo_mnn_tensor *tensor, ailo_mnn_tensor_dimension_type type,
    ailo_bool alloc_memory, ailo_mnn_tensor **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    *out = reinterpret_cast<ailo_mnn_tensor *>(
        new MNN::Tensor(reinterpret_cast<const MNN::Tensor *>(tensor),
                        static_cast<MNN::Tensor::DimensionType>(type),
                        static_cast<bool>(alloc_memory)));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_tensor_new_int_dimension_type(
    int dim_size, ailo_mnn_tensor_dimension_type type, ailo_mnn_tensor **out,
    ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    *out = reinterpret_cast<ailo_mnn_tensor *>(
        new MNN::Tensor(static_cast<int>(dim_size),
                        static_cast<MNN::Tensor::DimensionType>(type)));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_tensor_batch(const ailo_mnn_tensor *self,
                                                  int *out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "self is required");
    *out =
        static_cast<int>(reinterpret_cast<const MNN::Tensor *>(self)->batch());
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_tensor_buffer_const(
    const ailo_mnn_tensor *self, const ailo_mnn_halide_buffer_t **out,
    ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "self is required");
    *out = reinterpret_cast<const ailo_mnn_halide_buffer_t *>(
        &(reinterpret_cast<const MNN::Tensor *>(self)->buffer()));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_tensor_buffer_default(
    ailo_mnn_tensor *self, ailo_mnn_halide_buffer_t **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "self is required");
    *out = reinterpret_cast<ailo_mnn_halide_buffer_t *>(
        &(reinterpret_cast<MNN::Tensor *>(self)->buffer()));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_tensor_channel(const ailo_mnn_tensor *self,
                                                    int *out,
                                                    ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "self is required");
    *out = static_cast<int>(
        reinterpret_cast<const MNN::Tensor *>(self)->channel());
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_tensor_clone(const ailo_mnn_tensor *src,
                                                  ailo_bool deep_copy,
                                                  ailo_mnn_tensor **out,
                                                  ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    *out = reinterpret_cast<ailo_mnn_tensor *>(
        ::MNN::Tensor::clone(reinterpret_cast<const MNN::Tensor *>(src),
                             static_cast<bool>(deep_copy)));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_tensor_copy_from_host_tensor(
    ailo_mnn_tensor *self, const ailo_mnn_tensor *host_tensor, ailo_bool *out,
    ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "self is required");
    *out = static_cast<ailo_bool>(
        reinterpret_cast<MNN::Tensor *>(self)->copyFromHostTensor(
            reinterpret_cast<const MNN::Tensor *>(host_tensor)));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_tensor_copy_to_host_tensor(
    const ailo_mnn_tensor *self, ailo_mnn_tensor *host_tensor, ailo_bool *out,
    ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "self is required");
    *out = static_cast<ailo_bool>(
        reinterpret_cast<const MNN::Tensor *>(self)->copyToHostTensor(
            reinterpret_cast<MNN::Tensor *>(host_tensor)));
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_tensor_create_const_std_vector_int_halide_type_t_void_dimension_type(
    const ailo_mnn_vector_int *shape, const ailo_mnn_halide_type_t *type,
    void *data, ailo_mnn_tensor_dimension_type dim_type, ailo_mnn_tensor **out,
    ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(shape, "shape is required");
    require(type, "type is required");
    *out = reinterpret_cast<ailo_mnn_tensor *>(::MNN::Tensor::create(
        *reinterpret_cast<const std::vector<int> *>(shape),
        *reinterpret_cast<const halide_type_t *>(type),
        reinterpret_cast<void *>(data),
        static_cast<MNN::Tensor::DimensionType>(dim_type)));
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_tensor_create_device_const_std_vector_int_halide_type_t_dimension_type(
    const ailo_mnn_vector_int *shape, const ailo_mnn_halide_type_t *type,
    ailo_mnn_tensor_dimension_type dim_type, ailo_mnn_tensor **out,
    ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(shape, "shape is required");
    require(type, "type is required");
    *out = reinterpret_cast<ailo_mnn_tensor *>(::MNN::Tensor::createDevice(
        *reinterpret_cast<const std::vector<int> *>(shape),
        *reinterpret_cast<const halide_type_t *>(type),
        static_cast<MNN::Tensor::DimensionType>(dim_type)));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_tensor_create_host_tensor_from_device(
    const ailo_mnn_tensor *device_tensor, ailo_bool copy_data,
    ailo_mnn_tensor **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    *out = reinterpret_cast<ailo_mnn_tensor *>(
        ::MNN::Tensor::createHostTensorFromDevice(
            reinterpret_cast<const MNN::Tensor *>(device_tensor),
            static_cast<bool>(copy_data)));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_tensor_destroy(ailo_mnn_tensor *tensor,
                                                    ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    ::MNN::Tensor::destroy(reinterpret_cast<MNN::Tensor *>(tensor));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_tensor_device_id(
    const ailo_mnn_tensor *self, ailo_u64 *out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "self is required");
    *out =
        from_unsigned(reinterpret_cast<const MNN::Tensor *>(self)->deviceId());
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_tensor_dimensions(
    const ailo_mnn_tensor *self, int *out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "self is required");
    *out = static_cast<int>(
        reinterpret_cast<const MNN::Tensor *>(self)->dimensions());
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_tensor_element_size(
    const ailo_mnn_tensor *self, int *out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "self is required");
    *out = static_cast<int>(
        reinterpret_cast<const MNN::Tensor *>(self)->elementSize());
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_tensor_get_device_info(
    const ailo_mnn_tensor *self, void *dst, int forward_type, ailo_bool *out,
    ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "self is required");
    *out = static_cast<ailo_bool>(
        reinterpret_cast<const MNN::Tensor *>(self)->getDeviceInfo(
            reinterpret_cast<void *>(dst), static_cast<int>(forward_type)));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_tensor_get_dimension_type(
    const ailo_mnn_tensor *self, ailo_mnn_tensor_dimension_type *out,
    ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "self is required");
    *out = static_cast<ailo_mnn_tensor_dimension_type>(
        reinterpret_cast<const MNN::Tensor *>(self)->getDimensionType());
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_tensor_get_handle_data_type(
    const ailo_mnn_tensor *self, ailo_mnn_tensor_handle_data_type *out,
    ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "self is required");
    *out = static_cast<ailo_mnn_tensor_handle_data_type>(
        reinterpret_cast<const MNN::Tensor *>(self)->getHandleDataType());
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_tensor_get_type(const ailo_mnn_tensor *self,
                         ailo_mnn_halide_type_t **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "self is required");
    *out = reinterpret_cast<ailo_mnn_halide_type_t *>(new halide_type_t(
        reinterpret_cast<const MNN::Tensor *>(self)->getType()));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_tensor_height(const ailo_mnn_tensor *self,
                                                   int *out,
                                                   ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "self is required");
    *out =
        static_cast<int>(reinterpret_cast<const MNN::Tensor *>(self)->height());
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_tensor_host(const ailo_mnn_tensor *self,
                                                 void **out,
                                                 ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "self is required");
    *out = reinterpret_cast<void *>(
        reinterpret_cast<const MNN::Tensor *>(self)->host<void>());
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_tensor_length(const ailo_mnn_tensor *self,
                                                   int index, int *out,
                                                   ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "self is required");
    *out = static_cast<int>(reinterpret_cast<const MNN::Tensor *>(self)->length(
        static_cast<int>(index)));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_tensor_map(
    ailo_mnn_tensor *self, ailo_mnn_tensor_map_type mtype,
    ailo_mnn_tensor_dimension_type dtype, void **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "self is required");
    *out = reinterpret_cast<void *>(reinterpret_cast<MNN::Tensor *>(self)->map(
        static_cast<MNN::Tensor::MapType>(mtype),
        static_cast<MNN::Tensor::DimensionType>(dtype)));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_tensor_print(const ailo_mnn_tensor *self,
                                                  ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(self, "self is required");
    reinterpret_cast<const MNN::Tensor *>(self)->print();
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_tensor_print_shape(const ailo_mnn_tensor *self, ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(self, "self is required");
    reinterpret_cast<const MNN::Tensor *>(self)->printShape();
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_tensor_set_device_ptr(
    ailo_mnn_tensor *self, const void *device_ptr, int memory_type,
    ailo_bool *out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "self is required");
    *out = static_cast<ailo_bool>(
        reinterpret_cast<MNN::Tensor *>(self)->setDevicePtr(
            reinterpret_cast<const void *>(device_ptr),
            static_cast<int>(memory_type)));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_tensor_set_length(ailo_mnn_tensor *self,
                                                       int index, int length,
                                                       ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(self, "self is required");
    reinterpret_cast<MNN::Tensor *>(self)->setLength(static_cast<int>(index),
                                                     static_cast<int>(length));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_tensor_set_stride(ailo_mnn_tensor *self,
                                                       int index, int stride,
                                                       ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(self, "self is required");
    reinterpret_cast<MNN::Tensor *>(self)->setStride(static_cast<int>(index),
                                                     static_cast<int>(stride));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_tensor_set_type(ailo_mnn_tensor *self,
                                                     int type,
                                                     ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(self, "self is required");
    reinterpret_cast<MNN::Tensor *>(self)->setType(static_cast<int>(type));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_tensor_shape(const ailo_mnn_tensor *self,
                                                  ailo_mnn_vector_int **out,
                                                  ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "self is required");
    *out = reinterpret_cast<ailo_mnn_vector_int *>(new std::vector<int>(
        reinterpret_cast<const MNN::Tensor *>(self)->shape()));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_tensor_size(const ailo_mnn_tensor *self,
                                                 int *out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "self is required");
    *out =
        static_cast<int>(reinterpret_cast<const MNN::Tensor *>(self)->size());
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_tensor_stride(const ailo_mnn_tensor *self,
                                                   int index, int *out,
                                                   ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "self is required");
    *out = static_cast<int>(reinterpret_cast<const MNN::Tensor *>(self)->stride(
        static_cast<int>(index)));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_tensor_unmap(
    ailo_mnn_tensor *self, ailo_mnn_tensor_map_type mtype,
    ailo_mnn_tensor_dimension_type dtype, void *map_ptr, ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(self, "self is required");
    reinterpret_cast<MNN::Tensor *>(self)->unmap(
        static_cast<MNN::Tensor::MapType>(mtype),
        static_cast<MNN::Tensor::DimensionType>(dtype),
        reinterpret_cast<void *>(map_ptr));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_tensor_usize(const ailo_mnn_tensor *self,
                                                  size_t *out,
                                                  ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "self is required");
    *out = static_cast<size_t>(
        reinterpret_cast<const MNN::Tensor *>(self)->usize());
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_tensor_wait(ailo_mnn_tensor *self,
                                                 ailo_mnn_tensor_map_type mtype,
                                                 ailo_bool finish, int *out,
                                                 ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "self is required");
    *out = static_cast<int>(reinterpret_cast<MNN::Tensor *>(self)->wait(
        static_cast<MNN::Tensor::MapType>(mtype), static_cast<bool>(finish)));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_tensor_width(const ailo_mnn_tensor *self,
                                                  int *out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "self is required");
    *out =
        static_cast<int>(reinterpret_cast<const MNN::Tensor *>(self)->width());
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_tensor_free(ailo_mnn_tensor *self,
                                                 ailo_error *error) {
  return ailo::client::boundary(
      error, [&] { delete reinterpret_cast<MNN::Tensor *>(self); });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_timer_new(ailo_mnn_timer **out,
                                               ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    *out = reinterpret_cast<ailo_mnn_timer *>(new MNN::Timer());
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_timer_current(const ailo_mnn_timer *self,
                                                   ailo_u64 *out,
                                                   ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "self is required");
    *out = from_unsigned(reinterpret_cast<const MNN::Timer *>(self)->current());
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_timer_duration_in_us(ailo_mnn_timer *self,
                                                          ailo_u64 *out,
                                                          ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "self is required");
    *out = from_unsigned(reinterpret_cast<MNN::Timer *>(self)->durationInUs());
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_timer_reset(ailo_mnn_timer *self,
                                                 ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(self, "self is required");
    reinterpret_cast<MNN::Timer *>(self)->reset();
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_timer_free(ailo_mnn_timer *self,
                                                ailo_error *error) {
  return ailo::client::boundary(
      error, [&] { delete reinterpret_cast<MNN::Timer *>(self); });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_get_version(const char **out,
                                                 ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    *out = reinterpret_cast<const char *>(::MNN::getVersion());
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_halide_dimension_t_new_default(
    ailo_mnn_halide_dimension_t **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    *out = reinterpret_cast<ailo_mnn_halide_dimension_t *>(
        new halide_dimension_t());
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_halide_dimension_t_new_int32_t_int32_t_int32_t_uint32_t(
    ailo_i32 m, ailo_i32 e, ailo_i32 s, ailo_u32 f,
    ailo_mnn_halide_dimension_t **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    *out =
        reinterpret_cast<ailo_mnn_halide_dimension_t *>(new halide_dimension_t(
            static_cast<int32_t>(m), static_cast<int32_t>(e),
            static_cast<int32_t>(s), static_cast<uint32_t>(f)));
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_halide_dimension_t_not_equal(const ailo_mnn_halide_dimension_t *self,
                                      const ailo_mnn_halide_dimension_t *other,
                                      ailo_bool *out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "self is required");
    require(other, "other is required");
    *out = static_cast<ailo_bool>(
        reinterpret_cast<const halide_dimension_t *>(self)->operator!=(
            *reinterpret_cast<const halide_dimension_t *>(other)));
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_halide_dimension_t_equal(const ailo_mnn_halide_dimension_t *self,
                                  const ailo_mnn_halide_dimension_t *other,
                                  ailo_bool *out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "self is required");
    require(other, "other is required");
    *out = static_cast<ailo_bool>(
        reinterpret_cast<const halide_dimension_t *>(self)->operator==(
            *reinterpret_cast<const halide_dimension_t *>(other)));
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_halide_type_of_bool(ailo_mnn_halide_type_t **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    *out = reinterpret_cast<ailo_mnn_halide_type_t *>(
        new halide_type_t(::halide_type_of<bool>()));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_halide_type_of_double(
    ailo_mnn_halide_type_t **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    *out = reinterpret_cast<ailo_mnn_halide_type_t *>(
        new halide_type_t(::halide_type_of<double>()));
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_halide_type_of_float(ailo_mnn_halide_type_t **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    *out = reinterpret_cast<ailo_mnn_halide_type_t *>(
        new halide_type_t(::halide_type_of<float>()));
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_halide_type_of_int(ailo_mnn_halide_type_t **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    *out = reinterpret_cast<ailo_mnn_halide_type_t *>(
        new halide_type_t(::halide_type_of<int>()));
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_halide_type_of_long(ailo_mnn_halide_type_t **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    *out = reinterpret_cast<ailo_mnn_halide_type_t *>(
        new halide_type_t(::halide_type_of<long>()));
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_halide_type_of_short(ailo_mnn_halide_type_t **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    *out = reinterpret_cast<ailo_mnn_halide_type_t *>(
        new halide_type_t(::halide_type_of<short>()));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_halide_type_of_signed_char(
    ailo_mnn_halide_type_t **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    *out = reinterpret_cast<ailo_mnn_halide_type_t *>(
        new halide_type_t(::halide_type_of<signed char>()));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_halide_type_of_unsigned_char(
    ailo_mnn_halide_type_t **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    *out = reinterpret_cast<ailo_mnn_halide_type_t *>(
        new halide_type_t(::halide_type_of<unsigned char>()));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_halide_type_of_unsigned_int(
    ailo_mnn_halide_type_t **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    *out = reinterpret_cast<ailo_mnn_halide_type_t *>(
        new halide_type_t(::halide_type_of<unsigned int>()));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_halide_type_of_unsigned_long(
    ailo_mnn_halide_type_t **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    *out = reinterpret_cast<ailo_mnn_halide_type_t *>(
        new halide_type_t(::halide_type_of<unsigned long>()));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_halide_type_of_unsigned_short(
    ailo_mnn_halide_type_t **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    *out = reinterpret_cast<ailo_mnn_halide_type_t *>(
        new halide_type_t(::halide_type_of<unsigned short>()));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_halide_type_of_pointer(
    ailo_mnn_halide_type_t **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    *out = reinterpret_cast<ailo_mnn_halide_type_t *>(
        new halide_type_t(::halide_type_of<void *>()));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_halide_type_t_bytes(
    const ailo_mnn_halide_type_t *self, int *out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "self is required");
    *out = static_cast<int>(
        reinterpret_cast<const halide_type_t *>(self)->bytes());
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_halide_type_t_new_default(
    ailo_mnn_halide_type_t **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    *out = reinterpret_cast<ailo_mnn_halide_type_t *>(new halide_type_t());
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_halide_type_t_new_halide_type_code_t_uint8_t_uint16_t(
    ailo_mnn_halide_type_code_t code, unsigned char bits, unsigned short lanes,
    ailo_mnn_halide_type_t **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    *out = reinterpret_cast<ailo_mnn_halide_type_t *>(new halide_type_t(
        static_cast<halide_type_code_t>(code), static_cast<uint8_t>(bits),
        static_cast<uint16_t>(lanes)));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_halide_type_t_not_equal(
    const ailo_mnn_halide_type_t *self, const ailo_mnn_halide_type_t *other,
    ailo_bool *out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "self is required");
    require(other, "other is required");
    *out = static_cast<ailo_bool>(
        reinterpret_cast<const halide_type_t *>(self)->operator!=(
            *reinterpret_cast<const halide_type_t *>(other)));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_halide_type_t_equal(
    const ailo_mnn_halide_type_t *self, const ailo_mnn_halide_type_t *other,
    ailo_bool *out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "self is required");
    require(other, "other is required");
    *out = static_cast<ailo_bool>(
        reinterpret_cast<const halide_type_t *>(self)->operator==(
            *reinterpret_cast<const halide_type_t *>(other)));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_backend_config_flags_get(
    const ailo_mnn_backend_config *self, size_t *out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "A record is required");
    *out = static_cast<size_t>(
        reinterpret_cast<const MNN::BackendConfig *>(self)->flags);
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_backend_config_flags_set(
    ailo_mnn_backend_config *self, size_t value, ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(self, "A record is required");
    reinterpret_cast<MNN::BackendConfig *>(self)->flags =
        static_cast<size_t>(value);
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_backend_config_memory_get(
    const ailo_mnn_backend_config *self,
    ailo_mnn_backend_config_memory_mode *out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "A record is required");
    *out = static_cast<ailo_mnn_backend_config_memory_mode>(
        reinterpret_cast<const MNN::BackendConfig *>(self)->memory);
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_backend_config_memory_set(
    ailo_mnn_backend_config *self, ailo_mnn_backend_config_memory_mode value,
    ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(self, "A record is required");
    reinterpret_cast<MNN::BackendConfig *>(self)->memory =
        static_cast<MNN::BackendConfig::MemoryMode>(value);
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_backend_config_power_get(
    const ailo_mnn_backend_config *self,
    ailo_mnn_backend_config_power_mode *out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "A record is required");
    *out = static_cast<ailo_mnn_backend_config_power_mode>(
        reinterpret_cast<const MNN::BackendConfig *>(self)->power);
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_backend_config_power_set(
    ailo_mnn_backend_config *self, ailo_mnn_backend_config_power_mode value,
    ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(self, "A record is required");
    reinterpret_cast<MNN::BackendConfig *>(self)->power =
        static_cast<MNN::BackendConfig::PowerMode>(value);
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_backend_config_precision_get(
    const ailo_mnn_backend_config *self,
    ailo_mnn_backend_config_precision_mode *out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "A record is required");
    *out = static_cast<ailo_mnn_backend_config_precision_mode>(
        reinterpret_cast<const MNN::BackendConfig *>(self)->precision);
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_backend_config_precision_set(
    ailo_mnn_backend_config *self, ailo_mnn_backend_config_precision_mode value,
    ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(self, "A record is required");
    reinterpret_cast<MNN::BackendConfig *>(self)->precision =
        static_cast<MNN::BackendConfig::PrecisionMode>(value);
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_backend_config_shared_context_get(
    const ailo_mnn_backend_config *self, void **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "A record is required");
    *out = reinterpret_cast<void *>(
        reinterpret_cast<const MNN::BackendConfig *>(self)->sharedContext);
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_backend_config_shared_context_set(
    ailo_mnn_backend_config *self, void *value, ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(self, "A record is required");
    reinterpret_cast<MNN::BackendConfig *>(self)->sharedContext =
        reinterpret_cast<void *>(value);
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_cv_image_process_config_dest_format_get(
    const ailo_mnn_cv_image_process_config *self, ailo_mnn_cv_image_format *out,
    ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "A record is required");
    *out = static_cast<ailo_mnn_cv_image_format>(
        reinterpret_cast<const MNN::CV::ImageProcess::Config *>(self)
            ->destFormat);
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_cv_image_process_config_dest_format_set(
    ailo_mnn_cv_image_process_config *self, ailo_mnn_cv_image_format value,
    ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(self, "A record is required");
    reinterpret_cast<MNN::CV::ImageProcess::Config *>(self)->destFormat =
        static_cast<MNN::CV::ImageFormat>(value);
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_cv_image_process_config_filter_type_get(
    const ailo_mnn_cv_image_process_config *self, ailo_mnn_cv_filter *out,
    ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "A record is required");
    *out = static_cast<ailo_mnn_cv_filter>(
        reinterpret_cast<const MNN::CV::ImageProcess::Config *>(self)
            ->filterType);
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_cv_image_process_config_filter_type_set(
    ailo_mnn_cv_image_process_config *self, ailo_mnn_cv_filter value,
    ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(self, "A record is required");
    reinterpret_cast<MNN::CV::ImageProcess::Config *>(self)->filterType =
        static_cast<MNN::CV::Filter>(value);
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_cv_image_process_config_mean_get(
    const ailo_mnn_cv_image_process_config *self, size_t index, float *out,
    ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "A record is required");
    require(index < 4, "Array index is out of range", AILO_OUT_OF_RANGE);
    *out = static_cast<float>(
        reinterpret_cast<const MNN::CV::ImageProcess::Config *>(self)
            ->mean[index]);
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_cv_image_process_config_mean_set(
    ailo_mnn_cv_image_process_config *self, size_t index, float value,
    ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(self, "A record is required");
    require(index < 4, "Array index is out of range", AILO_OUT_OF_RANGE);
    reinterpret_cast<MNN::CV::ImageProcess::Config *>(self)->mean[index] =
        static_cast<float>(value);
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_cv_image_process_config_normal_get(
    const ailo_mnn_cv_image_process_config *self, size_t index, float *out,
    ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "A record is required");
    require(index < 4, "Array index is out of range", AILO_OUT_OF_RANGE);
    *out = static_cast<float>(
        reinterpret_cast<const MNN::CV::ImageProcess::Config *>(self)
            ->normal[index]);
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_cv_image_process_config_normal_set(
    ailo_mnn_cv_image_process_config *self, size_t index, float value,
    ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(self, "A record is required");
    require(index < 4, "Array index is out of range", AILO_OUT_OF_RANGE);
    reinterpret_cast<MNN::CV::ImageProcess::Config *>(self)->normal[index] =
        static_cast<float>(value);
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_cv_image_process_config_source_format_get(
    const ailo_mnn_cv_image_process_config *self, ailo_mnn_cv_image_format *out,
    ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "A record is required");
    *out = static_cast<ailo_mnn_cv_image_format>(
        reinterpret_cast<const MNN::CV::ImageProcess::Config *>(self)
            ->sourceFormat);
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_cv_image_process_config_source_format_set(
    ailo_mnn_cv_image_process_config *self, ailo_mnn_cv_image_format value,
    ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(self, "A record is required");
    reinterpret_cast<MNN::CV::ImageProcess::Config *>(self)->sourceFormat =
        static_cast<MNN::CV::ImageFormat>(value);
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_cv_image_process_config_wrap_get(
    const ailo_mnn_cv_image_process_config *self, ailo_mnn_cv_wrap *out,
    ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "A record is required");
    *out = static_cast<ailo_mnn_cv_wrap>(
        reinterpret_cast<const MNN::CV::ImageProcess::Config *>(self)->wrap);
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_cv_image_process_config_wrap_set(
    ailo_mnn_cv_image_process_config *self, ailo_mnn_cv_wrap value,
    ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(self, "A record is required");
    reinterpret_cast<MNN::CV::ImageProcess::Config *>(self)->wrap =
        static_cast<MNN::CV::Wrap>(value);
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_cv_matrix_k_a_scale_x_get(int *out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    *out = static_cast<int>(::MNN::CV::Matrix::kAScaleX);
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_cv_matrix_k_a_scale_y_get(int *out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    *out = static_cast<int>(::MNN::CV::Matrix::kAScaleY);
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_cv_matrix_k_a_skew_x_get(int *out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    *out = static_cast<int>(::MNN::CV::Matrix::kASkewX);
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_cv_matrix_k_a_skew_y_get(int *out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    *out = static_cast<int>(::MNN::CV::Matrix::kASkewY);
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_cv_matrix_k_a_trans_x_get(int *out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    *out = static_cast<int>(::MNN::CV::Matrix::kATransX);
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_cv_matrix_k_a_trans_y_get(int *out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    *out = static_cast<int>(::MNN::CV::Matrix::kATransY);
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_cv_matrix_k_m_persp0_get(int *out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    *out = static_cast<int>(::MNN::CV::Matrix::kMPersp0);
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_cv_matrix_k_m_persp1_get(int *out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    *out = static_cast<int>(::MNN::CV::Matrix::kMPersp1);
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_cv_matrix_k_m_persp2_get(int *out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    *out = static_cast<int>(::MNN::CV::Matrix::kMPersp2);
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_cv_matrix_k_m_scale_x_get(int *out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    *out = static_cast<int>(::MNN::CV::Matrix::kMScaleX);
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_cv_matrix_k_m_scale_y_get(int *out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    *out = static_cast<int>(::MNN::CV::Matrix::kMScaleY);
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_cv_matrix_k_m_skew_x_get(int *out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    *out = static_cast<int>(::MNN::CV::Matrix::kMSkewX);
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_cv_matrix_k_m_skew_y_get(int *out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    *out = static_cast<int>(::MNN::CV::Matrix::kMSkewY);
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_cv_matrix_k_m_trans_x_get(int *out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    *out = static_cast<int>(::MNN::CV::Matrix::kMTransX);
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_cv_matrix_k_m_trans_y_get(int *out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    *out = static_cast<int>(::MNN::CV::Matrix::kMTransY);
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_cv_point_f_x_get(
    const ailo_mnn_cv_point *self, float *out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "A record is required");
    *out =
        static_cast<float>(reinterpret_cast<const MNN::CV::Point *>(self)->fX);
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_cv_point_f_x_set(ailo_mnn_cv_point *self,
                                                      float value,
                                                      ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(self, "A record is required");
    reinterpret_cast<MNN::CV::Point *>(self)->fX = static_cast<float>(value);
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_cv_point_f_y_get(
    const ailo_mnn_cv_point *self, float *out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "A record is required");
    *out =
        static_cast<float>(reinterpret_cast<const MNN::CV::Point *>(self)->fY);
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_cv_point_f_y_set(ailo_mnn_cv_point *self,
                                                      float value,
                                                      ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(self, "A record is required");
    reinterpret_cast<MNN::CV::Point *>(self)->fY = static_cast<float>(value);
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_cv_rect_f_bottom_get(
    const ailo_mnn_cv_rect *self, float *out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "A record is required");
    *out = static_cast<float>(
        reinterpret_cast<const MNN::CV::Rect *>(self)->fBottom);
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_cv_rect_f_bottom_set(
    ailo_mnn_cv_rect *self, float value, ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(self, "A record is required");
    reinterpret_cast<MNN::CV::Rect *>(self)->fBottom =
        static_cast<float>(value);
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_cv_rect_f_left_get(
    const ailo_mnn_cv_rect *self, float *out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "A record is required");
    *out = static_cast<float>(
        reinterpret_cast<const MNN::CV::Rect *>(self)->fLeft);
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_cv_rect_f_left_set(ailo_mnn_cv_rect *self,
                                                        float value,
                                                        ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(self, "A record is required");
    reinterpret_cast<MNN::CV::Rect *>(self)->fLeft = static_cast<float>(value);
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_cv_rect_f_right_get(
    const ailo_mnn_cv_rect *self, float *out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "A record is required");
    *out = static_cast<float>(
        reinterpret_cast<const MNN::CV::Rect *>(self)->fRight);
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_cv_rect_f_right_set(ailo_mnn_cv_rect *self,
                                                         float value,
                                                         ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(self, "A record is required");
    reinterpret_cast<MNN::CV::Rect *>(self)->fRight = static_cast<float>(value);
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_cv_rect_f_top_get(
    const ailo_mnn_cv_rect *self, float *out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "A record is required");
    *out =
        static_cast<float>(reinterpret_cast<const MNN::CV::Rect *>(self)->fTop);
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_cv_rect_f_top_set(ailo_mnn_cv_rect *self,
                                                       float value,
                                                       ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(self, "A record is required");
    reinterpret_cast<MNN::CV::Rect *>(self)->fTop = static_cast<float>(value);
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_express_executor_requirement_content_need_content_get(
    const ailo_mnn_express_executor_requirement *self,
    const ailo_mnn_vector_ailo_bool **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "A record is required");
    *out = reinterpret_cast<const ailo_mnn_vector_ailo_bool *>(
        &(reinterpret_cast<const MNN::Express::Executor::Requirement *>(self)
              ->contentNeedContent));
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_express_executor_requirement_content_need_content_set(
    ailo_mnn_express_executor_requirement *self,
    const ailo_mnn_vector_ailo_bool *value, ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(self, "A record is required");
    require(value, "value is required");
    reinterpret_cast<MNN::Express::Executor::Requirement *>(self)
        ->contentNeedContent =
        *reinterpret_cast<const std::vector<bool> *>(value);
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_express_executor_requirement_shape_need_content_get(
    const ailo_mnn_express_executor_requirement *self,
    const ailo_mnn_vector_ailo_bool **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "A record is required");
    *out = reinterpret_cast<const ailo_mnn_vector_ailo_bool *>(
        &(reinterpret_cast<const MNN::Express::Executor::Requirement *>(self)
              ->shapeNeedContent));
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_express_executor_requirement_shape_need_content_set(
    ailo_mnn_express_executor_requirement *self,
    const ailo_mnn_vector_ailo_bool *value, ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(self, "A record is required");
    require(value, "value is required");
    reinterpret_cast<MNN::Express::Executor::Requirement *>(self)
        ->shapeNeedContent =
        *reinterpret_cast<const std::vector<bool> *>(value);
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_executor_lazy_eval_get(
    const ailo_mnn_express_executor *self, ailo_bool *out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "A record is required");
    *out = static_cast<ailo_bool>(
        reinterpret_cast<const MNN::Express::Executor *>(self)->lazyEval);
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_executor_lazy_eval_set(
    ailo_mnn_express_executor *self, ailo_bool value, ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(self, "A record is required");
    reinterpret_cast<MNN::Express::Executor *>(self)->lazyEval =
        static_cast<bool>(value);
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_module_backend_info_config_get(
    const ailo_mnn_express_module_backend_info *self,
    ailo_mnn_backend_config **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "A record is required");
    *out = reinterpret_cast<ailo_mnn_backend_config *>(
        reinterpret_cast<const MNN::Express::Module::BackendInfo *>(self)
            ->config);
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_module_backend_info_config_set(
    ailo_mnn_express_module_backend_info *self, ailo_mnn_backend_config *value,
    ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(self, "A record is required");
    reinterpret_cast<MNN::Express::Module::BackendInfo *>(self)->config =
        reinterpret_cast<MNN::BackendConfig *>(value);
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_module_backend_info_type_get(
    const ailo_mnn_express_module_backend_info *self,
    ailo_mnn_mnn_forward_type *out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "A record is required");
    *out = static_cast<ailo_mnn_mnn_forward_type>(
        reinterpret_cast<const MNN::Express::Module::BackendInfo *>(self)
            ->type);
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_module_backend_info_type_set(
    ailo_mnn_express_module_backend_info *self, ailo_mnn_mnn_forward_type value,
    ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(self, "A record is required");
    reinterpret_cast<MNN::Express::Module::BackendInfo *>(self)->type =
        static_cast<MNNForwardType>(value);
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_express_module_clone_context_p_runtime_manager_get(
    const ailo_mnn_express_module_clone_context *self,
    const ailo_mnn_shared_ptr_express_executor_runtime_manager **out,
    ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "A record is required");
    *out = reinterpret_cast<
        const ailo_mnn_shared_ptr_express_executor_runtime_manager *>(
        &(reinterpret_cast<const MNN::Express::Module::CloneContext *>(self)
              ->pRuntimeManager));
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_express_module_clone_context_p_runtime_manager_set(
    ailo_mnn_express_module_clone_context *self,
    const ailo_mnn_shared_ptr_express_executor_runtime_manager *value,
    ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(self, "A record is required");
    require(value, "value is required");
    reinterpret_cast<MNN::Express::Module::CloneContext *>(self)
        ->pRuntimeManager = *reinterpret_cast<
        const std::shared_ptr<MNN::Express::Executor::RuntimeManager> *>(value);
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_module_config_backend_get(
    const ailo_mnn_express_module_config *self,
    ailo_mnn_express_module_backend_info **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "A record is required");
    *out = reinterpret_cast<ailo_mnn_express_module_backend_info *>(
        reinterpret_cast<const MNN::Express::Module::Config *>(self)->backend);
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_module_config_backend_set(
    ailo_mnn_express_module_config *self,
    ailo_mnn_express_module_backend_info *value, ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(self, "A record is required");
    reinterpret_cast<MNN::Express::Module::Config *>(self)->backend =
        reinterpret_cast<MNN::Express::Module::BackendInfo *>(value);
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_module_config_base_get(
    const ailo_mnn_express_module_config *self,
    const ailo_mnn_express_module **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "A record is required");
    *out = reinterpret_cast<const ailo_mnn_express_module *>(
        reinterpret_cast<const MNN::Express::Module::Config *>(self)->base);
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_module_config_base_set(
    ailo_mnn_express_module_config *self, const ailo_mnn_express_module *value,
    ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(self, "A record is required");
    reinterpret_cast<MNN::Express::Module::Config *>(self)->base =
        reinterpret_cast<const MNN::Express::Module *>(value);
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_module_config_dynamic_get(
    const ailo_mnn_express_module_config *self, ailo_bool *out,
    ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "A record is required");
    *out = static_cast<ailo_bool>(
        reinterpret_cast<const MNN::Express::Module::Config *>(self)->dynamic);
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_module_config_dynamic_set(
    ailo_mnn_express_module_config *self, ailo_bool value, ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(self, "A record is required");
    reinterpret_cast<MNN::Express::Module::Config *>(self)->dynamic =
        static_cast<bool>(value);
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_module_config_rearrange_get(
    const ailo_mnn_express_module_config *self, ailo_bool *out,
    ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "A record is required");
    *out = static_cast<ailo_bool>(
        reinterpret_cast<const MNN::Express::Module::Config *>(self)
            ->rearrange);
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_module_config_rearrange_set(
    ailo_mnn_express_module_config *self, ailo_bool value, ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(self, "A record is required");
    reinterpret_cast<MNN::Express::Module::Config *>(self)->rearrange =
        static_cast<bool>(value);
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_module_config_shape_mutable_get(
    const ailo_mnn_express_module_config *self, ailo_bool *out,
    ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "A record is required");
    *out = static_cast<ailo_bool>(
        reinterpret_cast<const MNN::Express::Module::Config *>(self)
            ->shapeMutable);
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_module_config_shape_mutable_set(
    ailo_mnn_express_module_config *self, ailo_bool value, ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(self, "A record is required");
    reinterpret_cast<MNN::Express::Module::Config *>(self)->shapeMutable =
        static_cast<bool>(value);
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_module_info_biz_code_get(
    const ailo_mnn_express_module_info *self, const ailo_mnn_string **out,
    ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "A record is required");
    *out = reinterpret_cast<const ailo_mnn_string *>(
        &(reinterpret_cast<const MNN::Express::Module::Info *>(self)->bizCode));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_module_info_biz_code_set(
    ailo_mnn_express_module_info *self, const ailo_mnn_string *value,
    ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(self, "A record is required");
    require(value, "value is required");
    reinterpret_cast<MNN::Express::Module::Info *>(self)->bizCode =
        *reinterpret_cast<const std::string *>(value);
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_module_info_default_format_get(
    const ailo_mnn_express_module_info *self,
    ailo_mnn_express_dimensionformat *out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "A record is required");
    *out = static_cast<ailo_mnn_express_dimensionformat>(
        reinterpret_cast<const MNN::Express::Module::Info *>(self)
            ->defaultFormat);
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_module_info_default_format_set(
    ailo_mnn_express_module_info *self, ailo_mnn_express_dimensionformat value,
    ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(self, "A record is required");
    reinterpret_cast<MNN::Express::Module::Info *>(self)->defaultFormat =
        static_cast<MNN::Express::Dimensionformat>(value);
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_module_info_input_names_get(
    const ailo_mnn_express_module_info *self,
    const ailo_mnn_vector_string **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "A record is required");
    *out = reinterpret_cast<const ailo_mnn_vector_string *>(
        &(reinterpret_cast<const MNN::Express::Module::Info *>(self)
              ->inputNames));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_module_info_input_names_set(
    ailo_mnn_express_module_info *self, const ailo_mnn_vector_string *value,
    ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(self, "A record is required");
    require(value, "value is required");
    reinterpret_cast<MNN::Express::Module::Info *>(self)->inputNames =
        *reinterpret_cast<const std::vector<std::string> *>(value);
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_module_info_inputs_get(
    const ailo_mnn_express_module_info *self,
    const ailo_mnn_vector_express_variable_info **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "A record is required");
    *out = reinterpret_cast<const ailo_mnn_vector_express_variable_info *>(
        &(reinterpret_cast<const MNN::Express::Module::Info *>(self)->inputs));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_module_info_inputs_set(
    ailo_mnn_express_module_info *self,
    const ailo_mnn_vector_express_variable_info *value, ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(self, "A record is required");
    require(value, "value is required");
    reinterpret_cast<MNN::Express::Module::Info *>(self)->inputs =
        *reinterpret_cast<const std::vector<MNN::Express::Variable::Info> *>(
            value);
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_module_info_meta_data_get(
    const ailo_mnn_express_module_info *self,
    const ailo_mnn_map_string_string **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "A record is required");
    *out = reinterpret_cast<const ailo_mnn_map_string_string *>(&(
        reinterpret_cast<const MNN::Express::Module::Info *>(self)->metaData));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_module_info_meta_data_set(
    ailo_mnn_express_module_info *self, const ailo_mnn_map_string_string *value,
    ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(self, "A record is required");
    require(value, "value is required");
    reinterpret_cast<MNN::Express::Module::Info *>(self)->metaData =
        *reinterpret_cast<const std::map<std::string, std::string> *>(value);
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_module_info_output_names_get(
    const ailo_mnn_express_module_info *self,
    const ailo_mnn_vector_string **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "A record is required");
    *out = reinterpret_cast<const ailo_mnn_vector_string *>(
        &(reinterpret_cast<const MNN::Express::Module::Info *>(self)
              ->outputNames));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_module_info_output_names_set(
    ailo_mnn_express_module_info *self, const ailo_mnn_vector_string *value,
    ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(self, "A record is required");
    require(value, "value is required");
    reinterpret_cast<MNN::Express::Module::Info *>(self)->outputNames =
        *reinterpret_cast<const std::vector<std::string> *>(value);
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_module_info_run_time_manager_get(
    const ailo_mnn_express_module_info *self,
    const ailo_mnn_shared_ptr_express_executor_runtime_manager **out,
    ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "A record is required");
    *out = reinterpret_cast<
        const ailo_mnn_shared_ptr_express_executor_runtime_manager *>(
        &(reinterpret_cast<const MNN::Express::Module::Info *>(self)
              ->runTimeManager));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_module_info_run_time_manager_set(
    ailo_mnn_express_module_info *self,
    const ailo_mnn_shared_ptr_express_executor_runtime_manager *value,
    ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(self, "A record is required");
    require(value, "value is required");
    reinterpret_cast<MNN::Express::Module::Info *>(self)->runTimeManager =
        *reinterpret_cast<
            const std::shared_ptr<MNN::Express::Executor::RuntimeManager> *>(
            value);
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_module_info_uuid_get(
    const ailo_mnn_express_module_info *self, const ailo_mnn_string **out,
    ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "A record is required");
    *out = reinterpret_cast<const ailo_mnn_string *>(
        &(reinterpret_cast<const MNN::Express::Module::Info *>(self)->uuid));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_module_info_uuid_set(
    ailo_mnn_express_module_info *self, const ailo_mnn_string *value,
    ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(self, "A record is required");
    require(value, "value is required");
    reinterpret_cast<MNN::Express::Module::Info *>(self)->uuid =
        *reinterpret_cast<const std::string *>(value);
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_module_info_version_get(
    const ailo_mnn_express_module_info *self, const ailo_mnn_string **out,
    ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "A record is required");
    *out = reinterpret_cast<const ailo_mnn_string *>(
        &(reinterpret_cast<const MNN::Express::Module::Info *>(self)->version));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_module_info_version_set(
    ailo_mnn_express_module_info *self, const ailo_mnn_string *value,
    ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(self, "A record is required");
    require(value, "value is required");
    reinterpret_cast<MNN::Express::Module::Info *>(self)->version =
        *reinterpret_cast<const std::string *>(value);
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_optimizer_config_device_get(
    const ailo_mnn_express_optimizer_config *self,
    ailo_mnn_express_optimizer_device *out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "A record is required");
    *out = static_cast<ailo_mnn_express_optimizer_device>(
        reinterpret_cast<const MNN::Express::Optimizer::Config *>(self)
            ->device);
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_optimizer_config_device_set(
    ailo_mnn_express_optimizer_config *self,
    ailo_mnn_express_optimizer_device value, ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(self, "A record is required");
    reinterpret_cast<MNN::Express::Optimizer::Config *>(self)->device =
        static_cast<MNN::Express::Optimizer::Device>(value);
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_optimizer_config_forward_type_get(
    const ailo_mnn_express_optimizer_config *self,
    ailo_mnn_mnn_forward_type *out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "A record is required");
    *out = static_cast<ailo_mnn_mnn_forward_type>(
        reinterpret_cast<const MNN::Express::Optimizer::Config *>(self)
            ->forwardType);
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_optimizer_config_forward_type_set(
    ailo_mnn_express_optimizer_config *self, ailo_mnn_mnn_forward_type value,
    ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(self, "A record is required");
    reinterpret_cast<MNN::Express::Optimizer::Config *>(self)->forwardType =
        static_cast<MNNForwardType>(value);
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_optimizer_config_num_thread_get(
    const ailo_mnn_express_optimizer_config *self, int *out,
    ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "A record is required");
    *out = static_cast<int>(
        reinterpret_cast<const MNN::Express::Optimizer::Config *>(self)
            ->numThread);
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_optimizer_config_num_thread_set(
    ailo_mnn_express_optimizer_config *self, int value, ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(self, "A record is required");
    reinterpret_cast<MNN::Express::Optimizer::Config *>(self)->numThread =
        static_cast<int>(value);
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_optimizer_cost_compute_get(
    const ailo_mnn_express_optimizer_cost *self, float *out,
    ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "A record is required");
    *out = static_cast<float>(
        reinterpret_cast<const MNN::Express::Optimizer::Cost *>(self)->compute);
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_optimizer_cost_compute_set(
    ailo_mnn_express_optimizer_cost *self, float value, ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(self, "A record is required");
    reinterpret_cast<MNN::Express::Optimizer::Cost *>(self)->compute =
        static_cast<float>(value);
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_optimizer_cost_memory_get(
    const ailo_mnn_express_optimizer_cost *self, float *out,
    ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "A record is required");
    *out = static_cast<float>(
        reinterpret_cast<const MNN::Express::Optimizer::Cost *>(self)->memory);
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_optimizer_cost_memory_set(
    ailo_mnn_express_optimizer_cost *self, float value, ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(self, "A record is required");
    reinterpret_cast<MNN::Express::Optimizer::Cost *>(self)->memory =
        static_cast<float>(value);
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_scope_scoped_content_content_get(
    const ailo_mnn_express_scope_scoped_content *self, void **out,
    ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "A record is required");
    *out = reinterpret_cast<void *>(
        reinterpret_cast<const MNN::Express::Scope<void *>::ScopedContent *>(
            self)
            ->content);
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_scope_scoped_content_content_set(
    ailo_mnn_express_scope_scoped_content *self, void *value,
    ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(self, "A record is required");
    reinterpret_cast<MNN::Express::Scope<void *>::ScopedContent *>(self)
        ->content = reinterpret_cast<void *>(value);
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_express_scope_scoped_content_scope_name_get(
    const ailo_mnn_express_scope_scoped_content *self,
    const ailo_mnn_string **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "A record is required");
    *out = reinterpret_cast<const ailo_mnn_string *>(
        &(reinterpret_cast<const MNN::Express::Scope<void *>::ScopedContent *>(
              self)
              ->scope_name));
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_express_scope_scoped_content_scope_name_set(
    ailo_mnn_express_scope_scoped_content *self, const ailo_mnn_string *value,
    ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(self, "A record is required");
    require(value, "value is required");
    reinterpret_cast<MNN::Express::Scope<void *>::ScopedContent *>(self)
        ->scope_name = *reinterpret_cast<const std::string *>(value);
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_sub_graph_inputs_get(
    const ailo_mnn_express_sub_graph *self, const ailo_mnn_vector_string **out,
    ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "A record is required");
    *out = reinterpret_cast<const ailo_mnn_vector_string *>(
        &(reinterpret_cast<const MNN::Express::SubGraph *>(self)->inputs));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_sub_graph_inputs_set(
    ailo_mnn_express_sub_graph *self, const ailo_mnn_vector_string *value,
    ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(self, "A record is required");
    require(value, "value is required");
    reinterpret_cast<MNN::Express::SubGraph *>(self)->inputs =
        *reinterpret_cast<const std::vector<std::string> *>(value);
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_sub_graph_m_get(
    const ailo_mnn_express_sub_graph *self,
    const ailo_mnn_shared_ptr_express_module **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "A record is required");
    *out = reinterpret_cast<const ailo_mnn_shared_ptr_express_module *>(
        &(reinterpret_cast<const MNN::Express::SubGraph *>(self)->m));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_sub_graph_m_set(
    ailo_mnn_express_sub_graph *self,
    const ailo_mnn_shared_ptr_express_module *value, ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(self, "A record is required");
    require(value, "value is required");
    reinterpret_cast<MNN::Express::SubGraph *>(self)->m =
        *reinterpret_cast<const std::shared_ptr<MNN::Express::Module> *>(value);
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_sub_graph_outputs_get(
    const ailo_mnn_express_sub_graph *self, const ailo_mnn_vector_string **out,
    ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "A record is required");
    *out = reinterpret_cast<const ailo_mnn_vector_string *>(
        &(reinterpret_cast<const MNN::Express::SubGraph *>(self)->outputs));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_sub_graph_outputs_set(
    ailo_mnn_express_sub_graph *self, const ailo_mnn_vector_string *value,
    ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(self, "A record is required");
    require(value, "value is required");
    reinterpret_cast<MNN::Express::SubGraph *>(self)->outputs =
        *reinterpret_cast<const std::vector<std::string> *>(value);
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_variable_info_dim_get(
    const ailo_mnn_express_variable_info *self, const ailo_mnn_vector_int **out,
    ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "A record is required");
    *out = reinterpret_cast<const ailo_mnn_vector_int *>(
        &(reinterpret_cast<const MNN::Express::Variable::Info *>(self)->dim));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_variable_info_dim_set(
    ailo_mnn_express_variable_info *self, const ailo_mnn_vector_int *value,
    ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(self, "A record is required");
    require(value, "value is required");
    reinterpret_cast<MNN::Express::Variable::Info *>(self)->dim =
        *reinterpret_cast<const std::vector<int> *>(value);
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_variable_info_order_get(
    const ailo_mnn_express_variable_info *self,
    ailo_mnn_express_dimensionformat *out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "A record is required");
    *out = static_cast<ailo_mnn_express_dimensionformat>(
        reinterpret_cast<const MNN::Express::Variable::Info *>(self)->order);
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_variable_info_order_set(
    ailo_mnn_express_variable_info *self,
    ailo_mnn_express_dimensionformat value, ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(self, "A record is required");
    reinterpret_cast<MNN::Express::Variable::Info *>(self)->order =
        static_cast<MNN::Express::Dimensionformat>(value);
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_variable_info_size_get(
    const ailo_mnn_express_variable_info *self, size_t *out,
    ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "A record is required");
    *out = static_cast<size_t>(
        reinterpret_cast<const MNN::Express::Variable::Info *>(self)->size);
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_variable_info_size_set(
    ailo_mnn_express_variable_info *self, size_t value, ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(self, "A record is required");
    reinterpret_cast<MNN::Express::Variable::Info *>(self)->size =
        static_cast<size_t>(value);
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_variable_info_type_get(
    const ailo_mnn_express_variable_info *self,
    const ailo_mnn_halide_type_t **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "A record is required");
    *out = reinterpret_cast<const ailo_mnn_halide_type_t *>(
        &(reinterpret_cast<const MNN::Express::Variable::Info *>(self)->type));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_variable_info_type_set(
    ailo_mnn_express_variable_info *self, const ailo_mnn_halide_type_t *value,
    ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(self, "A record is required");
    require(value, "value is required");
    reinterpret_cast<MNN::Express::Variable::Info *>(self)->type =
        *reinterpret_cast<const halide_type_t *>(value);
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_schedule_config_path_inputs_get(
    const ailo_mnn_schedule_config_path *self,
    const ailo_mnn_vector_string **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "A record is required");
    *out = reinterpret_cast<const ailo_mnn_vector_string *>(
        &(reinterpret_cast<const MNN::ScheduleConfig::Path *>(self)->inputs));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_schedule_config_path_inputs_set(
    ailo_mnn_schedule_config_path *self, const ailo_mnn_vector_string *value,
    ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(self, "A record is required");
    require(value, "value is required");
    reinterpret_cast<MNN::ScheduleConfig::Path *>(self)->inputs =
        *reinterpret_cast<const std::vector<std::string> *>(value);
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_schedule_config_path_mode_get(
    const ailo_mnn_schedule_config_path *self,
    ailo_mnn_schedule_config_path_mode *out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "A record is required");
    *out = static_cast<ailo_mnn_schedule_config_path_mode>(
        reinterpret_cast<const MNN::ScheduleConfig::Path *>(self)->mode);
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_schedule_config_path_mode_set(
    ailo_mnn_schedule_config_path *self,
    ailo_mnn_schedule_config_path_mode value, ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(self, "A record is required");
    reinterpret_cast<MNN::ScheduleConfig::Path *>(self)->mode =
        static_cast<MNN::ScheduleConfig::Path::Mode>(value);
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_schedule_config_path_outputs_get(
    const ailo_mnn_schedule_config_path *self,
    const ailo_mnn_vector_string **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "A record is required");
    *out = reinterpret_cast<const ailo_mnn_vector_string *>(
        &(reinterpret_cast<const MNN::ScheduleConfig::Path *>(self)->outputs));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_schedule_config_path_outputs_set(
    ailo_mnn_schedule_config_path *self, const ailo_mnn_vector_string *value,
    ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(self, "A record is required");
    require(value, "value is required");
    reinterpret_cast<MNN::ScheduleConfig::Path *>(self)->outputs =
        *reinterpret_cast<const std::vector<std::string> *>(value);
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_schedule_config_backend_config_get(
    const ailo_mnn_schedule_config *self, ailo_mnn_backend_config **out,
    ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "A record is required");
    *out = reinterpret_cast<ailo_mnn_backend_config *>(
        reinterpret_cast<const MNN::ScheduleConfig *>(self)->backendConfig);
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_schedule_config_backend_config_set(
    ailo_mnn_schedule_config *self, ailo_mnn_backend_config *value,
    ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(self, "A record is required");
    reinterpret_cast<MNN::ScheduleConfig *>(self)->backendConfig =
        reinterpret_cast<MNN::BackendConfig *>(value);
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_schedule_config_backup_type_get(
    const ailo_mnn_schedule_config *self, ailo_mnn_mnn_forward_type *out,
    ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "A record is required");
    *out = static_cast<ailo_mnn_mnn_forward_type>(
        reinterpret_cast<const MNN::ScheduleConfig *>(self)->backupType);
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_schedule_config_backup_type_set(
    ailo_mnn_schedule_config *self, ailo_mnn_mnn_forward_type value,
    ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(self, "A record is required");
    reinterpret_cast<MNN::ScheduleConfig *>(self)->backupType =
        static_cast<MNNForwardType>(value);
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_schedule_config_mode_get(
    const ailo_mnn_schedule_config *self, int *out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "A record is required");
    *out = static_cast<int>(
        reinterpret_cast<const MNN::ScheduleConfig *>(self)->mode);
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_schedule_config_mode_set(
    ailo_mnn_schedule_config *self, int value, ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(self, "A record is required");
    reinterpret_cast<MNN::ScheduleConfig *>(self)->mode =
        static_cast<int>(value);
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_schedule_config_num_thread_get(
    const ailo_mnn_schedule_config *self, int *out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "A record is required");
    *out = static_cast<int>(
        reinterpret_cast<const MNN::ScheduleConfig *>(self)->numThread);
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_schedule_config_num_thread_set(
    ailo_mnn_schedule_config *self, int value, ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(self, "A record is required");
    reinterpret_cast<MNN::ScheduleConfig *>(self)->numThread =
        static_cast<int>(value);
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_schedule_config_path_get(
    const ailo_mnn_schedule_config *self,
    const ailo_mnn_schedule_config_path **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "A record is required");
    *out = reinterpret_cast<const ailo_mnn_schedule_config_path *>(
        &(reinterpret_cast<const MNN::ScheduleConfig *>(self)->path));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_schedule_config_path_set(
    ailo_mnn_schedule_config *self, const ailo_mnn_schedule_config_path *value,
    ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(self, "A record is required");
    require(value, "value is required");
    reinterpret_cast<MNN::ScheduleConfig *>(self)->path =
        *reinterpret_cast<const MNN::ScheduleConfig::Path *>(value);
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_schedule_config_save_tensors_get(
    const ailo_mnn_schedule_config *self, const ailo_mnn_vector_string **out,
    ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "A record is required");
    *out = reinterpret_cast<const ailo_mnn_vector_string *>(
        &(reinterpret_cast<const MNN::ScheduleConfig *>(self)->saveTensors));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_schedule_config_save_tensors_set(
    ailo_mnn_schedule_config *self, const ailo_mnn_vector_string *value,
    ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(self, "A record is required");
    require(value, "value is required");
    reinterpret_cast<MNN::ScheduleConfig *>(self)->saveTensors =
        *reinterpret_cast<const std::vector<std::string> *>(value);
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_schedule_config_type_get(
    const ailo_mnn_schedule_config *self, ailo_mnn_mnn_forward_type *out,
    ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "A record is required");
    *out = static_cast<ailo_mnn_mnn_forward_type>(
        reinterpret_cast<const MNN::ScheduleConfig *>(self)->type);
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_schedule_config_type_set(
    ailo_mnn_schedule_config *self, ailo_mnn_mnn_forward_type value,
    ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(self, "A record is required");
    reinterpret_cast<MNN::ScheduleConfig *>(self)->type =
        static_cast<MNNForwardType>(value);
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_vulkan_context_i_queue_family_index_get(
    const ailo_mnn_vulkan_context *self, ailo_u32 *out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
#ifdef AILO_NATIVE_VULKAN
    require(self, "A record is required");
    *out = static_cast<ailo_u32>(
        reinterpret_cast<const MNNVulkanContext *>(self)->iQueueFamilyIndex);
#else
(void)self;
require(false, "MNN Vulkan support was not built", AILO_UNSUPPORTED);
#endif
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_vulkan_context_i_queue_family_index_set(
    ailo_mnn_vulkan_context *self, ailo_u32 value, ailo_error *error) {
  return ailo::client::boundary(error, [&] {
#ifdef AILO_NATIVE_VULKAN
    require(self, "A record is required");
    reinterpret_cast<MNNVulkanContext *>(self)->iQueueFamilyIndex =
        static_cast<uint32_t>(value);
#else
(void)self;
(void)value;
require(false, "MNN Vulkan support was not built", AILO_UNSUPPORTED);
#endif
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_vulkan_context_p_device_get(
    const ailo_mnn_vulkan_context *self, ailo_mnn_vk_device **out,
    ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
#ifdef AILO_NATIVE_VULKAN
    require(self, "A record is required");
    *out = reinterpret_cast<ailo_mnn_vk_device *>(
        reinterpret_cast<const MNNVulkanContext *>(self)->pDevice);
#else
(void)self;
require(false, "MNN Vulkan support was not built", AILO_UNSUPPORTED);
#endif
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_vulkan_context_p_device_set(
    ailo_mnn_vulkan_context *self, ailo_mnn_vk_device *value,
    ailo_error *error) {
  return ailo::client::boundary(error, [&] {
#ifdef AILO_NATIVE_VULKAN
    require(self, "A record is required");
    reinterpret_cast<MNNVulkanContext *>(self)->pDevice =
        reinterpret_cast<VkDevice_T *>(value);
#else
(void)self;
(void)value;
require(false, "MNN Vulkan support was not built", AILO_UNSUPPORTED);
#endif
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_vulkan_context_p_instance_get(
    const ailo_mnn_vulkan_context *self, ailo_mnn_vk_instance **out,
    ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
#ifdef AILO_NATIVE_VULKAN
    require(self, "A record is required");
    *out = reinterpret_cast<ailo_mnn_vk_instance *>(
        reinterpret_cast<const MNNVulkanContext *>(self)->pInstance);
#else
(void)self;
require(false, "MNN Vulkan support was not built", AILO_UNSUPPORTED);
#endif
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_vulkan_context_p_instance_set(
    ailo_mnn_vulkan_context *self, ailo_mnn_vk_instance *value,
    ailo_error *error) {
  return ailo::client::boundary(error, [&] {
#ifdef AILO_NATIVE_VULKAN
    require(self, "A record is required");
    reinterpret_cast<MNNVulkanContext *>(self)->pInstance =
        reinterpret_cast<VkInstance_T *>(value);
#else
(void)self;
(void)value;
require(false, "MNN Vulkan support was not built", AILO_UNSUPPORTED);
#endif
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_vulkan_context_p_physical_device_get(
    const ailo_mnn_vulkan_context *self, ailo_mnn_vk_physical_device **out,
    ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
#ifdef AILO_NATIVE_VULKAN
    require(self, "A record is required");
    *out = reinterpret_cast<ailo_mnn_vk_physical_device *>(
        reinterpret_cast<const MNNVulkanContext *>(self)->pPhysicalDevice);
#else
(void)self;
require(false, "MNN Vulkan support was not built", AILO_UNSUPPORTED);
#endif
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_vulkan_context_p_physical_device_set(
    ailo_mnn_vulkan_context *self, ailo_mnn_vk_physical_device *value,
    ailo_error *error) {
  return ailo::client::boundary(error, [&] {
#ifdef AILO_NATIVE_VULKAN
    require(self, "A record is required");
    reinterpret_cast<MNNVulkanContext *>(self)->pPhysicalDevice =
        reinterpret_cast<VkPhysicalDevice_T *>(value);
#else
(void)self;
(void)value;
require(false, "MNN Vulkan support was not built", AILO_UNSUPPORTED);
#endif
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_vulkan_context_p_queue_get(
    const ailo_mnn_vulkan_context *self, ailo_mnn_vk_queue **out,
    ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
#ifdef AILO_NATIVE_VULKAN
    require(self, "A record is required");
    *out = reinterpret_cast<ailo_mnn_vk_queue *>(
        reinterpret_cast<const MNNVulkanContext *>(self)->pQueue);
#else
(void)self;
require(false, "MNN Vulkan support was not built", AILO_UNSUPPORTED);
#endif
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_vulkan_context_p_queue_set(
    ailo_mnn_vulkan_context *self, ailo_mnn_vk_queue *value,
    ailo_error *error) {
  return ailo::client::boundary(error, [&] {
#ifdef AILO_NATIVE_VULKAN
    require(self, "A record is required");
    reinterpret_cast<MNNVulkanContext *>(self)->pQueue =
        reinterpret_cast<VkQueue_T *>(value);
#else
(void)self;
(void)value;
require(false, "MNN Vulkan support was not built", AILO_UNSUPPORTED);
#endif
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_vulkan_tensor_content_buffer_get(
    const ailo_mnn_vulkan_tensor_content *self, ailo_mnn_vk_buffer **out,
    ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
#ifdef AILO_NATIVE_VULKAN
    require(self, "A record is required");
    *out = reinterpret_cast<ailo_mnn_vk_buffer *>(
        reinterpret_cast<const MNNVulkanTensorContent *>(self)->buffer);
#else
(void)self;
require(false, "MNN Vulkan support was not built", AILO_UNSUPPORTED);
#endif
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_vulkan_tensor_content_buffer_set(
    ailo_mnn_vulkan_tensor_content *self, ailo_mnn_vk_buffer *value,
    ailo_error *error) {
  return ailo::client::boundary(error, [&] {
#ifdef AILO_NATIVE_VULKAN
    require(self, "A record is required");
    reinterpret_cast<MNNVulkanTensorContent *>(self)->buffer =
        reinterpret_cast<VkBuffer_T *>(value);
#else
(void)self;
(void)value;
require(false, "MNN Vulkan support was not built", AILO_UNSUPPORTED);
#endif
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_vulkan_tensor_content_mask_get(
    const ailo_mnn_vulkan_tensor_content *self, ailo_i32 *out,
    ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
#ifdef AILO_NATIVE_VULKAN
    require(self, "A record is required");
    *out = static_cast<ailo_i32>(
        reinterpret_cast<const MNNVulkanTensorContent *>(self)->mask);
#else
(void)self;
require(false, "MNN Vulkan support was not built", AILO_UNSUPPORTED);
#endif
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_vulkan_tensor_content_mask_set(
    ailo_mnn_vulkan_tensor_content *self, ailo_i32 value, ailo_error *error) {
  return ailo::client::boundary(error, [&] {
#ifdef AILO_NATIVE_VULKAN
    require(self, "A record is required");
    reinterpret_cast<MNNVulkanTensorContent *>(self)->mask =
        static_cast<int32_t>(value);
#else
(void)self;
(void)value;
require(false, "MNN Vulkan support was not built", AILO_UNSUPPORTED);
#endif
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_vulkan_tensor_content_offset_get(
    const ailo_mnn_vulkan_tensor_content *self, ailo_u64 *out,
    ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
#ifdef AILO_NATIVE_VULKAN
    require(self, "A record is required");
    *out = from_unsigned(
        reinterpret_cast<const MNNVulkanTensorContent *>(self)->offset);
#else
(void)self;
require(false, "MNN Vulkan support was not built", AILO_UNSUPPORTED);
#endif
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_vulkan_tensor_content_offset_set(
    ailo_mnn_vulkan_tensor_content *self, ailo_u64 value, ailo_error *error) {
  return ailo::client::boundary(error, [&] {
#ifdef AILO_NATIVE_VULKAN
    require(self, "A record is required");
    reinterpret_cast<MNNVulkanTensorContent *>(self)->offset = to_native(value);
#else
(void)self;
(void)value;
require(false, "MNN Vulkan support was not built", AILO_UNSUPPORTED);
#endif
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_vulkan_tensor_content_real_type_get(
    const ailo_mnn_vulkan_tensor_content *self,
    const ailo_mnn_halide_type_t **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
#ifdef AILO_NATIVE_VULKAN
    require(self, "A record is required");
    *out = reinterpret_cast<const ailo_mnn_halide_type_t *>(
        &(reinterpret_cast<const MNNVulkanTensorContent *>(self)->realType));
#else
(void)self;
require(false, "MNN Vulkan support was not built", AILO_UNSUPPORTED);
#endif
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_vulkan_tensor_content_real_type_set(
    ailo_mnn_vulkan_tensor_content *self, const ailo_mnn_halide_type_t *value,
    ailo_error *error) {
  return ailo::client::boundary(error, [&] {
#ifdef AILO_NATIVE_VULKAN
    require(self, "A record is required");
    require(value, "value is required");
    reinterpret_cast<MNNVulkanTensorContent *>(self)->realType =
        *reinterpret_cast<const halide_type_t *>(value);
#else
(void)self;
(void)value;
require(false, "MNN Vulkan support was not built", AILO_UNSUPPORTED);
#endif
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_vulkan_tensor_content_size_get(
    const ailo_mnn_vulkan_tensor_content *self, ailo_u64 *out,
    ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
#ifdef AILO_NATIVE_VULKAN
    require(self, "A record is required");
    *out = from_unsigned(
        reinterpret_cast<const MNNVulkanTensorContent *>(self)->size);
#else
(void)self;
require(false, "MNN Vulkan support was not built", AILO_UNSUPPORTED);
#endif
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_vulkan_tensor_content_size_set(
    ailo_mnn_vulkan_tensor_content *self, ailo_u64 value, ailo_error *error) {
  return ailo::client::boundary(error, [&] {
#ifdef AILO_NATIVE_VULKAN
    require(self, "A record is required");
    reinterpret_cast<MNNVulkanTensorContent *>(self)->size = to_native(value);
#else
(void)self;
(void)value;
require(false, "MNN Vulkan support was not built", AILO_UNSUPPORTED);
#endif
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_halide_buffer_t_device_get(
    const ailo_mnn_halide_buffer_t *self, ailo_u64 *out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "A record is required");
    *out =
        from_unsigned(reinterpret_cast<const halide_buffer_t *>(self)->device);
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_halide_buffer_t_device_set(
    ailo_mnn_halide_buffer_t *self, ailo_u64 value, ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(self, "A record is required");
    reinterpret_cast<halide_buffer_t *>(self)->device = to_native(value);
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_halide_buffer_t_device_interface_get(
    const ailo_mnn_halide_buffer_t *self,
    const ailo_mnn_halide_device_interface_t **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "A record is required");
    *out = reinterpret_cast<const ailo_mnn_halide_device_interface_t *>(
        reinterpret_cast<const halide_buffer_t *>(self)->device_interface);
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_halide_buffer_t_device_interface_set(
    ailo_mnn_halide_buffer_t *self,
    const ailo_mnn_halide_device_interface_t *value, ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(self, "A record is required");
    reinterpret_cast<halide_buffer_t *>(self)->device_interface =
        reinterpret_cast<const halide_device_interface_t *>(value);
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_halide_buffer_t_dim_get(
    const ailo_mnn_halide_buffer_t *self, ailo_mnn_halide_dimension_t **out,
    ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "A record is required");
    *out = reinterpret_cast<ailo_mnn_halide_dimension_t *>(
        reinterpret_cast<const halide_buffer_t *>(self)->dim);
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_halide_buffer_t_dim_set(
    ailo_mnn_halide_buffer_t *self, ailo_mnn_halide_dimension_t *value,
    ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(self, "A record is required");
    reinterpret_cast<halide_buffer_t *>(self)->dim =
        reinterpret_cast<halide_dimension_t *>(value);
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_halide_buffer_t_dimensions_get(
    const ailo_mnn_halide_buffer_t *self, ailo_i32 *out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "A record is required");
    *out = static_cast<ailo_i32>(
        reinterpret_cast<const halide_buffer_t *>(self)->dimensions);
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_halide_buffer_t_dimensions_set(
    ailo_mnn_halide_buffer_t *self, ailo_i32 value, ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(self, "A record is required");
    reinterpret_cast<halide_buffer_t *>(self)->dimensions =
        static_cast<int32_t>(value);
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_halide_buffer_t_flags_get(
    const ailo_mnn_halide_buffer_t *self, ailo_u64 *out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "A record is required");
    *out =
        from_unsigned(reinterpret_cast<const halide_buffer_t *>(self)->flags);
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_halide_buffer_t_flags_set(
    ailo_mnn_halide_buffer_t *self, ailo_u64 value, ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(self, "A record is required");
    reinterpret_cast<halide_buffer_t *>(self)->flags = to_native(value);
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_halide_buffer_t_host_get(const ailo_mnn_halide_buffer_t *self,
                                  unsigned char **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "A record is required");
    *out = reinterpret_cast<unsigned char *>(
        reinterpret_cast<const halide_buffer_t *>(self)->host);
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_halide_buffer_t_host_set(
    ailo_mnn_halide_buffer_t *self, unsigned char *value, ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(self, "A record is required");
    reinterpret_cast<halide_buffer_t *>(self)->host =
        reinterpret_cast<uint8_t *>(value);
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_halide_buffer_t_padding_get(
    const ailo_mnn_halide_buffer_t *self, void **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "A record is required");
    *out = reinterpret_cast<void *>(
        reinterpret_cast<const halide_buffer_t *>(self)->padding);
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_halide_buffer_t_padding_set(
    ailo_mnn_halide_buffer_t *self, void *value, ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(self, "A record is required");
    reinterpret_cast<halide_buffer_t *>(self)->padding =
        reinterpret_cast<void *>(value);
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_halide_buffer_t_type_get(
    const ailo_mnn_halide_buffer_t *self, const ailo_mnn_halide_type_t **out,
    ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "A record is required");
    *out = reinterpret_cast<const ailo_mnn_halide_type_t *>(
        &(reinterpret_cast<const halide_buffer_t *>(self)->type));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_halide_buffer_t_type_set(
    ailo_mnn_halide_buffer_t *self, const ailo_mnn_halide_type_t *value,
    ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(self, "A record is required");
    require(value, "value is required");
    reinterpret_cast<halide_buffer_t *>(self)->type =
        *reinterpret_cast<const halide_type_t *>(value);
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_halide_device_interface_t_buffer_copy_callback_new(
    ailo_mnn_halide_device_interface_t_buffer_copy_fn function, void *user,
    ailo_mnn_halide_device_interface_t_buffer_copy_callback **out,
    ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(function, "A callback procedure is required");
    *out = reinterpret_cast<
        ailo_mnn_halide_device_interface_t_buffer_copy_callback *>(
        new ailo_mnn_halide_device_interface_t_buffer_copy_callback_bridge(
            function, user));
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_halide_device_interface_t_buffer_copy_callback_free(
    ailo_mnn_halide_device_interface_t_buffer_copy_callback *self,
    ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    delete reinterpret_cast<
        ailo_mnn_halide_device_interface_t_buffer_copy_callback_bridge *>(self);
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_halide_device_interface_t_buffer_copy_callback_error(
    const ailo_mnn_halide_device_interface_t_buffer_copy_callback *self,
    ailo_status *out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "A callback is required");
    *out =
        reinterpret_cast<
            const ailo_mnn_halide_device_interface_t_buffer_copy_callback_bridge
                *>(self)
            ->core.error.load();
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_halide_device_interface_t_buffer_copy_get(
    const ailo_mnn_halide_device_interface_t *self,
    ailo_mnn_halide_device_interface_t_buffer_copy_callback **out,
    ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "A device interface is required");
    auto function =
        reinterpret_cast<const halide_device_interface_t *>(self)->buffer_copy;
    if (function)
      *out = reinterpret_cast<
          ailo_mnn_halide_device_interface_t_buffer_copy_callback *>(
          new ailo_mnn_halide_device_interface_t_buffer_copy_callback_bridge(
              function));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_halide_device_interface_t_buffer_copy_set(
    ailo_mnn_halide_device_interface_t *self,
    ailo_mnn_halide_device_interface_t_buffer_copy_callback *value,
    ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(self, "A device interface is required");
    reinterpret_cast<halide_device_interface_t *>(self)->buffer_copy =
        value
            ? reinterpret_cast<
                  ailo_mnn_halide_device_interface_t_buffer_copy_callback_bridge
                      *>(value)
                  ->procedure
            : nullptr;
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_halide_device_interface_t_buffer_copy_callback_call(
    ailo_mnn_halide_device_interface_t_buffer_copy_callback *self, void *arg1,
    ailo_mnn_halide_buffer_t *arg2,
    const ailo_mnn_halide_device_interface_t *arg3,
    ailo_mnn_halide_buffer_t *arg4, int *out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "A callback is required");
    *out = static_cast<int>(
        reinterpret_cast<
            ailo_mnn_halide_device_interface_t_buffer_copy_callback_bridge *>(
            self)
            ->procedure(
                reinterpret_cast<void *>(arg1),
                reinterpret_cast<halide_buffer_t *>(arg2),
                reinterpret_cast<const halide_device_interface_t *>(arg3),
                reinterpret_cast<halide_buffer_t *>(arg4)));
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_halide_device_interface_t_copy_to_device_callback_new(
    ailo_mnn_halide_device_interface_t_copy_to_device_fn function, void *user,
    ailo_mnn_halide_device_interface_t_copy_to_device_callback **out,
    ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(function, "A callback procedure is required");
    *out = reinterpret_cast<
        ailo_mnn_halide_device_interface_t_copy_to_device_callback *>(
        new ailo_mnn_halide_device_interface_t_copy_to_device_callback_bridge(
            function, user));
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_halide_device_interface_t_copy_to_device_callback_free(
    ailo_mnn_halide_device_interface_t_copy_to_device_callback *self,
    ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    delete reinterpret_cast<
        ailo_mnn_halide_device_interface_t_copy_to_device_callback_bridge *>(
        self);
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_halide_device_interface_t_copy_to_device_callback_error(
    const ailo_mnn_halide_device_interface_t_copy_to_device_callback *self,
    ailo_status *out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "A callback is required");
    *out =
        reinterpret_cast<
            const ailo_mnn_halide_device_interface_t_copy_to_device_callback_bridge
                *>(self)
            ->core.error.load();
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_halide_device_interface_t_copy_to_device_get(
    const ailo_mnn_halide_device_interface_t *self,
    ailo_mnn_halide_device_interface_t_copy_to_device_callback **out,
    ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "A device interface is required");
    auto function = reinterpret_cast<const halide_device_interface_t *>(self)
                        ->copy_to_device;
    if (function)
      *out = reinterpret_cast<
          ailo_mnn_halide_device_interface_t_copy_to_device_callback *>(
          new ailo_mnn_halide_device_interface_t_copy_to_device_callback_bridge(
              function));
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_halide_device_interface_t_copy_to_device_set(
    ailo_mnn_halide_device_interface_t *self,
    ailo_mnn_halide_device_interface_t_copy_to_device_callback *value,
    ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(self, "A device interface is required");
    reinterpret_cast<halide_device_interface_t *>(self)->copy_to_device =
        value
            ? reinterpret_cast<
                  ailo_mnn_halide_device_interface_t_copy_to_device_callback_bridge
                      *>(value)
                  ->procedure
            : nullptr;
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_halide_device_interface_t_copy_to_device_callback_call(
    ailo_mnn_halide_device_interface_t_copy_to_device_callback *self,
    void *arg1, ailo_mnn_halide_buffer_t *arg2,
    const ailo_mnn_halide_device_interface_t *arg3, int *out,
    ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "A callback is required");
    *out = static_cast<int>(
        reinterpret_cast<
            ailo_mnn_halide_device_interface_t_copy_to_device_callback_bridge
                *>(self)
            ->procedure(
                reinterpret_cast<void *>(arg1),
                reinterpret_cast<halide_buffer_t *>(arg2),
                reinterpret_cast<const halide_device_interface_t *>(arg3)));
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_halide_device_interface_t_copy_to_host_callback_new(
    ailo_mnn_halide_device_interface_t_copy_to_host_fn function, void *user,
    ailo_mnn_halide_device_interface_t_copy_to_host_callback **out,
    ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(function, "A callback procedure is required");
    *out = reinterpret_cast<
        ailo_mnn_halide_device_interface_t_copy_to_host_callback *>(
        new ailo_mnn_halide_device_interface_t_copy_to_host_callback_bridge(
            function, user));
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_halide_device_interface_t_copy_to_host_callback_free(
    ailo_mnn_halide_device_interface_t_copy_to_host_callback *self,
    ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    delete reinterpret_cast<
        ailo_mnn_halide_device_interface_t_copy_to_host_callback_bridge *>(
        self);
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_halide_device_interface_t_copy_to_host_callback_error(
    const ailo_mnn_halide_device_interface_t_copy_to_host_callback *self,
    ailo_status *out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "A callback is required");
    *out =
        reinterpret_cast<
            const ailo_mnn_halide_device_interface_t_copy_to_host_callback_bridge
                *>(self)
            ->core.error.load();
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_halide_device_interface_t_copy_to_host_get(
    const ailo_mnn_halide_device_interface_t *self,
    ailo_mnn_halide_device_interface_t_copy_to_host_callback **out,
    ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "A device interface is required");
    auto function =
        reinterpret_cast<const halide_device_interface_t *>(self)->copy_to_host;
    if (function)
      *out = reinterpret_cast<
          ailo_mnn_halide_device_interface_t_copy_to_host_callback *>(
          new ailo_mnn_halide_device_interface_t_copy_to_host_callback_bridge(
              function));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_halide_device_interface_t_copy_to_host_set(
    ailo_mnn_halide_device_interface_t *self,
    ailo_mnn_halide_device_interface_t_copy_to_host_callback *value,
    ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(self, "A device interface is required");
    reinterpret_cast<halide_device_interface_t *>(self)->copy_to_host =
        value
            ? reinterpret_cast<
                  ailo_mnn_halide_device_interface_t_copy_to_host_callback_bridge
                      *>(value)
                  ->procedure
            : nullptr;
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_halide_device_interface_t_copy_to_host_callback_call(
    ailo_mnn_halide_device_interface_t_copy_to_host_callback *self, void *arg1,
    ailo_mnn_halide_buffer_t *arg2, int *out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "A callback is required");
    *out = static_cast<int>(
        reinterpret_cast<
            ailo_mnn_halide_device_interface_t_copy_to_host_callback_bridge *>(
            self)
            ->procedure(reinterpret_cast<void *>(arg1),
                        reinterpret_cast<halide_buffer_t *>(arg2)));
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_halide_device_interface_t_detach_native_callback_new(
    ailo_mnn_halide_device_interface_t_detach_native_fn function, void *user,
    ailo_mnn_halide_device_interface_t_detach_native_callback **out,
    ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(function, "A callback procedure is required");
    *out = reinterpret_cast<
        ailo_mnn_halide_device_interface_t_detach_native_callback *>(
        new ailo_mnn_halide_device_interface_t_detach_native_callback_bridge(
            function, user));
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_halide_device_interface_t_detach_native_callback_free(
    ailo_mnn_halide_device_interface_t_detach_native_callback *self,
    ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    delete reinterpret_cast<
        ailo_mnn_halide_device_interface_t_detach_native_callback_bridge *>(
        self);
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_halide_device_interface_t_detach_native_callback_error(
    const ailo_mnn_halide_device_interface_t_detach_native_callback *self,
    ailo_status *out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "A callback is required");
    *out =
        reinterpret_cast<
            const ailo_mnn_halide_device_interface_t_detach_native_callback_bridge
                *>(self)
            ->core.error.load();
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_halide_device_interface_t_detach_native_get(
    const ailo_mnn_halide_device_interface_t *self,
    ailo_mnn_halide_device_interface_t_detach_native_callback **out,
    ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "A device interface is required");
    auto function = reinterpret_cast<const halide_device_interface_t *>(self)
                        ->detach_native;
    if (function)
      *out = reinterpret_cast<
          ailo_mnn_halide_device_interface_t_detach_native_callback *>(
          new ailo_mnn_halide_device_interface_t_detach_native_callback_bridge(
              function));
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_halide_device_interface_t_detach_native_set(
    ailo_mnn_halide_device_interface_t *self,
    ailo_mnn_halide_device_interface_t_detach_native_callback *value,
    ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(self, "A device interface is required");
    reinterpret_cast<halide_device_interface_t *>(self)->detach_native =
        value
            ? reinterpret_cast<
                  ailo_mnn_halide_device_interface_t_detach_native_callback_bridge
                      *>(value)
                  ->procedure
            : nullptr;
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_halide_device_interface_t_detach_native_callback_call(
    ailo_mnn_halide_device_interface_t_detach_native_callback *self, void *arg1,
    ailo_mnn_halide_buffer_t *arg2, int *out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "A callback is required");
    *out = static_cast<int>(
        reinterpret_cast<
            ailo_mnn_halide_device_interface_t_detach_native_callback_bridge *>(
            self)
            ->procedure(reinterpret_cast<void *>(arg1),
                        reinterpret_cast<halide_buffer_t *>(arg2)));
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_halide_device_interface_t_device_and_host_free_callback_new(
    ailo_mnn_halide_device_interface_t_device_and_host_free_fn function,
    void *user,
    ailo_mnn_halide_device_interface_t_device_and_host_free_callback **out,
    ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(function, "A callback procedure is required");
    *out = reinterpret_cast<
        ailo_mnn_halide_device_interface_t_device_and_host_free_callback *>(
        new ailo_mnn_halide_device_interface_t_device_and_host_free_callback_bridge(
            function, user));
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_halide_device_interface_t_device_and_host_free_callback_free(
    ailo_mnn_halide_device_interface_t_device_and_host_free_callback *self,
    ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    delete reinterpret_cast<
        ailo_mnn_halide_device_interface_t_device_and_host_free_callback_bridge
            *>(self);
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_halide_device_interface_t_device_and_host_free_callback_error(
    const ailo_mnn_halide_device_interface_t_device_and_host_free_callback
        *self,
    ailo_status *out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "A callback is required");
    *out =
        reinterpret_cast<
            const ailo_mnn_halide_device_interface_t_device_and_host_free_callback_bridge
                *>(self)
            ->core.error.load();
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_halide_device_interface_t_device_and_host_free_get(
    const ailo_mnn_halide_device_interface_t *self,
    ailo_mnn_halide_device_interface_t_device_and_host_free_callback **out,
    ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "A device interface is required");
    auto function = reinterpret_cast<const halide_device_interface_t *>(self)
                        ->device_and_host_free;
    if (function)
      *out = reinterpret_cast<
          ailo_mnn_halide_device_interface_t_device_and_host_free_callback *>(
          new ailo_mnn_halide_device_interface_t_device_and_host_free_callback_bridge(
              function));
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_halide_device_interface_t_device_and_host_free_set(
    ailo_mnn_halide_device_interface_t *self,
    ailo_mnn_halide_device_interface_t_device_and_host_free_callback *value,
    ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(self, "A device interface is required");
    reinterpret_cast<halide_device_interface_t *>(self)->device_and_host_free =
        value
            ? reinterpret_cast<
                  ailo_mnn_halide_device_interface_t_device_and_host_free_callback_bridge
                      *>(value)
                  ->procedure
            : nullptr;
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_halide_device_interface_t_device_and_host_free_callback_call(
    ailo_mnn_halide_device_interface_t_device_and_host_free_callback *self,
    void *arg1, ailo_mnn_halide_buffer_t *arg2, int *out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "A callback is required");
    *out = static_cast<int>(
        reinterpret_cast<
            ailo_mnn_halide_device_interface_t_device_and_host_free_callback_bridge
                *>(self)
            ->procedure(reinterpret_cast<void *>(arg1),
                        reinterpret_cast<halide_buffer_t *>(arg2)));
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_halide_device_interface_t_device_and_host_malloc_callback_new(
    ailo_mnn_halide_device_interface_t_device_and_host_malloc_fn function,
    void *user,
    ailo_mnn_halide_device_interface_t_device_and_host_malloc_callback **out,
    ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(function, "A callback procedure is required");
    *out = reinterpret_cast<
        ailo_mnn_halide_device_interface_t_device_and_host_malloc_callback *>(
        new ailo_mnn_halide_device_interface_t_device_and_host_malloc_callback_bridge(
            function, user));
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_halide_device_interface_t_device_and_host_malloc_callback_free(
    ailo_mnn_halide_device_interface_t_device_and_host_malloc_callback *self,
    ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    delete reinterpret_cast<
        ailo_mnn_halide_device_interface_t_device_and_host_malloc_callback_bridge
            *>(self);
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_halide_device_interface_t_device_and_host_malloc_callback_error(
    const ailo_mnn_halide_device_interface_t_device_and_host_malloc_callback
        *self,
    ailo_status *out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "A callback is required");
    *out =
        reinterpret_cast<
            const ailo_mnn_halide_device_interface_t_device_and_host_malloc_callback_bridge
                *>(self)
            ->core.error.load();
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_halide_device_interface_t_device_and_host_malloc_get(
    const ailo_mnn_halide_device_interface_t *self,
    ailo_mnn_halide_device_interface_t_device_and_host_malloc_callback **out,
    ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "A device interface is required");
    auto function = reinterpret_cast<const halide_device_interface_t *>(self)
                        ->device_and_host_malloc;
    if (function)
      *out = reinterpret_cast<
          ailo_mnn_halide_device_interface_t_device_and_host_malloc_callback *>(
          new ailo_mnn_halide_device_interface_t_device_and_host_malloc_callback_bridge(
              function));
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_halide_device_interface_t_device_and_host_malloc_set(
    ailo_mnn_halide_device_interface_t *self,
    ailo_mnn_halide_device_interface_t_device_and_host_malloc_callback *value,
    ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(self, "A device interface is required");
    reinterpret_cast<halide_device_interface_t *>(self)
        ->device_and_host_malloc =
        value
            ? reinterpret_cast<
                  ailo_mnn_halide_device_interface_t_device_and_host_malloc_callback_bridge
                      *>(value)
                  ->procedure
            : nullptr;
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_halide_device_interface_t_device_and_host_malloc_callback_call(
    ailo_mnn_halide_device_interface_t_device_and_host_malloc_callback *self,
    void *arg1, ailo_mnn_halide_buffer_t *arg2,
    const ailo_mnn_halide_device_interface_t *arg3, int *out,
    ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "A callback is required");
    *out = static_cast<int>(
        reinterpret_cast<
            ailo_mnn_halide_device_interface_t_device_and_host_malloc_callback_bridge
                *>(self)
            ->procedure(
                reinterpret_cast<void *>(arg1),
                reinterpret_cast<halide_buffer_t *>(arg2),
                reinterpret_cast<const halide_device_interface_t *>(arg3)));
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_halide_device_interface_t_device_crop_callback_new(
    ailo_mnn_halide_device_interface_t_device_crop_fn function, void *user,
    ailo_mnn_halide_device_interface_t_device_crop_callback **out,
    ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(function, "A callback procedure is required");
    *out = reinterpret_cast<
        ailo_mnn_halide_device_interface_t_device_crop_callback *>(
        new ailo_mnn_halide_device_interface_t_device_crop_callback_bridge(
            function, user));
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_halide_device_interface_t_device_crop_callback_free(
    ailo_mnn_halide_device_interface_t_device_crop_callback *self,
    ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    delete reinterpret_cast<
        ailo_mnn_halide_device_interface_t_device_crop_callback_bridge *>(self);
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_halide_device_interface_t_device_crop_callback_error(
    const ailo_mnn_halide_device_interface_t_device_crop_callback *self,
    ailo_status *out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "A callback is required");
    *out =
        reinterpret_cast<
            const ailo_mnn_halide_device_interface_t_device_crop_callback_bridge
                *>(self)
            ->core.error.load();
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_halide_device_interface_t_device_crop_get(
    const ailo_mnn_halide_device_interface_t *self,
    ailo_mnn_halide_device_interface_t_device_crop_callback **out,
    ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "A device interface is required");
    auto function =
        reinterpret_cast<const halide_device_interface_t *>(self)->device_crop;
    if (function)
      *out = reinterpret_cast<
          ailo_mnn_halide_device_interface_t_device_crop_callback *>(
          new ailo_mnn_halide_device_interface_t_device_crop_callback_bridge(
              function));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_halide_device_interface_t_device_crop_set(
    ailo_mnn_halide_device_interface_t *self,
    ailo_mnn_halide_device_interface_t_device_crop_callback *value,
    ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(self, "A device interface is required");
    reinterpret_cast<halide_device_interface_t *>(self)->device_crop =
        value
            ? reinterpret_cast<
                  ailo_mnn_halide_device_interface_t_device_crop_callback_bridge
                      *>(value)
                  ->procedure
            : nullptr;
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_halide_device_interface_t_device_crop_callback_call(
    ailo_mnn_halide_device_interface_t_device_crop_callback *self, void *arg1,
    const ailo_mnn_halide_buffer_t *arg2, ailo_mnn_halide_buffer_t *arg3,
    int *out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "A callback is required");
    *out = static_cast<int>(
        reinterpret_cast<
            ailo_mnn_halide_device_interface_t_device_crop_callback_bridge *>(
            self)
            ->procedure(reinterpret_cast<void *>(arg1),
                        reinterpret_cast<const halide_buffer_t *>(arg2),
                        reinterpret_cast<halide_buffer_t *>(arg3)));
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_halide_device_interface_t_device_free_callback_new(
    ailo_mnn_halide_device_interface_t_device_free_fn function, void *user,
    ailo_mnn_halide_device_interface_t_device_free_callback **out,
    ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(function, "A callback procedure is required");
    *out = reinterpret_cast<
        ailo_mnn_halide_device_interface_t_device_free_callback *>(
        new ailo_mnn_halide_device_interface_t_device_free_callback_bridge(
            function, user));
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_halide_device_interface_t_device_free_callback_free(
    ailo_mnn_halide_device_interface_t_device_free_callback *self,
    ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    delete reinterpret_cast<
        ailo_mnn_halide_device_interface_t_device_free_callback_bridge *>(self);
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_halide_device_interface_t_device_free_callback_error(
    const ailo_mnn_halide_device_interface_t_device_free_callback *self,
    ailo_status *out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "A callback is required");
    *out =
        reinterpret_cast<
            const ailo_mnn_halide_device_interface_t_device_free_callback_bridge
                *>(self)
            ->core.error.load();
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_halide_device_interface_t_device_free_get(
    const ailo_mnn_halide_device_interface_t *self,
    ailo_mnn_halide_device_interface_t_device_free_callback **out,
    ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "A device interface is required");
    auto function =
        reinterpret_cast<const halide_device_interface_t *>(self)->device_free;
    if (function)
      *out = reinterpret_cast<
          ailo_mnn_halide_device_interface_t_device_free_callback *>(
          new ailo_mnn_halide_device_interface_t_device_free_callback_bridge(
              function));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_halide_device_interface_t_device_free_set(
    ailo_mnn_halide_device_interface_t *self,
    ailo_mnn_halide_device_interface_t_device_free_callback *value,
    ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(self, "A device interface is required");
    reinterpret_cast<halide_device_interface_t *>(self)->device_free =
        value
            ? reinterpret_cast<
                  ailo_mnn_halide_device_interface_t_device_free_callback_bridge
                      *>(value)
                  ->procedure
            : nullptr;
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_halide_device_interface_t_device_free_callback_call(
    ailo_mnn_halide_device_interface_t_device_free_callback *self, void *arg1,
    ailo_mnn_halide_buffer_t *arg2, int *out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "A callback is required");
    *out = static_cast<int>(
        reinterpret_cast<
            ailo_mnn_halide_device_interface_t_device_free_callback_bridge *>(
            self)
            ->procedure(reinterpret_cast<void *>(arg1),
                        reinterpret_cast<halide_buffer_t *>(arg2)));
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_halide_device_interface_t_device_malloc_callback_new(
    ailo_mnn_halide_device_interface_t_device_malloc_fn function, void *user,
    ailo_mnn_halide_device_interface_t_device_malloc_callback **out,
    ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(function, "A callback procedure is required");
    *out = reinterpret_cast<
        ailo_mnn_halide_device_interface_t_device_malloc_callback *>(
        new ailo_mnn_halide_device_interface_t_device_malloc_callback_bridge(
            function, user));
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_halide_device_interface_t_device_malloc_callback_free(
    ailo_mnn_halide_device_interface_t_device_malloc_callback *self,
    ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    delete reinterpret_cast<
        ailo_mnn_halide_device_interface_t_device_malloc_callback_bridge *>(
        self);
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_halide_device_interface_t_device_malloc_callback_error(
    const ailo_mnn_halide_device_interface_t_device_malloc_callback *self,
    ailo_status *out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "A callback is required");
    *out =
        reinterpret_cast<
            const ailo_mnn_halide_device_interface_t_device_malloc_callback_bridge
                *>(self)
            ->core.error.load();
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_halide_device_interface_t_device_malloc_get(
    const ailo_mnn_halide_device_interface_t *self,
    ailo_mnn_halide_device_interface_t_device_malloc_callback **out,
    ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "A device interface is required");
    auto function = reinterpret_cast<const halide_device_interface_t *>(self)
                        ->device_malloc;
    if (function)
      *out = reinterpret_cast<
          ailo_mnn_halide_device_interface_t_device_malloc_callback *>(
          new ailo_mnn_halide_device_interface_t_device_malloc_callback_bridge(
              function));
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_halide_device_interface_t_device_malloc_set(
    ailo_mnn_halide_device_interface_t *self,
    ailo_mnn_halide_device_interface_t_device_malloc_callback *value,
    ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(self, "A device interface is required");
    reinterpret_cast<halide_device_interface_t *>(self)->device_malloc =
        value
            ? reinterpret_cast<
                  ailo_mnn_halide_device_interface_t_device_malloc_callback_bridge
                      *>(value)
                  ->procedure
            : nullptr;
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_halide_device_interface_t_device_malloc_callback_call(
    ailo_mnn_halide_device_interface_t_device_malloc_callback *self, void *arg1,
    ailo_mnn_halide_buffer_t *arg2,
    const ailo_mnn_halide_device_interface_t *arg3, int *out,
    ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "A callback is required");
    *out = static_cast<int>(
        reinterpret_cast<
            ailo_mnn_halide_device_interface_t_device_malloc_callback_bridge *>(
            self)
            ->procedure(
                reinterpret_cast<void *>(arg1),
                reinterpret_cast<halide_buffer_t *>(arg2),
                reinterpret_cast<const halide_device_interface_t *>(arg3)));
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_halide_device_interface_t_device_release_callback_new(
    ailo_mnn_halide_device_interface_t_device_release_fn function, void *user,
    ailo_mnn_halide_device_interface_t_device_release_callback **out,
    ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(function, "A callback procedure is required");
    *out = reinterpret_cast<
        ailo_mnn_halide_device_interface_t_device_release_callback *>(
        new ailo_mnn_halide_device_interface_t_device_release_callback_bridge(
            function, user));
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_halide_device_interface_t_device_release_callback_free(
    ailo_mnn_halide_device_interface_t_device_release_callback *self,
    ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    delete reinterpret_cast<
        ailo_mnn_halide_device_interface_t_device_release_callback_bridge *>(
        self);
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_halide_device_interface_t_device_release_callback_error(
    const ailo_mnn_halide_device_interface_t_device_release_callback *self,
    ailo_status *out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "A callback is required");
    *out =
        reinterpret_cast<
            const ailo_mnn_halide_device_interface_t_device_release_callback_bridge
                *>(self)
            ->core.error.load();
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_halide_device_interface_t_device_release_get(
    const ailo_mnn_halide_device_interface_t *self,
    ailo_mnn_halide_device_interface_t_device_release_callback **out,
    ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "A device interface is required");
    auto function = reinterpret_cast<const halide_device_interface_t *>(self)
                        ->device_release;
    if (function)
      *out = reinterpret_cast<
          ailo_mnn_halide_device_interface_t_device_release_callback *>(
          new ailo_mnn_halide_device_interface_t_device_release_callback_bridge(
              function));
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_halide_device_interface_t_device_release_set(
    ailo_mnn_halide_device_interface_t *self,
    ailo_mnn_halide_device_interface_t_device_release_callback *value,
    ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(self, "A device interface is required");
    reinterpret_cast<halide_device_interface_t *>(self)->device_release =
        value
            ? reinterpret_cast<
                  ailo_mnn_halide_device_interface_t_device_release_callback_bridge
                      *>(value)
                  ->procedure
            : nullptr;
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_halide_device_interface_t_device_release_callback_call(
    ailo_mnn_halide_device_interface_t_device_release_callback *self,
    void *arg1, const ailo_mnn_halide_device_interface_t *arg2,
    ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(self, "A callback is required");
    reinterpret_cast<
        ailo_mnn_halide_device_interface_t_device_release_callback_bridge *>(
        self)
        ->procedure(reinterpret_cast<void *>(arg1),
                    reinterpret_cast<const halide_device_interface_t *>(arg2));
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_halide_device_interface_t_device_release_crop_callback_new(
    ailo_mnn_halide_device_interface_t_device_release_crop_fn function,
    void *user,
    ailo_mnn_halide_device_interface_t_device_release_crop_callback **out,
    ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(function, "A callback procedure is required");
    *out = reinterpret_cast<
        ailo_mnn_halide_device_interface_t_device_release_crop_callback *>(
        new ailo_mnn_halide_device_interface_t_device_release_crop_callback_bridge(
            function, user));
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_halide_device_interface_t_device_release_crop_callback_free(
    ailo_mnn_halide_device_interface_t_device_release_crop_callback *self,
    ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    delete reinterpret_cast<
        ailo_mnn_halide_device_interface_t_device_release_crop_callback_bridge
            *>(self);
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_halide_device_interface_t_device_release_crop_callback_error(
    const ailo_mnn_halide_device_interface_t_device_release_crop_callback *self,
    ailo_status *out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "A callback is required");
    *out =
        reinterpret_cast<
            const ailo_mnn_halide_device_interface_t_device_release_crop_callback_bridge
                *>(self)
            ->core.error.load();
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_halide_device_interface_t_device_release_crop_get(
    const ailo_mnn_halide_device_interface_t *self,
    ailo_mnn_halide_device_interface_t_device_release_crop_callback **out,
    ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "A device interface is required");
    auto function = reinterpret_cast<const halide_device_interface_t *>(self)
                        ->device_release_crop;
    if (function)
      *out = reinterpret_cast<
          ailo_mnn_halide_device_interface_t_device_release_crop_callback *>(
          new ailo_mnn_halide_device_interface_t_device_release_crop_callback_bridge(
              function));
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_halide_device_interface_t_device_release_crop_set(
    ailo_mnn_halide_device_interface_t *self,
    ailo_mnn_halide_device_interface_t_device_release_crop_callback *value,
    ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(self, "A device interface is required");
    reinterpret_cast<halide_device_interface_t *>(self)->device_release_crop =
        value
            ? reinterpret_cast<
                  ailo_mnn_halide_device_interface_t_device_release_crop_callback_bridge
                      *>(value)
                  ->procedure
            : nullptr;
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_halide_device_interface_t_device_release_crop_callback_call(
    ailo_mnn_halide_device_interface_t_device_release_crop_callback *self,
    void *arg1, ailo_mnn_halide_buffer_t *arg2, int *out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "A callback is required");
    *out = static_cast<int>(
        reinterpret_cast<
            ailo_mnn_halide_device_interface_t_device_release_crop_callback_bridge
                *>(self)
            ->procedure(reinterpret_cast<void *>(arg1),
                        reinterpret_cast<halide_buffer_t *>(arg2)));
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_halide_device_interface_t_device_sync_callback_new(
    ailo_mnn_halide_device_interface_t_device_sync_fn function, void *user,
    ailo_mnn_halide_device_interface_t_device_sync_callback **out,
    ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(function, "A callback procedure is required");
    *out = reinterpret_cast<
        ailo_mnn_halide_device_interface_t_device_sync_callback *>(
        new ailo_mnn_halide_device_interface_t_device_sync_callback_bridge(
            function, user));
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_halide_device_interface_t_device_sync_callback_free(
    ailo_mnn_halide_device_interface_t_device_sync_callback *self,
    ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    delete reinterpret_cast<
        ailo_mnn_halide_device_interface_t_device_sync_callback_bridge *>(self);
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_halide_device_interface_t_device_sync_callback_error(
    const ailo_mnn_halide_device_interface_t_device_sync_callback *self,
    ailo_status *out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "A callback is required");
    *out =
        reinterpret_cast<
            const ailo_mnn_halide_device_interface_t_device_sync_callback_bridge
                *>(self)
            ->core.error.load();
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_halide_device_interface_t_device_sync_get(
    const ailo_mnn_halide_device_interface_t *self,
    ailo_mnn_halide_device_interface_t_device_sync_callback **out,
    ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "A device interface is required");
    auto function =
        reinterpret_cast<const halide_device_interface_t *>(self)->device_sync;
    if (function)
      *out = reinterpret_cast<
          ailo_mnn_halide_device_interface_t_device_sync_callback *>(
          new ailo_mnn_halide_device_interface_t_device_sync_callback_bridge(
              function));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_halide_device_interface_t_device_sync_set(
    ailo_mnn_halide_device_interface_t *self,
    ailo_mnn_halide_device_interface_t_device_sync_callback *value,
    ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(self, "A device interface is required");
    reinterpret_cast<halide_device_interface_t *>(self)->device_sync =
        value
            ? reinterpret_cast<
                  ailo_mnn_halide_device_interface_t_device_sync_callback_bridge
                      *>(value)
                  ->procedure
            : nullptr;
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_halide_device_interface_t_device_sync_callback_call(
    ailo_mnn_halide_device_interface_t_device_sync_callback *self, void *arg1,
    ailo_mnn_halide_buffer_t *arg2, int *out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "A callback is required");
    *out = static_cast<int>(
        reinterpret_cast<
            ailo_mnn_halide_device_interface_t_device_sync_callback_bridge *>(
            self)
            ->procedure(reinterpret_cast<void *>(arg1),
                        reinterpret_cast<halide_buffer_t *>(arg2)));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_halide_device_interface_t_impl_get(
    const ailo_mnn_halide_device_interface_t *self,
    const ailo_mnn_halide_device_interface_impl_t **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "A record is required");
    *out = reinterpret_cast<const ailo_mnn_halide_device_interface_impl_t *>(
        reinterpret_cast<const halide_device_interface_t *>(self)->impl);
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_halide_device_interface_t_impl_set(
    ailo_mnn_halide_device_interface_t *self,
    const ailo_mnn_halide_device_interface_impl_t *value, ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(self, "A record is required");
    reinterpret_cast<halide_device_interface_t *>(self)->impl =
        reinterpret_cast<const halide_device_interface_impl_t *>(value);
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_halide_device_interface_t_wrap_native_callback_new(
    ailo_mnn_halide_device_interface_t_wrap_native_fn function, void *user,
    ailo_mnn_halide_device_interface_t_wrap_native_callback **out,
    ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(function, "A callback procedure is required");
    *out = reinterpret_cast<
        ailo_mnn_halide_device_interface_t_wrap_native_callback *>(
        new ailo_mnn_halide_device_interface_t_wrap_native_callback_bridge(
            function, user));
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_halide_device_interface_t_wrap_native_callback_free(
    ailo_mnn_halide_device_interface_t_wrap_native_callback *self,
    ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    delete reinterpret_cast<
        ailo_mnn_halide_device_interface_t_wrap_native_callback_bridge *>(self);
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_halide_device_interface_t_wrap_native_callback_error(
    const ailo_mnn_halide_device_interface_t_wrap_native_callback *self,
    ailo_status *out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "A callback is required");
    *out =
        reinterpret_cast<
            const ailo_mnn_halide_device_interface_t_wrap_native_callback_bridge
                *>(self)
            ->core.error.load();
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_halide_device_interface_t_wrap_native_get(
    const ailo_mnn_halide_device_interface_t *self,
    ailo_mnn_halide_device_interface_t_wrap_native_callback **out,
    ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "A device interface is required");
    auto function =
        reinterpret_cast<const halide_device_interface_t *>(self)->wrap_native;
    if (function)
      *out = reinterpret_cast<
          ailo_mnn_halide_device_interface_t_wrap_native_callback *>(
          new ailo_mnn_halide_device_interface_t_wrap_native_callback_bridge(
              function));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_halide_device_interface_t_wrap_native_set(
    ailo_mnn_halide_device_interface_t *self,
    ailo_mnn_halide_device_interface_t_wrap_native_callback *value,
    ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(self, "A device interface is required");
    reinterpret_cast<halide_device_interface_t *>(self)->wrap_native =
        value
            ? reinterpret_cast<
                  ailo_mnn_halide_device_interface_t_wrap_native_callback_bridge
                      *>(value)
                  ->procedure
            : nullptr;
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_halide_device_interface_t_wrap_native_callback_call(
    ailo_mnn_halide_device_interface_t_wrap_native_callback *self, void *arg1,
    ailo_mnn_halide_buffer_t *arg2, ailo_u64 arg3,
    const ailo_mnn_halide_device_interface_t *arg4, int *out,
    ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "A callback is required");
    *out = static_cast<int>(
        reinterpret_cast<
            ailo_mnn_halide_device_interface_t_wrap_native_callback_bridge *>(
            self)
            ->procedure(
                reinterpret_cast<void *>(arg1),
                reinterpret_cast<halide_buffer_t *>(arg2), to_native(arg3),
                reinterpret_cast<const halide_device_interface_t *>(arg4)));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_halide_dimension_t_extent_get(
    const ailo_mnn_halide_dimension_t *self, ailo_i32 *out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "A record is required");
    *out = static_cast<ailo_i32>(
        reinterpret_cast<const halide_dimension_t *>(self)->extent);
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_halide_dimension_t_extent_set(
    ailo_mnn_halide_dimension_t *self, ailo_i32 value, ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(self, "A record is required");
    reinterpret_cast<halide_dimension_t *>(self)->extent =
        static_cast<int32_t>(value);
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_halide_dimension_t_flags_get(
    const ailo_mnn_halide_dimension_t *self, ailo_u32 *out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "A record is required");
    *out = static_cast<ailo_u32>(
        reinterpret_cast<const halide_dimension_t *>(self)->flags);
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_halide_dimension_t_flags_set(
    ailo_mnn_halide_dimension_t *self, ailo_u32 value, ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(self, "A record is required");
    reinterpret_cast<halide_dimension_t *>(self)->flags =
        static_cast<uint32_t>(value);
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_halide_dimension_t_min_get(
    const ailo_mnn_halide_dimension_t *self, ailo_i32 *out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "A record is required");
    *out = static_cast<ailo_i32>(
        reinterpret_cast<const halide_dimension_t *>(self)->min);
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_halide_dimension_t_min_set(
    ailo_mnn_halide_dimension_t *self, ailo_i32 value, ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(self, "A record is required");
    reinterpret_cast<halide_dimension_t *>(self)->min =
        static_cast<int32_t>(value);
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_halide_dimension_t_stride_get(
    const ailo_mnn_halide_dimension_t *self, ailo_i32 *out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "A record is required");
    *out = static_cast<ailo_i32>(
        reinterpret_cast<const halide_dimension_t *>(self)->stride);
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_halide_dimension_t_stride_set(
    ailo_mnn_halide_dimension_t *self, ailo_i32 value, ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(self, "A record is required");
    reinterpret_cast<halide_dimension_t *>(self)->stride =
        static_cast<int32_t>(value);
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_halide_type_t_bits_get(
    const ailo_mnn_halide_type_t *self, unsigned char *out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "A record is required");
    *out = static_cast<unsigned char>(
        reinterpret_cast<const halide_type_t *>(self)->bits);
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_halide_type_t_bits_set(
    ailo_mnn_halide_type_t *self, unsigned char value, ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(self, "A record is required");
    reinterpret_cast<halide_type_t *>(self)->bits = static_cast<uint8_t>(value);
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_halide_type_t_code_get(
    const ailo_mnn_halide_type_t *self, ailo_mnn_halide_type_code_t *out,
    ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "A record is required");
    *out = static_cast<ailo_mnn_halide_type_code_t>(
        reinterpret_cast<const halide_type_t *>(self)->code);
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_halide_type_t_code_set(
    ailo_mnn_halide_type_t *self, ailo_mnn_halide_type_code_t value,
    ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(self, "A record is required");
    reinterpret_cast<halide_type_t *>(self)->code =
        static_cast<halide_type_code_t>(value);
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_halide_type_t_lanes_get(const ailo_mnn_halide_type_t *self,
                                 unsigned short *out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "A record is required");
    *out = static_cast<unsigned short>(
        reinterpret_cast<const halide_type_t *>(self)->lanes);
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_halide_type_t_lanes_set(
    ailo_mnn_halide_type_t *self, unsigned short value, ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(self, "A record is required");
    reinterpret_cast<halide_type_t *>(self)->lanes =
        static_cast<uint16_t>(value);
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_backend_config_new(ailo_mnn_backend_config **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    *out =
        reinterpret_cast<ailo_mnn_backend_config *>(new MNN::BackendConfig{});
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_backend_config_free(ailo_mnn_backend_config *self, ailo_error *error) {
  return ailo::client::boundary(
      error, [&] { delete reinterpret_cast<MNN::BackendConfig *>(self); });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_cv_image_process_config_new(
    ailo_mnn_cv_image_process_config **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    *out = reinterpret_cast<ailo_mnn_cv_image_process_config *>(
        new MNN::CV::ImageProcess::Config{});
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_cv_image_process_config_free(
    ailo_mnn_cv_image_process_config *self, ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    delete reinterpret_cast<MNN::CV::ImageProcess::Config *>(self);
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_cv_matrix_free(ailo_mnn_cv_matrix *self,
                                                    ailo_error *error) {
  return ailo::client::boundary(
      error, [&] { delete reinterpret_cast<MNN::CV::Matrix *>(self); });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_cv_point_new(ailo_mnn_cv_point **out,
                                                  ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    *out = reinterpret_cast<ailo_mnn_cv_point *>(new MNN::CV::Point{});
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_cv_point_free(ailo_mnn_cv_point *self,
                                                   ailo_error *error) {
  return ailo::client::boundary(
      error, [&] { delete reinterpret_cast<MNN::CV::Point *>(self); });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_cv_rect_new(ailo_mnn_cv_rect **out,
                                                 ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    *out = reinterpret_cast<ailo_mnn_cv_rect *>(new MNN::CV::Rect{});
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_cv_rect_free(ailo_mnn_cv_rect *self,
                                                  ailo_error *error) {
  return ailo::client::boundary(
      error, [&] { delete reinterpret_cast<MNN::CV::Rect *>(self); });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_executor_requirement_new(
    ailo_mnn_express_executor_requirement **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    *out = reinterpret_cast<ailo_mnn_express_executor_requirement *>(
        new MNN::Express::Executor::Requirement{});
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_executor_requirement_free(
    ailo_mnn_express_executor_requirement *self, ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    delete reinterpret_cast<MNN::Express::Executor::Requirement *>(self);
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_module_backend_info_new(
    ailo_mnn_express_module_backend_info **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    *out = reinterpret_cast<ailo_mnn_express_module_backend_info *>(
        new MNN::Express::Module::BackendInfo{});
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_module_backend_info_free(
    ailo_mnn_express_module_backend_info *self, ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    delete reinterpret_cast<MNN::Express::Module::BackendInfo *>(self);
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_module_clone_context_new(
    ailo_mnn_express_module_clone_context **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    *out = reinterpret_cast<ailo_mnn_express_module_clone_context *>(
        new MNN::Express::Module::CloneContext{});
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_module_clone_context_free(
    ailo_mnn_express_module_clone_context *self, ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    delete reinterpret_cast<MNN::Express::Module::CloneContext *>(self);
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_module_config_new(
    ailo_mnn_express_module_config **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    *out = reinterpret_cast<ailo_mnn_express_module_config *>(
        new MNN::Express::Module::Config{});
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_module_config_free(
    ailo_mnn_express_module_config *self, ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    delete reinterpret_cast<MNN::Express::Module::Config *>(self);
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_module_info_new(
    ailo_mnn_express_module_info **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    *out = reinterpret_cast<ailo_mnn_express_module_info *>(
        new MNN::Express::Module::Info{});
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_module_info_free(
    ailo_mnn_express_module_info *self, ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    delete reinterpret_cast<MNN::Express::Module::Info *>(self);
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_optimizer_config_new(
    ailo_mnn_express_optimizer_config **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    *out = reinterpret_cast<ailo_mnn_express_optimizer_config *>(
        new MNN::Express::Optimizer::Config{});
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_optimizer_config_free(
    ailo_mnn_express_optimizer_config *self, ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    delete reinterpret_cast<MNN::Express::Optimizer::Config *>(self);
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_optimizer_cost_new(
    ailo_mnn_express_optimizer_cost **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    *out = reinterpret_cast<ailo_mnn_express_optimizer_cost *>(
        new MNN::Express::Optimizer::Cost{});
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_optimizer_cost_free(
    ailo_mnn_express_optimizer_cost *self, ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    delete reinterpret_cast<MNN::Express::Optimizer::Cost *>(self);
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_scope_scoped_content_new(
    ailo_mnn_express_scope_scoped_content **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    *out = reinterpret_cast<ailo_mnn_express_scope_scoped_content *>(
        new MNN::Express::Scope<void *>::ScopedContent{});
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_scope_scoped_content_free(
    ailo_mnn_express_scope_scoped_content *self, ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    delete reinterpret_cast<MNN::Express::Scope<void *>::ScopedContent *>(self);
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_sub_graph_new(
    ailo_mnn_express_sub_graph **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    *out = reinterpret_cast<ailo_mnn_express_sub_graph *>(
        new MNN::Express::SubGraph{});
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_sub_graph_free(
    ailo_mnn_express_sub_graph *self, ailo_error *error) {
  return ailo::client::boundary(
      error, [&] { delete reinterpret_cast<MNN::Express::SubGraph *>(self); });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_variable_free(
    ailo_mnn_express_variable *self, ailo_error *error) {
  return ailo::client::boundary(
      error, [&] { delete reinterpret_cast<MNN::Express::Variable *>(self); });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_variable_info_new(
    ailo_mnn_express_variable_info **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    *out = reinterpret_cast<ailo_mnn_express_variable_info *>(
        new MNN::Express::Variable::Info{});
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_variable_info_free(
    ailo_mnn_express_variable_info *self, ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    delete reinterpret_cast<MNN::Express::Variable::Info *>(self);
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_schedule_config_new(
    ailo_mnn_schedule_config **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    *out =
        reinterpret_cast<ailo_mnn_schedule_config *>(new MNN::ScheduleConfig{});
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_schedule_config_free(
    ailo_mnn_schedule_config *self, ailo_error *error) {
  return ailo::client::boundary(
      error, [&] { delete reinterpret_cast<MNN::ScheduleConfig *>(self); });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_schedule_config_path_new(
    ailo_mnn_schedule_config_path **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    *out = reinterpret_cast<ailo_mnn_schedule_config_path *>(
        new MNN::ScheduleConfig::Path{});
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_schedule_config_path_free(
    ailo_mnn_schedule_config_path *self, ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    delete reinterpret_cast<MNN::ScheduleConfig::Path *>(self);
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_vulkan_context_new(ailo_mnn_vulkan_context **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
#ifdef AILO_NATIVE_VULKAN
    *out = reinterpret_cast<ailo_mnn_vulkan_context *>(new MNNVulkanContext{});
#else
require(false, "MNN Vulkan support was not built", AILO_UNSUPPORTED);
#endif
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_vulkan_context_free(ailo_mnn_vulkan_context *self, ailo_error *error) {
  return ailo::client::boundary(error, [&] {
#ifdef AILO_NATIVE_VULKAN
    delete reinterpret_cast<MNNVulkanContext *>(self);
#else
(void)self;
require(false, "MNN Vulkan support was not built", AILO_UNSUPPORTED);
#endif
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_vulkan_tensor_content_new(
    ailo_mnn_vulkan_tensor_content **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
#ifdef AILO_NATIVE_VULKAN
    *out = reinterpret_cast<ailo_mnn_vulkan_tensor_content *>(
        new MNNVulkanTensorContent{});
#else
require(false, "MNN Vulkan support was not built", AILO_UNSUPPORTED);
#endif
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_vulkan_tensor_content_free(
    ailo_mnn_vulkan_tensor_content *self, ailo_error *error) {
  return ailo::client::boundary(error, [&] {
#ifdef AILO_NATIVE_VULKAN
    delete reinterpret_cast<MNNVulkanTensorContent *>(self);
#else
(void)self;
require(false, "MNN Vulkan support was not built", AILO_UNSUPPORTED);
#endif
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_halide_buffer_t_new(
    ailo_mnn_halide_buffer_t **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    *out = reinterpret_cast<ailo_mnn_halide_buffer_t *>(new halide_buffer_t{});
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_halide_buffer_t_free(
    ailo_mnn_halide_buffer_t *self, ailo_error *error) {
  return ailo::client::boundary(
      error, [&] { delete reinterpret_cast<halide_buffer_t *>(self); });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_halide_device_interface_t_new(
    ailo_mnn_halide_device_interface_t **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    *out = reinterpret_cast<ailo_mnn_halide_device_interface_t *>(
        new halide_device_interface_t{});
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_halide_device_interface_t_free(
    ailo_mnn_halide_device_interface_t *self, ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    delete reinterpret_cast<halide_device_interface_t *>(self);
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_halide_dimension_t_free(
    ailo_mnn_halide_dimension_t *self, ailo_error *error) {
  return ailo::client::boundary(
      error, [&] { delete reinterpret_cast<halide_dimension_t *>(self); });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_halide_type_t_free(ailo_mnn_halide_type_t *self, ailo_error *error) {
  return ailo::client::boundary(
      error, [&] { delete reinterpret_cast<halide_type_t *>(self); });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_cv_point_array_new(size_t length,
                                                        ailo_mnn_cv_point **out,
                                                        ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    if (length)
      *out =
          reinterpret_cast<ailo_mnn_cv_point *>(new MNN::CV::Point[length]{});
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_cv_point_array_free(ailo_mnn_cv_point *self, ailo_error *error) {
  return ailo::client::boundary(
      error, [&] { delete[] reinterpret_cast<MNN::CV::Point *>(self); });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_cv_point_array_at(ailo_mnn_cv_point *self,
                                                       size_t length,
                                                       size_t index,
                                                       ailo_mnn_cv_point **out,
                                                       ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "An array is required");
    require(index < length, "Array index is out of range", AILO_OUT_OF_RANGE);
    *out = reinterpret_cast<ailo_mnn_cv_point *>(
        reinterpret_cast<MNN::CV::Point *>(self) + index);
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_cv_point_array_const_at(
    const ailo_mnn_cv_point *self, size_t length, size_t index,
    const ailo_mnn_cv_point **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "An array is required");
    require(index < length, "Array index is out of range", AILO_OUT_OF_RANGE);
    *out = reinterpret_cast<const ailo_mnn_cv_point *>(
        reinterpret_cast<const MNN::CV::Point *>(self) + index);
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_halide_dimension_t_array_new(
    size_t length, ailo_mnn_halide_dimension_t **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    if (length)
      *out = reinterpret_cast<ailo_mnn_halide_dimension_t *>(
          new halide_dimension_t[length]{});
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_halide_dimension_t_array_free(
    ailo_mnn_halide_dimension_t *self, ailo_error *error) {
  return ailo::client::boundary(
      error, [&] { delete[] reinterpret_cast<halide_dimension_t *>(self); });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_halide_dimension_t_array_at(
    ailo_mnn_halide_dimension_t *self, size_t length, size_t index,
    ailo_mnn_halide_dimension_t **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "An array is required");
    require(index < length, "Array index is out of range", AILO_OUT_OF_RANGE);
    *out = reinterpret_cast<ailo_mnn_halide_dimension_t *>(
        reinterpret_cast<halide_dimension_t *>(self) + index);
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_halide_dimension_t_array_const_at(
    const ailo_mnn_halide_dimension_t *self, size_t length, size_t index,
    const ailo_mnn_halide_dimension_t **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "An array is required");
    require(index < length, "Array index is out of range", AILO_OUT_OF_RANGE);
    *out = reinterpret_cast<const ailo_mnn_halide_dimension_t *>(
        reinterpret_cast<const halide_dimension_t *>(self) + index);
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_vector_schedule_config_new(
    ailo_mnn_vector_schedule_config **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    *out = reinterpret_cast<ailo_mnn_vector_schedule_config *>(
        new std::vector<MNN::ScheduleConfig>{});
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_vector_schedule_config_free(
    ailo_mnn_vector_schedule_config *self, ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    delete reinterpret_cast<std::vector<MNN::ScheduleConfig> *>(self);
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_vector_schedule_config_size(
    const ailo_mnn_vector_schedule_config *self, size_t *out,
    ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "A container is required");
    *out = reinterpret_cast<const std::vector<MNN::ScheduleConfig> *>(self)
               ->size();
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_vector_schedule_config_clear(
    ailo_mnn_vector_schedule_config *self, ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(self, "A container is required");
    reinterpret_cast<std::vector<MNN::ScheduleConfig> *>(self)->clear();
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_vector_schedule_config_push(
    ailo_mnn_vector_schedule_config *self,
    const ailo_mnn_schedule_config *element, ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(self, "A container is required");
    require(element, "element is required");
    reinterpret_cast<std::vector<MNN::ScheduleConfig> *>(self)->push_back(
        *reinterpret_cast<const MNN::ScheduleConfig *>(element));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_vector_schedule_config_get(
    const ailo_mnn_vector_schedule_config *self, size_t index,
    ailo_mnn_schedule_config **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "A container is required");
    require(index <
                reinterpret_cast<const std::vector<MNN::ScheduleConfig> *>(self)
                    ->size(),
            "Vector index is out of range", AILO_OUT_OF_RANGE);
    *out = reinterpret_cast<ailo_mnn_schedule_config *>(new MNN::ScheduleConfig(
        (*reinterpret_cast<const std::vector<MNN::ScheduleConfig> *>(
            self))[index]));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_vector_schedule_config_set(
    ailo_mnn_vector_schedule_config *self, size_t index,
    const ailo_mnn_schedule_config *element, ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(self, "A container is required");
    require(element, "element is required");
    require(index <
                reinterpret_cast<const std::vector<MNN::ScheduleConfig> *>(self)
                    ->size(),
            "Vector index is out of range", AILO_OUT_OF_RANGE);
    (*reinterpret_cast<std::vector<MNN::ScheduleConfig> *>(self))[index] =
        *reinterpret_cast<const MNN::ScheduleConfig *>(element);
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_vector_mnn_forward_type_new(
    ailo_mnn_vector_mnn_forward_type **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    *out = reinterpret_cast<ailo_mnn_vector_mnn_forward_type *>(
        new std::vector<MNNForwardType>{});
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_vector_mnn_forward_type_free(
    ailo_mnn_vector_mnn_forward_type *self, ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    delete reinterpret_cast<std::vector<MNNForwardType> *>(self);
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_vector_mnn_forward_type_size(
    const ailo_mnn_vector_mnn_forward_type *self, size_t *out,
    ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "A container is required");
    *out = reinterpret_cast<const std::vector<MNNForwardType> *>(self)->size();
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_vector_mnn_forward_type_clear(
    ailo_mnn_vector_mnn_forward_type *self, ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(self, "A container is required");
    reinterpret_cast<std::vector<MNNForwardType> *>(self)->clear();
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_vector_mnn_forward_type_push(
    ailo_mnn_vector_mnn_forward_type *self, ailo_mnn_mnn_forward_type element,
    ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(self, "A container is required");
    reinterpret_cast<std::vector<MNNForwardType> *>(self)->push_back(
        static_cast<MNNForwardType>(element));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_vector_mnn_forward_type_get(
    const ailo_mnn_vector_mnn_forward_type *self, size_t index,
    ailo_mnn_mnn_forward_type *out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "A container is required");
    require(
        index <
            reinterpret_cast<const std::vector<MNNForwardType> *>(self)->size(),
        "Vector index is out of range", AILO_OUT_OF_RANGE);
    *out = static_cast<ailo_mnn_mnn_forward_type>(
        (*reinterpret_cast<const std::vector<MNNForwardType> *>(self))[index]);
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_vector_mnn_forward_type_set(
    ailo_mnn_vector_mnn_forward_type *self, size_t index,
    ailo_mnn_mnn_forward_type element, ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(self, "A container is required");
    require(
        index <
            reinterpret_cast<const std::vector<MNNForwardType> *>(self)->size(),
        "Vector index is out of range", AILO_OUT_OF_RANGE);
    (*reinterpret_cast<std::vector<MNNForwardType> *>(self))[index] =
        static_cast<MNNForwardType>(element);
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_vector_ailo_bool_new(
    ailo_mnn_vector_ailo_bool **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    *out =
        reinterpret_cast<ailo_mnn_vector_ailo_bool *>(new std::vector<bool>{});
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_vector_ailo_bool_free(
    ailo_mnn_vector_ailo_bool *self, ailo_error *error) {
  return ailo::client::boundary(
      error, [&] { delete reinterpret_cast<std::vector<bool> *>(self); });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_vector_ailo_bool_size(
    const ailo_mnn_vector_ailo_bool *self, size_t *out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "A container is required");
    *out = reinterpret_cast<const std::vector<bool> *>(self)->size();
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_vector_ailo_bool_clear(
    ailo_mnn_vector_ailo_bool *self, ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(self, "A container is required");
    reinterpret_cast<std::vector<bool> *>(self)->clear();
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_vector_ailo_bool_push(
    ailo_mnn_vector_ailo_bool *self, ailo_bool element, ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(self, "A container is required");
    reinterpret_cast<std::vector<bool> *>(self)->push_back(
        static_cast<bool>(element));
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_vector_ailo_bool_get(const ailo_mnn_vector_ailo_bool *self,
                              size_t index, ailo_bool *out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "A container is required");
    require(index < reinterpret_cast<const std::vector<bool> *>(self)->size(),
            "Vector index is out of range", AILO_OUT_OF_RANGE);
    *out = static_cast<ailo_bool>(
        (*reinterpret_cast<const std::vector<bool> *>(self))[index]);
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_vector_ailo_bool_set(ailo_mnn_vector_ailo_bool *self, size_t index,
                              ailo_bool element, ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(self, "A container is required");
    require(index < reinterpret_cast<const std::vector<bool> *>(self)->size(),
            "Vector index is out of range", AILO_OUT_OF_RANGE);
    (*reinterpret_cast<std::vector<bool> *>(self))[index] =
        static_cast<bool>(element);
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_shared_ptr_express_executor_activation_new(
    ailo_mnn_shared_ptr_express_executor_activation **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    *out = reinterpret_cast<ailo_mnn_shared_ptr_express_executor_activation *>(
        new std::shared_ptr<MNN::Express::Executor::Activation>{});
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_shared_ptr_express_executor_activation_free(
    ailo_mnn_shared_ptr_express_executor_activation *self, ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    delete reinterpret_cast<
        std::shared_ptr<MNN::Express::Executor::Activation> *>(self);
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_shared_ptr_express_executor_activation_copy(
    const ailo_mnn_shared_ptr_express_executor_activation *self,
    ailo_mnn_shared_ptr_express_executor_activation **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "A container is required");
    *out = reinterpret_cast<ailo_mnn_shared_ptr_express_executor_activation *>(
        new std::shared_ptr<MNN::Express::Executor::Activation>(
            *reinterpret_cast<
                const std::shared_ptr<MNN::Express::Executor::Activation> *>(
                self)));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_shared_ptr_express_executor_activation_get(
    const ailo_mnn_shared_ptr_express_executor_activation *self,
    ailo_mnn_express_executor_activation **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "A container is required");
    *out = reinterpret_cast<ailo_mnn_express_executor_activation *>(
        reinterpret_cast<
            const std::shared_ptr<MNN::Express::Executor::Activation> *>(self)
            ->get());
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_shared_ptr_express_executor_sub_graph_new(
    ailo_mnn_shared_ptr_express_executor_sub_graph **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    *out = reinterpret_cast<ailo_mnn_shared_ptr_express_executor_sub_graph *>(
        new std::shared_ptr<MNN::Express::Executor::SubGraph>{});
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_shared_ptr_express_executor_sub_graph_free(
    ailo_mnn_shared_ptr_express_executor_sub_graph *self, ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    delete reinterpret_cast<
        std::shared_ptr<MNN::Express::Executor::SubGraph> *>(self);
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_shared_ptr_express_executor_sub_graph_copy(
    const ailo_mnn_shared_ptr_express_executor_sub_graph *self,
    ailo_mnn_shared_ptr_express_executor_sub_graph **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "A container is required");
    *out = reinterpret_cast<ailo_mnn_shared_ptr_express_executor_sub_graph *>(
        new std::shared_ptr<MNN::Express::Executor::SubGraph>(
            *reinterpret_cast<
                const std::shared_ptr<MNN::Express::Executor::SubGraph> *>(
                self)));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_shared_ptr_express_executor_sub_graph_get(
    const ailo_mnn_shared_ptr_express_executor_sub_graph *self,
    ailo_mnn_express_executor_sub_graph **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "A container is required");
    *out = reinterpret_cast<ailo_mnn_express_executor_sub_graph *>(
        reinterpret_cast<
            const std::shared_ptr<MNN::Express::Executor::SubGraph> *>(self)
            ->get());
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_shared_ptr_express_expr_new(
    ailo_mnn_shared_ptr_express_expr **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    *out = reinterpret_cast<ailo_mnn_shared_ptr_express_expr *>(
        new std::shared_ptr<MNN::Express::Expr>{});
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_shared_ptr_express_expr_free(
    ailo_mnn_shared_ptr_express_expr *self, ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    delete reinterpret_cast<std::shared_ptr<MNN::Express::Expr> *>(self);
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_shared_ptr_express_expr_copy(
    const ailo_mnn_shared_ptr_express_expr *self,
    ailo_mnn_shared_ptr_express_expr **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "A container is required");
    *out = reinterpret_cast<ailo_mnn_shared_ptr_express_expr *>(
        new std::shared_ptr<MNN::Express::Expr>(
            *reinterpret_cast<const std::shared_ptr<MNN::Express::Expr> *>(
                self)));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_shared_ptr_express_expr_get(
    const ailo_mnn_shared_ptr_express_expr *self, ailo_mnn_express_expr **out,
    ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "A container is required");
    *out = reinterpret_cast<ailo_mnn_express_expr *>(
        reinterpret_cast<const std::shared_ptr<MNN::Express::Expr> *>(self)
            ->get());
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_shared_ptr_express_executor_new(
    ailo_mnn_shared_ptr_express_executor **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    *out = reinterpret_cast<ailo_mnn_shared_ptr_express_executor *>(
        new std::shared_ptr<MNN::Express::Executor>{});
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_shared_ptr_express_executor_free(
    ailo_mnn_shared_ptr_express_executor *self, ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    delete reinterpret_cast<std::shared_ptr<MNN::Express::Executor> *>(self);
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_shared_ptr_express_executor_copy(
    const ailo_mnn_shared_ptr_express_executor *self,
    ailo_mnn_shared_ptr_express_executor **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "A container is required");
    *out = reinterpret_cast<ailo_mnn_shared_ptr_express_executor *>(
        new std::shared_ptr<MNN::Express::Executor>(
            *reinterpret_cast<const std::shared_ptr<MNN::Express::Executor> *>(
                self)));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_shared_ptr_express_executor_get(
    const ailo_mnn_shared_ptr_express_executor *self,
    ailo_mnn_express_executor **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "A container is required");
    *out = reinterpret_cast<ailo_mnn_express_executor *>(
        reinterpret_cast<const std::shared_ptr<MNN::Express::Executor> *>(self)
            ->get());
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_shared_ptr_runtime_new(
    ailo_mnn_shared_ptr_runtime **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    *out = reinterpret_cast<ailo_mnn_shared_ptr_runtime *>(
        new std::shared_ptr<MNN::Runtime>{});
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_shared_ptr_runtime_free(
    ailo_mnn_shared_ptr_runtime *self, ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    delete reinterpret_cast<std::shared_ptr<MNN::Runtime> *>(self);
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_shared_ptr_runtime_copy(
    const ailo_mnn_shared_ptr_runtime *self, ailo_mnn_shared_ptr_runtime **out,
    ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "A container is required");
    *out = reinterpret_cast<ailo_mnn_shared_ptr_runtime *>(
        new std::shared_ptr<MNN::Runtime>(
            *reinterpret_cast<const std::shared_ptr<MNN::Runtime> *>(self)));
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_shared_ptr_runtime_get(const ailo_mnn_shared_ptr_runtime *self,
                                ailo_mnn_runtime **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "A container is required");
    *out = reinterpret_cast<ailo_mnn_runtime *>(
        reinterpret_cast<const std::shared_ptr<MNN::Runtime> *>(self)->get());
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_map_mnn_forward_type_shared_ptr_runtime_new(
    ailo_mnn_map_mnn_forward_type_shared_ptr_runtime **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    *out = reinterpret_cast<ailo_mnn_map_mnn_forward_type_shared_ptr_runtime *>(
        new std::map<MNNForwardType, std::shared_ptr<MNN::Runtime>>{});
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_map_mnn_forward_type_shared_ptr_runtime_free(
    ailo_mnn_map_mnn_forward_type_shared_ptr_runtime *self, ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    delete reinterpret_cast<
        std::map<MNNForwardType, std::shared_ptr<MNN::Runtime>> *>(self);
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_map_mnn_forward_type_shared_ptr_runtime_size(
    const ailo_mnn_map_mnn_forward_type_shared_ptr_runtime *self, size_t *out,
    ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "A container is required");
    *out = reinterpret_cast<
               const std::map<MNNForwardType, std::shared_ptr<MNN::Runtime>> *>(
               self)
               ->size();
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_map_mnn_forward_type_shared_ptr_runtime_clear(
    ailo_mnn_map_mnn_forward_type_shared_ptr_runtime *self, ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(self, "A container is required");
    reinterpret_cast<std::map<MNNForwardType, std::shared_ptr<MNN::Runtime>> *>(
        self)
        ->clear();
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_map_mnn_forward_type_shared_ptr_runtime_put(
    ailo_mnn_map_mnn_forward_type_shared_ptr_runtime *self,
    ailo_mnn_mnn_forward_type key, const ailo_mnn_shared_ptr_runtime *element,
    ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(self, "A container is required");
    require(element, "element is required");
    reinterpret_cast<std::map<MNNForwardType, std::shared_ptr<MNN::Runtime>> *>(
        self)
        ->insert_or_assign(
            static_cast<MNNForwardType>(key),
            *reinterpret_cast<const std::shared_ptr<MNN::Runtime> *>(element));
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_map_mnn_forward_type_shared_ptr_runtime_get(
    const ailo_mnn_map_mnn_forward_type_shared_ptr_runtime *self,
    ailo_mnn_mnn_forward_type key, ailo_mnn_shared_ptr_runtime **out,
    ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "A container is required");
    auto match =
        reinterpret_cast<
            const std::map<MNNForwardType, std::shared_ptr<MNN::Runtime>> *>(
            self)
            ->find(static_cast<MNNForwardType>(key));
    require(match != reinterpret_cast<const std::map<
                         MNNForwardType, std::shared_ptr<MNN::Runtime>> *>(self)
                         ->end(),
            "Map key is absent", AILO_NOT_FOUND);
    *out = reinterpret_cast<ailo_mnn_shared_ptr_runtime *>(
        new std::shared_ptr<MNN::Runtime>(match->second));
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_map_mnn_forward_type_shared_ptr_runtime_key(
    const ailo_mnn_map_mnn_forward_type_shared_ptr_runtime *self, size_t index,
    ailo_mnn_mnn_forward_type *out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "A container is required");
    require(index < reinterpret_cast<const std::map<
                        MNNForwardType, std::shared_ptr<MNN::Runtime>> *>(self)
                        ->size(),
            "Map index is out of range", AILO_OUT_OF_RANGE);
    auto match = std::next(
        reinterpret_cast<
            const std::map<MNNForwardType, std::shared_ptr<MNN::Runtime>> *>(
            self)
            ->begin(),
        index);
    *out = static_cast<ailo_mnn_mnn_forward_type>(match->first);
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_pair_map_mnn_forward_type_shared_ptr_runtime_shared_ptr_runtime_new(
    ailo_mnn_pair_map_mnn_forward_type_shared_ptr_runtime_shared_ptr_runtime *
        *out,
    ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    *out = reinterpret_cast<
        ailo_mnn_pair_map_mnn_forward_type_shared_ptr_runtime_shared_ptr_runtime
            *>(
        new std::pair<std::map<MNNForwardType, std::shared_ptr<MNN::Runtime>>,
                      std::shared_ptr<MNN::Runtime>>{});
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_pair_map_mnn_forward_type_shared_ptr_runtime_shared_ptr_runtime_free(
    ailo_mnn_pair_map_mnn_forward_type_shared_ptr_runtime_shared_ptr_runtime
        *self,
    ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    delete reinterpret_cast<
        std::pair<std::map<MNNForwardType, std::shared_ptr<MNN::Runtime>>,
                  std::shared_ptr<MNN::Runtime>> *>(self);
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_pair_map_mnn_forward_type_shared_ptr_runtime_shared_ptr_runtime_first(
    const ailo_mnn_pair_map_mnn_forward_type_shared_ptr_runtime_shared_ptr_runtime
        *self,
    ailo_mnn_map_mnn_forward_type_shared_ptr_runtime **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "A container is required");
    *out = reinterpret_cast<ailo_mnn_map_mnn_forward_type_shared_ptr_runtime *>(
        new std::map<MNNForwardType, std::shared_ptr<MNN::Runtime>>(
            reinterpret_cast<const std::pair<
                std::map<MNNForwardType, std::shared_ptr<MNN::Runtime>>,
                std::shared_ptr<MNN::Runtime>> *>(self)
                ->first));
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_pair_map_mnn_forward_type_shared_ptr_runtime_shared_ptr_runtime_second(
    const ailo_mnn_pair_map_mnn_forward_type_shared_ptr_runtime_shared_ptr_runtime
        *self,
    ailo_mnn_shared_ptr_runtime **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "A container is required");
    *out = reinterpret_cast<ailo_mnn_shared_ptr_runtime *>(
        new std::shared_ptr<MNN::Runtime>(
            reinterpret_cast<const std::pair<
                std::map<MNNForwardType, std::shared_ptr<MNN::Runtime>>,
                std::shared_ptr<MNN::Runtime>> *>(self)
                ->second));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_vector_shared_ptr_express_expr_new(
    ailo_mnn_vector_shared_ptr_express_expr **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    *out = reinterpret_cast<ailo_mnn_vector_shared_ptr_express_expr *>(
        new std::vector<std::shared_ptr<MNN::Express::Expr>>{});
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_vector_shared_ptr_express_expr_free(
    ailo_mnn_vector_shared_ptr_express_expr *self, ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    delete reinterpret_cast<std::vector<std::shared_ptr<MNN::Express::Expr>> *>(
        self);
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_vector_shared_ptr_express_expr_size(
    const ailo_mnn_vector_shared_ptr_express_expr *self, size_t *out,
    ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "A container is required");
    *out = reinterpret_cast<
               const std::vector<std::shared_ptr<MNN::Express::Expr>> *>(self)
               ->size();
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_vector_shared_ptr_express_expr_clear(
    ailo_mnn_vector_shared_ptr_express_expr *self, ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(self, "A container is required");
    reinterpret_cast<std::vector<std::shared_ptr<MNN::Express::Expr>> *>(self)
        ->clear();
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_vector_shared_ptr_express_expr_push(
    ailo_mnn_vector_shared_ptr_express_expr *self,
    const ailo_mnn_shared_ptr_express_expr *element, ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(self, "A container is required");
    require(element, "element is required");
    reinterpret_cast<std::vector<std::shared_ptr<MNN::Express::Expr>> *>(self)
        ->push_back(
            *reinterpret_cast<const std::shared_ptr<MNN::Express::Expr> *>(
                element));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_vector_shared_ptr_express_expr_get(
    const ailo_mnn_vector_shared_ptr_express_expr *self, size_t index,
    ailo_mnn_shared_ptr_express_expr **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "A container is required");
    require(
        index <
            reinterpret_cast<
                const std::vector<std::shared_ptr<MNN::Express::Expr>> *>(self)
                ->size(),
        "Vector index is out of range", AILO_OUT_OF_RANGE);
    *out = reinterpret_cast<ailo_mnn_shared_ptr_express_expr *>(
        new std::shared_ptr<MNN::Express::Expr>(
            (*reinterpret_cast<
                const std::vector<std::shared_ptr<MNN::Express::Expr>> *>(
                self))[index]));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_vector_shared_ptr_express_expr_set(
    ailo_mnn_vector_shared_ptr_express_expr *self, size_t index,
    const ailo_mnn_shared_ptr_express_expr *element, ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(self, "A container is required");
    require(element, "element is required");
    require(
        index <
            reinterpret_cast<
                const std::vector<std::shared_ptr<MNN::Express::Expr>> *>(self)
                ->size(),
        "Vector index is out of range", AILO_OUT_OF_RANGE);
    (*reinterpret_cast<std::vector<std::shared_ptr<MNN::Express::Expr>> *>(
        self))[index] =
        *reinterpret_cast<const std::shared_ptr<MNN::Express::Expr> *>(element);
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_vector_express_varp_new(
    ailo_mnn_vector_express_varp **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    *out = reinterpret_cast<ailo_mnn_vector_express_varp *>(
        new std::vector<MNN::Express::VARP>{});
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_vector_express_varp_free(
    ailo_mnn_vector_express_varp *self, ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    delete reinterpret_cast<std::vector<MNN::Express::VARP> *>(self);
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_vector_express_varp_size(
    const ailo_mnn_vector_express_varp *self, size_t *out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "A container is required");
    *out =
        reinterpret_cast<const std::vector<MNN::Express::VARP> *>(self)->size();
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_vector_express_varp_clear(
    ailo_mnn_vector_express_varp *self, ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(self, "A container is required");
    reinterpret_cast<std::vector<MNN::Express::VARP> *>(self)->clear();
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_vector_express_varp_push(
    ailo_mnn_vector_express_varp *self, const ailo_mnn_express_varp *element,
    ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(self, "A container is required");
    require(element, "element is required");
    reinterpret_cast<std::vector<MNN::Express::VARP> *>(self)->push_back(
        *reinterpret_cast<const MNN::Express::VARP *>(element));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_vector_express_varp_get(
    const ailo_mnn_vector_express_varp *self, size_t index,
    ailo_mnn_express_varp **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "A container is required");
    require(index <
                reinterpret_cast<const std::vector<MNN::Express::VARP> *>(self)
                    ->size(),
            "Vector index is out of range", AILO_OUT_OF_RANGE);
    *out = reinterpret_cast<ailo_mnn_express_varp *>(new MNN::Express::VARP(
        (*reinterpret_cast<const std::vector<MNN::Express::VARP> *>(
            self))[index]));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_vector_express_varp_set(
    ailo_mnn_vector_express_varp *self, size_t index,
    const ailo_mnn_express_varp *element, ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(self, "A container is required");
    require(element, "element is required");
    require(index <
                reinterpret_cast<const std::vector<MNN::Express::VARP> *>(self)
                    ->size(),
            "Vector index is out of range", AILO_OUT_OF_RANGE);
    (*reinterpret_cast<std::vector<MNN::Express::VARP> *>(self))[index] =
        *reinterpret_cast<const MNN::Express::VARP *>(element);
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_vector_tensor_ptr_new(
    ailo_mnn_vector_tensor_ptr **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    *out = reinterpret_cast<ailo_mnn_vector_tensor_ptr *>(
        new std::vector<MNN::Tensor *>{});
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_vector_tensor_ptr_free(
    ailo_mnn_vector_tensor_ptr *self, ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    delete reinterpret_cast<std::vector<MNN::Tensor *> *>(self);
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_vector_tensor_ptr_size(
    const ailo_mnn_vector_tensor_ptr *self, size_t *out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "A container is required");
    *out = reinterpret_cast<const std::vector<MNN::Tensor *> *>(self)->size();
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_vector_tensor_ptr_clear(
    ailo_mnn_vector_tensor_ptr *self, ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(self, "A container is required");
    reinterpret_cast<std::vector<MNN::Tensor *> *>(self)->clear();
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_vector_tensor_ptr_push(ailo_mnn_vector_tensor_ptr *self,
                                ailo_mnn_tensor *element, ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(self, "A container is required");
    reinterpret_cast<std::vector<MNN::Tensor *> *>(self)->push_back(
        reinterpret_cast<MNN::Tensor *>(element));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_vector_tensor_ptr_get(
    const ailo_mnn_vector_tensor_ptr *self, size_t index, ailo_mnn_tensor **out,
    ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "A container is required");
    require(
        index <
            reinterpret_cast<const std::vector<MNN::Tensor *> *>(self)->size(),
        "Vector index is out of range", AILO_OUT_OF_RANGE);
    *out = reinterpret_cast<ailo_mnn_tensor *>(
        (*reinterpret_cast<const std::vector<MNN::Tensor *> *>(self))[index]);
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_vector_tensor_ptr_set(ailo_mnn_vector_tensor_ptr *self, size_t index,
                               ailo_mnn_tensor *element, ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(self, "A container is required");
    require(
        index <
            reinterpret_cast<const std::vector<MNN::Tensor *> *>(self)->size(),
        "Vector index is out of range", AILO_OUT_OF_RANGE);
    (*reinterpret_cast<std::vector<MNN::Tensor *> *>(self))[index] =
        reinterpret_cast<MNN::Tensor *>(element);
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_map_string_shared_ptr_express_executor_sub_graph_new(
    ailo_mnn_map_string_shared_ptr_express_executor_sub_graph **out,
    ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    *out = reinterpret_cast<
        ailo_mnn_map_string_shared_ptr_express_executor_sub_graph *>(
        new std::map<std::string,
                     std::shared_ptr<MNN::Express::Executor::SubGraph>>{});
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_map_string_shared_ptr_express_executor_sub_graph_free(
    ailo_mnn_map_string_shared_ptr_express_executor_sub_graph *self,
    ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    delete reinterpret_cast<std::map<
        std::string, std::shared_ptr<MNN::Express::Executor::SubGraph>> *>(
        self);
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_map_string_shared_ptr_express_executor_sub_graph_size(
    const ailo_mnn_map_string_shared_ptr_express_executor_sub_graph *self,
    size_t *out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "A container is required");
    *out = reinterpret_cast<const std::map<
        std::string, std::shared_ptr<MNN::Express::Executor::SubGraph>> *>(self)
               ->size();
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_map_string_shared_ptr_express_executor_sub_graph_clear(
    ailo_mnn_map_string_shared_ptr_express_executor_sub_graph *self,
    ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(self, "A container is required");
    reinterpret_cast<std::map<
        std::string, std::shared_ptr<MNN::Express::Executor::SubGraph>> *>(self)
        ->clear();
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_map_string_shared_ptr_express_executor_sub_graph_put(
    ailo_mnn_map_string_shared_ptr_express_executor_sub_graph *self,
    const ailo_mnn_string *key,
    const ailo_mnn_shared_ptr_express_executor_sub_graph *element,
    ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(self, "A container is required");
    require(key, "key is required");
    require(element, "element is required");
    reinterpret_cast<std::map<
        std::string, std::shared_ptr<MNN::Express::Executor::SubGraph>> *>(self)
        ->insert_or_assign(
            *reinterpret_cast<const std::string *>(key),
            *reinterpret_cast<
                const std::shared_ptr<MNN::Express::Executor::SubGraph> *>(
                element));
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_map_string_shared_ptr_express_executor_sub_graph_get(
    const ailo_mnn_map_string_shared_ptr_express_executor_sub_graph *self,
    const ailo_mnn_string *key,
    ailo_mnn_shared_ptr_express_executor_sub_graph **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "A container is required");
    require(key, "key is required");
    auto match = reinterpret_cast<const std::map<
        std::string, std::shared_ptr<MNN::Express::Executor::SubGraph>> *>(self)
                     ->find(*reinterpret_cast<const std::string *>(key));
    require(match !=
                reinterpret_cast<const std::map<
                    std::string,
                    std::shared_ptr<MNN::Express::Executor::SubGraph>> *>(self)
                    ->end(),
            "Map key is absent", AILO_NOT_FOUND);
    *out = reinterpret_cast<ailo_mnn_shared_ptr_express_executor_sub_graph *>(
        new std::shared_ptr<MNN::Express::Executor::SubGraph>(match->second));
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_map_string_shared_ptr_express_executor_sub_graph_key(
    const ailo_mnn_map_string_shared_ptr_express_executor_sub_graph *self,
    size_t index, ailo_mnn_string **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "A container is required");
    require(index <
                reinterpret_cast<const std::map<
                    std::string,
                    std::shared_ptr<MNN::Express::Executor::SubGraph>> *>(self)
                    ->size(),
            "Map index is out of range", AILO_OUT_OF_RANGE);
    auto match = std::next(
        reinterpret_cast<const std::map<
            std::string, std::shared_ptr<MNN::Express::Executor::SubGraph>> *>(
            self)
            ->begin(),
        index);
    *out = reinterpret_cast<ailo_mnn_string *>(new std::string(match->first));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_shared_ptr_buffer_storage_new(
    ailo_mnn_shared_ptr_buffer_storage **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    *out = reinterpret_cast<ailo_mnn_shared_ptr_buffer_storage *>(
        new std::shared_ptr<MNN::BufferStorage>{});
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_shared_ptr_buffer_storage_free(
    ailo_mnn_shared_ptr_buffer_storage *self, ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    delete reinterpret_cast<std::shared_ptr<MNN::BufferStorage> *>(self);
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_shared_ptr_buffer_storage_copy(
    const ailo_mnn_shared_ptr_buffer_storage *self,
    ailo_mnn_shared_ptr_buffer_storage **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "A container is required");
    *out = reinterpret_cast<ailo_mnn_shared_ptr_buffer_storage *>(
        new std::shared_ptr<MNN::BufferStorage>(
            *reinterpret_cast<const std::shared_ptr<MNN::BufferStorage> *>(
                self)));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_shared_ptr_buffer_storage_get(
    const ailo_mnn_shared_ptr_buffer_storage *self,
    ailo_mnn_buffer_storage **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "A container is required");
    *out = reinterpret_cast<ailo_mnn_buffer_storage *>(
        reinterpret_cast<const std::shared_ptr<MNN::BufferStorage> *>(self)
            ->get());
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_shared_ptr_express_expr_inside_new(
    ailo_mnn_shared_ptr_express_expr_inside **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    *out = reinterpret_cast<ailo_mnn_shared_ptr_express_expr_inside *>(
        new std::shared_ptr<MNN::Express::Expr::Inside>{});
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_shared_ptr_express_expr_inside_free(
    ailo_mnn_shared_ptr_express_expr_inside *self, ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    delete reinterpret_cast<std::shared_ptr<MNN::Express::Expr::Inside> *>(
        self);
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_shared_ptr_express_expr_inside_copy(
    const ailo_mnn_shared_ptr_express_expr_inside *self,
    ailo_mnn_shared_ptr_express_expr_inside **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "A container is required");
    *out = reinterpret_cast<ailo_mnn_shared_ptr_express_expr_inside *>(
        new std::shared_ptr<MNN::Express::Expr::Inside>(
            *reinterpret_cast<
                const std::shared_ptr<MNN::Express::Expr::Inside> *>(self)));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_shared_ptr_express_expr_inside_get(
    const ailo_mnn_shared_ptr_express_expr_inside *self,
    ailo_mnn_express_expr_inside **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "A container is required");
    *out = reinterpret_cast<ailo_mnn_express_expr_inside *>(
        reinterpret_cast<const std::shared_ptr<MNN::Express::Expr::Inside> *>(
            self)
            ->get());
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_weak_ptr_express_expr_new(
    ailo_mnn_weak_ptr_express_expr **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    *out = reinterpret_cast<ailo_mnn_weak_ptr_express_expr *>(
        new std::weak_ptr<MNN::Express::Expr>{});
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_weak_ptr_express_expr_free(
    ailo_mnn_weak_ptr_express_expr *self, ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    delete reinterpret_cast<std::weak_ptr<MNN::Express::Expr> *>(self);
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_weak_ptr_express_expr_copy(
    const ailo_mnn_weak_ptr_express_expr *self,
    ailo_mnn_weak_ptr_express_expr **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "A container is required");
    *out = reinterpret_cast<ailo_mnn_weak_ptr_express_expr *>(
        new std::weak_ptr<MNN::Express::Expr>(
            *reinterpret_cast<const std::weak_ptr<MNN::Express::Expr> *>(
                self)));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_weak_ptr_express_expr_lock(
    const ailo_mnn_weak_ptr_express_expr *self,
    ailo_mnn_shared_ptr_express_expr **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "A container is required");
    *out = reinterpret_cast<ailo_mnn_shared_ptr_express_expr *>(
        new std::shared_ptr<MNN::Express::Expr>(
            reinterpret_cast<const std::weak_ptr<MNN::Express::Expr> *>(self)
                ->lock()));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_weak_ptr_express_expr_from_shared(
    const ailo_mnn_shared_ptr_express_expr *source,
    ailo_mnn_weak_ptr_express_expr **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(source, "A shared handle is required");
    *out = reinterpret_cast<ailo_mnn_weak_ptr_express_expr *>(
        new std::weak_ptr<MNN::Express::Expr>(
            *reinterpret_cast<const std::shared_ptr<MNN::Express::Expr> *>(
                source)));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_vector_weak_ptr_express_expr_new(
    ailo_mnn_vector_weak_ptr_express_expr **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    *out = reinterpret_cast<ailo_mnn_vector_weak_ptr_express_expr *>(
        new std::vector<std::weak_ptr<MNN::Express::Expr>>{});
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_vector_weak_ptr_express_expr_free(
    ailo_mnn_vector_weak_ptr_express_expr *self, ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    delete reinterpret_cast<std::vector<std::weak_ptr<MNN::Express::Expr>> *>(
        self);
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_vector_weak_ptr_express_expr_size(
    const ailo_mnn_vector_weak_ptr_express_expr *self, size_t *out,
    ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "A container is required");
    *out = reinterpret_cast<
               const std::vector<std::weak_ptr<MNN::Express::Expr>> *>(self)
               ->size();
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_vector_weak_ptr_express_expr_clear(
    ailo_mnn_vector_weak_ptr_express_expr *self, ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(self, "A container is required");
    reinterpret_cast<std::vector<std::weak_ptr<MNN::Express::Expr>> *>(self)
        ->clear();
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_vector_weak_ptr_express_expr_push(
    ailo_mnn_vector_weak_ptr_express_expr *self,
    const ailo_mnn_weak_ptr_express_expr *element, ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(self, "A container is required");
    require(element, "element is required");
    reinterpret_cast<std::vector<std::weak_ptr<MNN::Express::Expr>> *>(self)
        ->push_back(
            *reinterpret_cast<const std::weak_ptr<MNN::Express::Expr> *>(
                element));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_vector_weak_ptr_express_expr_get(
    const ailo_mnn_vector_weak_ptr_express_expr *self, size_t index,
    ailo_mnn_weak_ptr_express_expr **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "A container is required");
    require(index < reinterpret_cast<
                        const std::vector<std::weak_ptr<MNN::Express::Expr>> *>(
                        self)
                        ->size(),
            "Vector index is out of range", AILO_OUT_OF_RANGE);
    *out = reinterpret_cast<ailo_mnn_weak_ptr_express_expr *>(
        new std::weak_ptr<MNN::Express::Expr>(
            (*reinterpret_cast<
                const std::vector<std::weak_ptr<MNN::Express::Expr>> *>(
                self))[index]));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_vector_weak_ptr_express_expr_set(
    ailo_mnn_vector_weak_ptr_express_expr *self, size_t index,
    const ailo_mnn_weak_ptr_express_expr *element, ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(self, "A container is required");
    require(element, "element is required");
    require(index < reinterpret_cast<
                        const std::vector<std::weak_ptr<MNN::Express::Expr>> *>(
                        self)
                        ->size(),
            "Vector index is out of range", AILO_OUT_OF_RANGE);
    (*reinterpret_cast<std::vector<std::weak_ptr<MNN::Express::Expr>> *>(
        self))[index] =
        *reinterpret_cast<const std::weak_ptr<MNN::Express::Expr> *>(element);
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_map_string_express_sub_graph_new(
    ailo_mnn_map_string_express_sub_graph **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    *out = reinterpret_cast<ailo_mnn_map_string_express_sub_graph *>(
        new std::map<std::string, MNN::Express::SubGraph>{});
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_map_string_express_sub_graph_free(
    ailo_mnn_map_string_express_sub_graph *self, ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    delete reinterpret_cast<std::map<std::string, MNN::Express::SubGraph> *>(
        self);
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_map_string_express_sub_graph_size(
    const ailo_mnn_map_string_express_sub_graph *self, size_t *out,
    ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "A container is required");
    *out =
        reinterpret_cast<const std::map<std::string, MNN::Express::SubGraph> *>(
            self)
            ->size();
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_map_string_express_sub_graph_clear(
    ailo_mnn_map_string_express_sub_graph *self, ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(self, "A container is required");
    reinterpret_cast<std::map<std::string, MNN::Express::SubGraph> *>(self)
        ->clear();
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_map_string_express_sub_graph_put(
    ailo_mnn_map_string_express_sub_graph *self, const ailo_mnn_string *key,
    const ailo_mnn_express_sub_graph *element, ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(self, "A container is required");
    require(key, "key is required");
    require(element, "element is required");
    reinterpret_cast<std::map<std::string, MNN::Express::SubGraph> *>(self)
        ->insert_or_assign(
            *reinterpret_cast<const std::string *>(key),
            *reinterpret_cast<const MNN::Express::SubGraph *>(element));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_map_string_express_sub_graph_get(
    const ailo_mnn_map_string_express_sub_graph *self,
    const ailo_mnn_string *key, ailo_mnn_express_sub_graph **out,
    ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "A container is required");
    require(key, "key is required");
    auto match =
        reinterpret_cast<const std::map<std::string, MNN::Express::SubGraph> *>(
            self)
            ->find(*reinterpret_cast<const std::string *>(key));
    require(match !=
                reinterpret_cast<
                    const std::map<std::string, MNN::Express::SubGraph> *>(self)
                    ->end(),
            "Map key is absent", AILO_NOT_FOUND);
    *out = reinterpret_cast<ailo_mnn_express_sub_graph *>(
        new MNN::Express::SubGraph(match->second));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_map_string_express_sub_graph_key(
    const ailo_mnn_map_string_express_sub_graph *self, size_t index,
    ailo_mnn_string **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "A container is required");
    require(index <
                reinterpret_cast<
                    const std::map<std::string, MNN::Express::SubGraph> *>(self)
                    ->size(),
            "Map index is out of range", AILO_OUT_OF_RANGE);
    auto match = std::next(
        reinterpret_cast<const std::map<std::string, MNN::Express::SubGraph> *>(
            self)
            ->begin(),
        index);
    *out = reinterpret_cast<ailo_mnn_string *>(new std::string(match->first));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_shared_ptr_express_module_new(
    ailo_mnn_shared_ptr_express_module **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    *out = reinterpret_cast<ailo_mnn_shared_ptr_express_module *>(
        new std::shared_ptr<MNN::Express::Module>{});
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_shared_ptr_express_module_free(
    ailo_mnn_shared_ptr_express_module *self, ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    delete reinterpret_cast<std::shared_ptr<MNN::Express::Module> *>(self);
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_shared_ptr_express_module_copy(
    const ailo_mnn_shared_ptr_express_module *self,
    ailo_mnn_shared_ptr_express_module **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "A container is required");
    *out = reinterpret_cast<ailo_mnn_shared_ptr_express_module *>(
        new std::shared_ptr<MNN::Express::Module>(
            *reinterpret_cast<const std::shared_ptr<MNN::Express::Module> *>(
                self)));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_shared_ptr_express_module_get(
    const ailo_mnn_shared_ptr_express_module *self,
    ailo_mnn_express_module **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "A container is required");
    *out = reinterpret_cast<ailo_mnn_express_module *>(
        reinterpret_cast<const std::shared_ptr<MNN::Express::Module> *>(self)
            ->get());
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_shared_ptr_express_module_adopt(
    ailo_mnn_express_module **source, ailo_mnn_shared_ptr_express_module **out,
    ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(source && *source, "An owned handle is required");
    auto owner = std::make_shared<std::unique_ptr<
        MNN::Express::Module, decltype(&MNN::Express::Module::destroy)>>(
        nullptr, &MNN::Express::Module::destroy);
    auto native = reinterpret_cast<MNN::Express::Module *>(*source);
    auto shared =
        std::make_unique<std::shared_ptr<MNN::Express::Module>>(owner, native);
    owner->reset(native);
    *source = nullptr;
    *out = reinterpret_cast<ailo_mnn_shared_ptr_express_module *>(
        shared.release());
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_vector_shared_ptr_express_module_new(
    ailo_mnn_vector_shared_ptr_express_module **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    *out = reinterpret_cast<ailo_mnn_vector_shared_ptr_express_module *>(
        new std::vector<std::shared_ptr<MNN::Express::Module>>{});
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_vector_shared_ptr_express_module_free(
    ailo_mnn_vector_shared_ptr_express_module *self, ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    delete reinterpret_cast<
        std::vector<std::shared_ptr<MNN::Express::Module>> *>(self);
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_vector_shared_ptr_express_module_size(
    const ailo_mnn_vector_shared_ptr_express_module *self, size_t *out,
    ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "A container is required");
    *out = reinterpret_cast<
               const std::vector<std::shared_ptr<MNN::Express::Module>> *>(self)
               ->size();
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_vector_shared_ptr_express_module_clear(
    ailo_mnn_vector_shared_ptr_express_module *self, ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(self, "A container is required");
    reinterpret_cast<std::vector<std::shared_ptr<MNN::Express::Module>> *>(self)
        ->clear();
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_vector_shared_ptr_express_module_push(
    ailo_mnn_vector_shared_ptr_express_module *self,
    const ailo_mnn_shared_ptr_express_module *element, ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(self, "A container is required");
    require(element, "element is required");
    reinterpret_cast<std::vector<std::shared_ptr<MNN::Express::Module>> *>(self)
        ->push_back(
            *reinterpret_cast<const std::shared_ptr<MNN::Express::Module> *>(
                element));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_vector_shared_ptr_express_module_get(
    const ailo_mnn_vector_shared_ptr_express_module *self, size_t index,
    ailo_mnn_shared_ptr_express_module **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "A container is required");
    require(index <
                reinterpret_cast<
                    const std::vector<std::shared_ptr<MNN::Express::Module>> *>(
                    self)
                    ->size(),
            "Vector index is out of range", AILO_OUT_OF_RANGE);
    *out = reinterpret_cast<ailo_mnn_shared_ptr_express_module *>(
        new std::shared_ptr<MNN::Express::Module>(
            (*reinterpret_cast<
                const std::vector<std::shared_ptr<MNN::Express::Module>> *>(
                self))[index]));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_vector_shared_ptr_express_module_set(
    ailo_mnn_vector_shared_ptr_express_module *self, size_t index,
    const ailo_mnn_shared_ptr_express_module *element, ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(self, "A container is required");
    require(element, "element is required");
    require(index <
                reinterpret_cast<
                    const std::vector<std::shared_ptr<MNN::Express::Module>> *>(
                    self)
                    ->size(),
            "Vector index is out of range", AILO_OUT_OF_RANGE);
    (*reinterpret_cast<std::vector<std::shared_ptr<MNN::Express::Module>> *>(
        self))[index] =
        *reinterpret_cast<const std::shared_ptr<MNN::Express::Module> *>(
            element);
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_vector_string_new(ailo_mnn_vector_string **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    *out = reinterpret_cast<ailo_mnn_vector_string *>(
        new std::vector<std::string>{});
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_vector_string_free(ailo_mnn_vector_string *self, ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    delete reinterpret_cast<std::vector<std::string> *>(self);
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_vector_string_size(
    const ailo_mnn_vector_string *self, size_t *out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "A container is required");
    *out = reinterpret_cast<const std::vector<std::string> *>(self)->size();
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_vector_string_clear(ailo_mnn_vector_string *self, ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(self, "A container is required");
    reinterpret_cast<std::vector<std::string> *>(self)->clear();
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_vector_string_push(ailo_mnn_vector_string *self,
                            const ailo_mnn_string *element, ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(self, "A container is required");
    require(element, "element is required");
    reinterpret_cast<std::vector<std::string> *>(self)->push_back(
        *reinterpret_cast<const std::string *>(element));
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_vector_string_get(const ailo_mnn_vector_string *self, size_t index,
                           ailo_mnn_string **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "A container is required");
    require(
        index <
            reinterpret_cast<const std::vector<std::string> *>(self)->size(),
        "Vector index is out of range", AILO_OUT_OF_RANGE);
    *out = reinterpret_cast<ailo_mnn_string *>(new std::string(
        (*reinterpret_cast<const std::vector<std::string> *>(self))[index]));
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_vector_string_set(ailo_mnn_vector_string *self, size_t index,
                           const ailo_mnn_string *element, ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(self, "A container is required");
    require(element, "element is required");
    require(
        index <
            reinterpret_cast<const std::vector<std::string> *>(self)->size(),
        "Vector index is out of range", AILO_OUT_OF_RANGE);
    (*reinterpret_cast<std::vector<std::string> *>(self))[index] =
        *reinterpret_cast<const std::string *>(element);
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_shared_ptr_express_executor_runtime_manager_new(
    ailo_mnn_shared_ptr_express_executor_runtime_manager **out,
    ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    *out = reinterpret_cast<
        ailo_mnn_shared_ptr_express_executor_runtime_manager *>(
        new std::shared_ptr<MNN::Express::Executor::RuntimeManager>{});
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_shared_ptr_express_executor_runtime_manager_free(
    ailo_mnn_shared_ptr_express_executor_runtime_manager *self,
    ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    delete reinterpret_cast<
        std::shared_ptr<MNN::Express::Executor::RuntimeManager> *>(self);
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_shared_ptr_express_executor_runtime_manager_copy(
    const ailo_mnn_shared_ptr_express_executor_runtime_manager *self,
    ailo_mnn_shared_ptr_express_executor_runtime_manager **out,
    ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "A container is required");
    *out = reinterpret_cast<
        ailo_mnn_shared_ptr_express_executor_runtime_manager *>(
        new std::shared_ptr<MNN::Express::Executor::RuntimeManager>(
            *reinterpret_cast<const std::shared_ptr<
                MNN::Express::Executor::RuntimeManager> *>(self)));
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_shared_ptr_express_executor_runtime_manager_get(
    const ailo_mnn_shared_ptr_express_executor_runtime_manager *self,
    ailo_mnn_express_executor_runtime_manager **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "A container is required");
    *out = reinterpret_cast<ailo_mnn_express_executor_runtime_manager *>(
        reinterpret_cast<
            const std::shared_ptr<MNN::Express::Executor::RuntimeManager> *>(
            self)
            ->get());
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_shared_ptr_express_executor_runtime_manager_adopt(
    ailo_mnn_express_executor_runtime_manager **source,
    ailo_mnn_shared_ptr_express_executor_runtime_manager **out,
    ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(source && *source, "An owned handle is required");
    auto owner = std::make_shared<std::unique_ptr<
        MNN::Express::Executor::RuntimeManager,
        decltype(&MNN::Express::Executor::RuntimeManager::destroy)>>(
        nullptr, &MNN::Express::Executor::RuntimeManager::destroy);
    auto native =
        reinterpret_cast<MNN::Express::Executor::RuntimeManager *>(*source);
    auto shared = std::make_unique<
        std::shared_ptr<MNN::Express::Executor::RuntimeManager>>(owner, native);
    owner->reset(native);
    *source = nullptr;
    *out = reinterpret_cast<
        ailo_mnn_shared_ptr_express_executor_runtime_manager *>(
        shared.release());
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_shared_ptr_express_optimizer_new(
    ailo_mnn_shared_ptr_express_optimizer **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    *out = reinterpret_cast<ailo_mnn_shared_ptr_express_optimizer *>(
        new std::shared_ptr<MNN::Express::Optimizer>{});
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_shared_ptr_express_optimizer_free(
    ailo_mnn_shared_ptr_express_optimizer *self, ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    delete reinterpret_cast<std::shared_ptr<MNN::Express::Optimizer> *>(self);
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_shared_ptr_express_optimizer_copy(
    const ailo_mnn_shared_ptr_express_optimizer *self,
    ailo_mnn_shared_ptr_express_optimizer **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "A container is required");
    *out = reinterpret_cast<ailo_mnn_shared_ptr_express_optimizer *>(
        new std::shared_ptr<MNN::Express::Optimizer>(
            *reinterpret_cast<const std::shared_ptr<MNN::Express::Optimizer> *>(
                self)));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_shared_ptr_express_optimizer_get(
    const ailo_mnn_shared_ptr_express_optimizer *self,
    ailo_mnn_express_optimizer **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "A container is required");
    *out = reinterpret_cast<ailo_mnn_express_optimizer *>(
        reinterpret_cast<const std::shared_ptr<MNN::Express::Optimizer> *>(self)
            ->get());
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_shared_ptr_express_optimizer_parameters_new(
    ailo_mnn_shared_ptr_express_optimizer_parameters **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    *out = reinterpret_cast<ailo_mnn_shared_ptr_express_optimizer_parameters *>(
        new std::shared_ptr<MNN::Express::Optimizer::Parameters>{});
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_shared_ptr_express_optimizer_parameters_free(
    ailo_mnn_shared_ptr_express_optimizer_parameters *self, ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    delete reinterpret_cast<
        std::shared_ptr<MNN::Express::Optimizer::Parameters> *>(self);
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_shared_ptr_express_optimizer_parameters_copy(
    const ailo_mnn_shared_ptr_express_optimizer_parameters *self,
    ailo_mnn_shared_ptr_express_optimizer_parameters **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "A container is required");
    *out = reinterpret_cast<ailo_mnn_shared_ptr_express_optimizer_parameters *>(
        new std::shared_ptr<MNN::Express::Optimizer::Parameters>(
            *reinterpret_cast<
                const std::shared_ptr<MNN::Express::Optimizer::Parameters> *>(
                self)));
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_shared_ptr_express_optimizer_parameters_get(
    const ailo_mnn_shared_ptr_express_optimizer_parameters *self,
    ailo_mnn_express_optimizer_parameters **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "A container is required");
    *out = reinterpret_cast<ailo_mnn_express_optimizer_parameters *>(
        reinterpret_cast<
            const std::shared_ptr<MNN::Express::Optimizer::Parameters> *>(self)
            ->get());
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_shared_ptr_express_optimizer_parameters_adopt(
    ailo_mnn_express_optimizer_parameters **source,
    ailo_mnn_shared_ptr_express_optimizer_parameters **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(source && *source, "An owned handle is required");
    auto owner = std::make_shared<
        std::unique_ptr<MNN::Express::Optimizer::Parameters>>();
    auto native =
        reinterpret_cast<MNN::Express::Optimizer::Parameters *>(*source);
    auto shared =
        std::make_unique<std::shared_ptr<MNN::Express::Optimizer::Parameters>>(
            owner, native);
    owner->reset(native);
    *source = nullptr;
    *out = reinterpret_cast<ailo_mnn_shared_ptr_express_optimizer_parameters *>(
        shared.release());
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_shared_ptr_express_variable_new(
    ailo_mnn_shared_ptr_express_variable **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    *out = reinterpret_cast<ailo_mnn_shared_ptr_express_variable *>(
        new std::shared_ptr<MNN::Express::Variable>{});
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_shared_ptr_express_variable_free(
    ailo_mnn_shared_ptr_express_variable *self, ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    delete reinterpret_cast<std::shared_ptr<MNN::Express::Variable> *>(self);
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_shared_ptr_express_variable_copy(
    const ailo_mnn_shared_ptr_express_variable *self,
    ailo_mnn_shared_ptr_express_variable **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "A container is required");
    *out = reinterpret_cast<ailo_mnn_shared_ptr_express_variable *>(
        new std::shared_ptr<MNN::Express::Variable>(
            *reinterpret_cast<const std::shared_ptr<MNN::Express::Variable> *>(
                self)));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_shared_ptr_express_variable_get(
    const ailo_mnn_shared_ptr_express_variable *self,
    ailo_mnn_express_variable **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "A container is required");
    *out = reinterpret_cast<ailo_mnn_express_variable *>(
        reinterpret_cast<const std::shared_ptr<MNN::Express::Variable> *>(self)
            ->get());
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_vector_int_new(ailo_mnn_vector_int **out,
                                                    ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    *out = reinterpret_cast<ailo_mnn_vector_int *>(new std::vector<int>{});
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_vector_int_free(ailo_mnn_vector_int *self,
                                                     ailo_error *error) {
  return ailo::client::boundary(
      error, [&] { delete reinterpret_cast<std::vector<int> *>(self); });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_vector_int_size(
    const ailo_mnn_vector_int *self, size_t *out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "A container is required");
    *out = reinterpret_cast<const std::vector<int> *>(self)->size();
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_vector_int_clear(ailo_mnn_vector_int *self,
                                                      ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(self, "A container is required");
    reinterpret_cast<std::vector<int> *>(self)->clear();
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_vector_int_push(ailo_mnn_vector_int *self,
                                                     int element,
                                                     ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(self, "A container is required");
    reinterpret_cast<std::vector<int> *>(self)->push_back(
        static_cast<int>(element));
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_vector_int_get(const ailo_mnn_vector_int *self, size_t index, int *out,
                        ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "A container is required");
    require(index < reinterpret_cast<const std::vector<int> *>(self)->size(),
            "Vector index is out of range", AILO_OUT_OF_RANGE);
    *out = static_cast<int>(
        (*reinterpret_cast<const std::vector<int> *>(self))[index]);
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_vector_int_set(ailo_mnn_vector_int *self,
                                                    size_t index, int element,
                                                    ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(self, "A container is required");
    require(index < reinterpret_cast<const std::vector<int> *>(self)->size(),
            "Vector index is out of range", AILO_OUT_OF_RANGE);
    (*reinterpret_cast<std::vector<int> *>(self))[index] =
        static_cast<int>(element);
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_vector_int_data(
    const ailo_mnn_vector_int *self, const int **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "A container is required");
    *out = reinterpret_cast<const std::vector<int> *>(self)->data();
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_pair_shared_ptr_express_expr_int_new(
    ailo_mnn_pair_shared_ptr_express_expr_int **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    *out = reinterpret_cast<ailo_mnn_pair_shared_ptr_express_expr_int *>(
        new std::pair<std::shared_ptr<MNN::Express::Expr>, int>{});
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_pair_shared_ptr_express_expr_int_free(
    ailo_mnn_pair_shared_ptr_express_expr_int *self, ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    delete reinterpret_cast<
        std::pair<std::shared_ptr<MNN::Express::Expr>, int> *>(self);
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_pair_shared_ptr_express_expr_int_first(
    const ailo_mnn_pair_shared_ptr_express_expr_int *self,
    ailo_mnn_shared_ptr_express_expr **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "A container is required");
    *out = reinterpret_cast<ailo_mnn_shared_ptr_express_expr *>(
        new std::shared_ptr<MNN::Express::Expr>(
            reinterpret_cast<
                const std::pair<std::shared_ptr<MNN::Express::Expr>, int> *>(
                self)
                ->first));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_pair_shared_ptr_express_expr_int_second(
    const ailo_mnn_pair_shared_ptr_express_expr_int *self, int *out,
    ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "A container is required");
    *out = static_cast<int>(
        reinterpret_cast<
            const std::pair<std::shared_ptr<MNN::Express::Expr>, int> *>(self)
            ->second);
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_map_string_express_varp_new(
    ailo_mnn_map_string_express_varp **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    *out = reinterpret_cast<ailo_mnn_map_string_express_varp *>(
        new std::map<std::string, MNN::Express::VARP>{});
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_map_string_express_varp_free(
    ailo_mnn_map_string_express_varp *self, ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    delete reinterpret_cast<std::map<std::string, MNN::Express::VARP> *>(self);
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_map_string_express_varp_size(
    const ailo_mnn_map_string_express_varp *self, size_t *out,
    ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "A container is required");
    *out = reinterpret_cast<const std::map<std::string, MNN::Express::VARP> *>(
               self)
               ->size();
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_map_string_express_varp_clear(
    ailo_mnn_map_string_express_varp *self, ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(self, "A container is required");
    reinterpret_cast<std::map<std::string, MNN::Express::VARP> *>(self)
        ->clear();
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_map_string_express_varp_put(
    ailo_mnn_map_string_express_varp *self, const ailo_mnn_string *key,
    const ailo_mnn_express_varp *element, ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(self, "A container is required");
    require(key, "key is required");
    require(element, "element is required");
    reinterpret_cast<std::map<std::string, MNN::Express::VARP> *>(self)
        ->insert_or_assign(
            *reinterpret_cast<const std::string *>(key),
            *reinterpret_cast<const MNN::Express::VARP *>(element));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_map_string_express_varp_get(
    const ailo_mnn_map_string_express_varp *self, const ailo_mnn_string *key,
    ailo_mnn_express_varp **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "A container is required");
    require(key, "key is required");
    auto match =
        reinterpret_cast<const std::map<std::string, MNN::Express::VARP> *>(
            self)
            ->find(*reinterpret_cast<const std::string *>(key));
    require(
        match !=
            reinterpret_cast<const std::map<std::string, MNN::Express::VARP> *>(
                self)
                ->end(),
        "Map key is absent", AILO_NOT_FOUND);
    *out = reinterpret_cast<ailo_mnn_express_varp *>(
        new MNN::Express::VARP(match->second));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_map_string_express_varp_key(
    const ailo_mnn_map_string_express_varp *self, size_t index,
    ailo_mnn_string **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "A container is required");
    require(
        index <
            reinterpret_cast<const std::map<std::string, MNN::Express::VARP> *>(
                self)
                ->size(),
        "Map index is out of range", AILO_OUT_OF_RANGE);
    auto match = std::next(
        reinterpret_cast<const std::map<std::string, MNN::Express::VARP> *>(
            self)
            ->begin(),
        index);
    *out = reinterpret_cast<ailo_mnn_string *>(new std::string(match->first));
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_pair_map_string_express_varp_map_string_express_varp_new(
    ailo_mnn_pair_map_string_express_varp_map_string_express_varp **out,
    ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    *out = reinterpret_cast<
        ailo_mnn_pair_map_string_express_varp_map_string_express_varp *>(
        new std::pair<std::map<std::string, MNN::Express::VARP>,
                      std::map<std::string, MNN::Express::VARP>>{});
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_pair_map_string_express_varp_map_string_express_varp_free(
    ailo_mnn_pair_map_string_express_varp_map_string_express_varp *self,
    ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    delete reinterpret_cast<
        std::pair<std::map<std::string, MNN::Express::VARP>,
                  std::map<std::string, MNN::Express::VARP>> *>(self);
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_pair_map_string_express_varp_map_string_express_varp_first(
    const ailo_mnn_pair_map_string_express_varp_map_string_express_varp *self,
    ailo_mnn_map_string_express_varp **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "A container is required");
    *out = reinterpret_cast<ailo_mnn_map_string_express_varp *>(
        new std::map<std::string, MNN::Express::VARP>(
            reinterpret_cast<
                const std::pair<std::map<std::string, MNN::Express::VARP>,
                                std::map<std::string, MNN::Express::VARP>> *>(
                self)
                ->first));
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_pair_map_string_express_varp_map_string_express_varp_second(
    const ailo_mnn_pair_map_string_express_varp_map_string_express_varp *self,
    ailo_mnn_map_string_express_varp **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "A container is required");
    *out = reinterpret_cast<ailo_mnn_map_string_express_varp *>(
        new std::map<std::string, MNN::Express::VARP>(
            reinterpret_cast<
                const std::pair<std::map<std::string, MNN::Express::VARP>,
                                std::map<std::string, MNN::Express::VARP>> *>(
                self)
                ->second));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_vector_signed_char_new(
    ailo_mnn_vector_signed_char **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    *out = reinterpret_cast<ailo_mnn_vector_signed_char *>(
        new std::vector<int8_t>{});
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_vector_signed_char_free(
    ailo_mnn_vector_signed_char *self, ailo_error *error) {
  return ailo::client::boundary(
      error, [&] { delete reinterpret_cast<std::vector<int8_t> *>(self); });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_vector_signed_char_size(
    const ailo_mnn_vector_signed_char *self, size_t *out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "A container is required");
    *out = reinterpret_cast<const std::vector<int8_t> *>(self)->size();
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_vector_signed_char_clear(
    ailo_mnn_vector_signed_char *self, ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(self, "A container is required");
    reinterpret_cast<std::vector<int8_t> *>(self)->clear();
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_vector_signed_char_push(
    ailo_mnn_vector_signed_char *self, signed char element, ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(self, "A container is required");
    reinterpret_cast<std::vector<int8_t> *>(self)->push_back(
        static_cast<int8_t>(element));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_vector_signed_char_get(
    const ailo_mnn_vector_signed_char *self, size_t index, signed char *out,
    ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "A container is required");
    require(index < reinterpret_cast<const std::vector<int8_t> *>(self)->size(),
            "Vector index is out of range", AILO_OUT_OF_RANGE);
    *out = static_cast<signed char>(
        (*reinterpret_cast<const std::vector<int8_t> *>(self))[index]);
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_vector_signed_char_set(ailo_mnn_vector_signed_char *self, size_t index,
                                signed char element, ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(self, "A container is required");
    require(index < reinterpret_cast<const std::vector<int8_t> *>(self)->size(),
            "Vector index is out of range", AILO_OUT_OF_RANGE);
    (*reinterpret_cast<std::vector<int8_t> *>(self))[index] =
        static_cast<int8_t>(element);
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_vector_signed_char_data(const ailo_mnn_vector_signed_char *self,
                                 const signed char **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "A container is required");
    *out = reinterpret_cast<const std::vector<int8_t> *>(self)->data();
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_vector_float_new(ailo_mnn_vector_float **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    *out = reinterpret_cast<ailo_mnn_vector_float *>(new std::vector<float>{});
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_vector_float_free(ailo_mnn_vector_float *self, ailo_error *error) {
  return ailo::client::boundary(
      error, [&] { delete reinterpret_cast<std::vector<float> *>(self); });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_vector_float_size(
    const ailo_mnn_vector_float *self, size_t *out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "A container is required");
    *out = reinterpret_cast<const std::vector<float> *>(self)->size();
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_vector_float_clear(ailo_mnn_vector_float *self, ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(self, "A container is required");
    reinterpret_cast<std::vector<float> *>(self)->clear();
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_vector_float_push(
    ailo_mnn_vector_float *self, float element, ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(self, "A container is required");
    reinterpret_cast<std::vector<float> *>(self)->push_back(
        static_cast<float>(element));
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_vector_float_get(const ailo_mnn_vector_float *self, size_t index,
                          float *out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "A container is required");
    require(index < reinterpret_cast<const std::vector<float> *>(self)->size(),
            "Vector index is out of range", AILO_OUT_OF_RANGE);
    *out = static_cast<float>(
        (*reinterpret_cast<const std::vector<float> *>(self))[index]);
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_vector_float_set(ailo_mnn_vector_float *self, size_t index,
                          float element, ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(self, "A container is required");
    require(index < reinterpret_cast<const std::vector<float> *>(self)->size(),
            "Vector index is out of range", AILO_OUT_OF_RANGE);
    (*reinterpret_cast<std::vector<float> *>(self))[index] =
        static_cast<float>(element);
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_vector_float_data(
    const ailo_mnn_vector_float *self, const float **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "A container is required");
    *out = reinterpret_cast<const std::vector<float> *>(self)->data();
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_vector_ailo_i32_new(
    ailo_mnn_vector_ailo_i32 **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    *out = reinterpret_cast<ailo_mnn_vector_ailo_i32 *>(
        new std::vector<int32_t>{});
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_vector_ailo_i32_free(
    ailo_mnn_vector_ailo_i32 *self, ailo_error *error) {
  return ailo::client::boundary(
      error, [&] { delete reinterpret_cast<std::vector<int32_t> *>(self); });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_vector_ailo_i32_size(
    const ailo_mnn_vector_ailo_i32 *self, size_t *out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "A container is required");
    *out = reinterpret_cast<const std::vector<int32_t> *>(self)->size();
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_vector_ailo_i32_clear(
    ailo_mnn_vector_ailo_i32 *self, ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(self, "A container is required");
    reinterpret_cast<std::vector<int32_t> *>(self)->clear();
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_vector_ailo_i32_push(
    ailo_mnn_vector_ailo_i32 *self, ailo_i32 element, ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(self, "A container is required");
    reinterpret_cast<std::vector<int32_t> *>(self)->push_back(
        static_cast<int32_t>(element));
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_vector_ailo_i32_get(const ailo_mnn_vector_ailo_i32 *self, size_t index,
                             ailo_i32 *out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "A container is required");
    require(index <
                reinterpret_cast<const std::vector<int32_t> *>(self)->size(),
            "Vector index is out of range", AILO_OUT_OF_RANGE);
    *out = static_cast<ailo_i32>(
        (*reinterpret_cast<const std::vector<int32_t> *>(self))[index]);
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_vector_ailo_i32_set(ailo_mnn_vector_ailo_i32 *self, size_t index,
                             ailo_i32 element, ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(self, "A container is required");
    require(index <
                reinterpret_cast<const std::vector<int32_t> *>(self)->size(),
            "Vector index is out of range", AILO_OUT_OF_RANGE);
    (*reinterpret_cast<std::vector<int32_t> *>(self))[index] =
        static_cast<int32_t>(element);
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_vector_ailo_i32_data(const ailo_mnn_vector_ailo_i32 *self,
                              const ailo_i32 **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "A container is required");
    *out = reinterpret_cast<const std::vector<int32_t> *>(self)->data();
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_pair_void_const_ptr_size_t_new(
    ailo_mnn_pair_void_const_ptr_size_t **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    *out = reinterpret_cast<ailo_mnn_pair_void_const_ptr_size_t *>(
        new std::pair<const void *, size_t>{});
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_pair_void_const_ptr_size_t_free(
    ailo_mnn_pair_void_const_ptr_size_t *self, ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    delete reinterpret_cast<std::pair<const void *, size_t> *>(self);
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_pair_void_const_ptr_size_t_first(
    const ailo_mnn_pair_void_const_ptr_size_t *self, const void **out,
    ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "A container is required");
    *out = reinterpret_cast<const void *>(
        reinterpret_cast<const std::pair<const void *, size_t> *>(self)->first);
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_pair_void_const_ptr_size_t_second(
    const ailo_mnn_pair_void_const_ptr_size_t *self, size_t *out,
    ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "A container is required");
    *out = static_cast<size_t>(
        reinterpret_cast<const std::pair<const void *, size_t> *>(self)
            ->second);
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_map_string_tensor_ptr_new(
    ailo_mnn_map_string_tensor_ptr **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    *out = reinterpret_cast<ailo_mnn_map_string_tensor_ptr *>(
        new std::map<std::string, MNN::Tensor *>{});
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_map_string_tensor_ptr_free(
    ailo_mnn_map_string_tensor_ptr *self, ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    delete reinterpret_cast<std::map<std::string, MNN::Tensor *> *>(self);
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_map_string_tensor_ptr_size(const ailo_mnn_map_string_tensor_ptr *self,
                                    size_t *out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "A container is required");
    *out = reinterpret_cast<const std::map<std::string, MNN::Tensor *> *>(self)
               ->size();
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_map_string_tensor_ptr_clear(
    ailo_mnn_map_string_tensor_ptr *self, ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(self, "A container is required");
    reinterpret_cast<std::map<std::string, MNN::Tensor *> *>(self)->clear();
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_map_string_tensor_ptr_put(
    ailo_mnn_map_string_tensor_ptr *self, const ailo_mnn_string *key,
    ailo_mnn_tensor *element, ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(self, "A container is required");
    require(key, "key is required");
    reinterpret_cast<std::map<std::string, MNN::Tensor *> *>(self)
        ->insert_or_assign(*reinterpret_cast<const std::string *>(key),
                           reinterpret_cast<MNN::Tensor *>(element));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_map_string_tensor_ptr_get(
    const ailo_mnn_map_string_tensor_ptr *self, const ailo_mnn_string *key,
    ailo_mnn_tensor **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "A container is required");
    require(key, "key is required");
    auto match =
        reinterpret_cast<const std::map<std::string, MNN::Tensor *> *>(self)
            ->find(*reinterpret_cast<const std::string *>(key));
    require(
        match !=
            reinterpret_cast<const std::map<std::string, MNN::Tensor *> *>(self)
                ->end(),
        "Map key is absent", AILO_NOT_FOUND);
    *out = reinterpret_cast<ailo_mnn_tensor *>(match->second);
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_map_string_tensor_ptr_key(
    const ailo_mnn_map_string_tensor_ptr *self, size_t index,
    ailo_mnn_string **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "A container is required");
    require(
        index <
            reinterpret_cast<const std::map<std::string, MNN::Tensor *> *>(self)
                ->size(),
        "Map index is out of range", AILO_OUT_OF_RANGE);
    auto match = std::next(
        reinterpret_cast<const std::map<std::string, MNN::Tensor *> *>(self)
            ->begin(),
        index);
    *out = reinterpret_cast<ailo_mnn_string *>(new std::string(match->first));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_vector_express_variable_info_new(
    ailo_mnn_vector_express_variable_info **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    *out = reinterpret_cast<ailo_mnn_vector_express_variable_info *>(
        new std::vector<MNN::Express::Variable::Info>{});
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_vector_express_variable_info_free(
    ailo_mnn_vector_express_variable_info *self, ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    delete reinterpret_cast<std::vector<MNN::Express::Variable::Info> *>(self);
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_vector_express_variable_info_size(
    const ailo_mnn_vector_express_variable_info *self, size_t *out,
    ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "A container is required");
    *out = reinterpret_cast<const std::vector<MNN::Express::Variable::Info> *>(
               self)
               ->size();
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_vector_express_variable_info_clear(
    ailo_mnn_vector_express_variable_info *self, ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(self, "A container is required");
    reinterpret_cast<std::vector<MNN::Express::Variable::Info> *>(self)
        ->clear();
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_vector_express_variable_info_push(
    ailo_mnn_vector_express_variable_info *self,
    const ailo_mnn_express_variable_info *element, ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(self, "A container is required");
    require(element, "element is required");
    reinterpret_cast<std::vector<MNN::Express::Variable::Info> *>(self)
        ->push_back(
            *reinterpret_cast<const MNN::Express::Variable::Info *>(element));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_vector_express_variable_info_get(
    const ailo_mnn_vector_express_variable_info *self, size_t index,
    ailo_mnn_express_variable_info **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "A container is required");
    require(
        index <
            reinterpret_cast<const std::vector<MNN::Express::Variable::Info> *>(
                self)
                ->size(),
        "Vector index is out of range", AILO_OUT_OF_RANGE);
    *out = reinterpret_cast<
        ailo_mnn_express_variable_info *>(new MNN::Express::Variable::Info(
        (*reinterpret_cast<const std::vector<MNN::Express::Variable::Info> *>(
            self))[index]));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_vector_express_variable_info_set(
    ailo_mnn_vector_express_variable_info *self, size_t index,
    const ailo_mnn_express_variable_info *element, ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(self, "A container is required");
    require(element, "element is required");
    require(
        index <
            reinterpret_cast<const std::vector<MNN::Express::Variable::Info> *>(
                self)
                ->size(),
        "Vector index is out of range", AILO_OUT_OF_RANGE);
    (*reinterpret_cast<std::vector<MNN::Express::Variable::Info> *>(
        self))[index] =
        *reinterpret_cast<const MNN::Express::Variable::Info *>(element);
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_map_string_string_new(
    ailo_mnn_map_string_string **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    *out = reinterpret_cast<ailo_mnn_map_string_string *>(
        new std::map<std::string, std::string>{});
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_map_string_string_free(
    ailo_mnn_map_string_string *self, ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    delete reinterpret_cast<std::map<std::string, std::string> *>(self);
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_map_string_string_size(
    const ailo_mnn_map_string_string *self, size_t *out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "A container is required");
    *out = reinterpret_cast<const std::map<std::string, std::string> *>(self)
               ->size();
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_map_string_string_clear(
    ailo_mnn_map_string_string *self, ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(self, "A container is required");
    reinterpret_cast<std::map<std::string, std::string> *>(self)->clear();
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_map_string_string_put(
    ailo_mnn_map_string_string *self, const ailo_mnn_string *key,
    const ailo_mnn_string *element, ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    require(self, "A container is required");
    require(key, "key is required");
    require(element, "element is required");
    reinterpret_cast<std::map<std::string, std::string> *>(self)
        ->insert_or_assign(*reinterpret_cast<const std::string *>(key),
                           *reinterpret_cast<const std::string *>(element));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_map_string_string_get(
    const ailo_mnn_map_string_string *self, const ailo_mnn_string *key,
    ailo_mnn_string **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "A container is required");
    require(key, "key is required");
    auto match =
        reinterpret_cast<const std::map<std::string, std::string> *>(self)
            ->find(*reinterpret_cast<const std::string *>(key));
    require(
        match !=
            reinterpret_cast<const std::map<std::string, std::string> *>(self)
                ->end(),
        "Map key is absent", AILO_NOT_FOUND);
    *out = reinterpret_cast<ailo_mnn_string *>(new std::string(match->second));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_map_string_string_key(
    const ailo_mnn_map_string_string *self, size_t index, ailo_mnn_string **out,
    ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "A container is required");
    require(
        index <
            reinterpret_cast<const std::map<std::string, std::string> *>(self)
                ->size(),
        "Map index is out of range", AILO_OUT_OF_RANGE);
    auto match = std::next(
        reinterpret_cast<const std::map<std::string, std::string> *>(self)
            ->begin(),
        index);
    *out = reinterpret_cast<ailo_mnn_string *>(new std::string(match->first));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_string_new(const char *bytes,
                                                size_t length,
                                                ailo_mnn_string **out,
                                                ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(bytes || !length, "String bytes are required");
    *out = reinterpret_cast<ailo_mnn_string *>(
        new std::string(bytes ? bytes : "", length));
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_string_data(const ailo_mnn_string *self,
                                                 const char **out,
                                                 ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "A string is required");
    *out = reinterpret_cast<const std::string *>(self)->data();
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_string_size(const ailo_mnn_string *self,
                                                 size_t *out,
                                                 ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    require(self, "A string is required");
    *out = reinterpret_cast<const std::string *>(self)->size();
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_string_free(ailo_mnn_string *self,
                                                 ailo_error *error) {
  return ailo::client::boundary(
      error, [&] { delete reinterpret_cast<std::string *>(self); });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_tensor_callback_op_info_new(
    ailo_mnn_tensor_callback_op_info_fn function, void *user,
    ailo_mnn_tensor_callback_op_info **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    auto value = std::make_unique<std::function<bool(
        const std::vector<MNN::Tensor *> &, const MNN::OperatorInfo *)>>();
    if (function)
      *value = [function, user](const std::vector<MNN::Tensor *> &arg1,
                                const MNN::OperatorInfo *arg2) noexcept {
        try {
          return function(user,
                          reinterpret_cast<const ailo_mnn_vector_tensor_ptr *>(
                              &arg1),
                          reinterpret_cast<const ailo_mnn_operator_info *>(
                              arg2)) != 0;
        } catch (...) {
          return false;
        }
      };
    *out =
        reinterpret_cast<ailo_mnn_tensor_callback_op_info *>(value.release());
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_tensor_callback_op_info_free(
    ailo_mnn_tensor_callback_op_info *self, ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    delete reinterpret_cast<std::function<bool(
        const std::vector<MNN::Tensor *> &, const MNN::OperatorInfo *)> *>(
        self);
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_expr_callback_new(ailo_mnn_expr_callback_fn function, void *user,
                           ailo_mnn_expr_callback **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    auto value = std::make_unique<
        std::function<bool(std::shared_ptr<MNN::Express::Expr>)>>();
    if (function)
      *value = [function,
                user](std::shared_ptr<MNN::Express::Expr> arg1) noexcept {
        try {
          return function(
                     user,
                     reinterpret_cast<const ailo_mnn_shared_ptr_express_expr *>(
                         &arg1)) != 0;
        } catch (...) {
          return false;
        }
      };
    *out = reinterpret_cast<ailo_mnn_expr_callback *>(value.release());
  });
}

AILO_MNN_PUBLIC ailo_status
ailo_mnn_expr_callback_free(ailo_mnn_expr_callback *self, ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    delete reinterpret_cast<
        std::function<bool(std::shared_ptr<MNN::Express::Expr>)> *>(self);
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_expr_callback_index_new(
    ailo_mnn_expr_callback_index_fn function, void *user,
    ailo_mnn_expr_callback_index **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    auto value = std::make_unique<
        std::function<bool(std::shared_ptr<MNN::Express::Expr>, int)>>();
    if (function)
      *value = [function, user](std::shared_ptr<MNN::Express::Expr> arg1,
                                int arg2) noexcept {
        try {
          return function(
                     user,
                     reinterpret_cast<const ailo_mnn_shared_ptr_express_expr *>(
                         &arg1),
                     static_cast<int>(arg2)) != 0;
        } catch (...) {
          return false;
        }
      };
    *out = reinterpret_cast<ailo_mnn_expr_callback_index *>(value.release());
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_expr_callback_index_free(
    ailo_mnn_expr_callback_index *self, ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    delete reinterpret_cast<
        std::function<bool(std::shared_ptr<MNN::Express::Expr>, int)> *>(self);
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_tensor_callback_op_name_new(
    ailo_mnn_tensor_callback_op_name_fn function, void *user,
    ailo_mnn_tensor_callback_op_name **out, ailo_error *error) {
  if (out)
    *out = {};
  return ailo::client::boundary(error, [&] {
    require(out, "An output is required");
    auto value = std::make_unique<std::function<bool(
        const std::vector<MNN::Tensor *> &, const std::string &)>>();
    if (function)
      *value = [function, user](const std::vector<MNN::Tensor *> &arg1,
                                const std::string &arg2) noexcept {
        try {
          return function(user,
                          reinterpret_cast<const ailo_mnn_vector_tensor_ptr *>(
                              &arg1),
                          reinterpret_cast<const ailo_mnn_string *>(&arg2)) !=
                 0;
        } catch (...) {
          return false;
        }
      };
    *out =
        reinterpret_cast<ailo_mnn_tensor_callback_op_name *>(value.release());
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_tensor_callback_op_name_free(
    ailo_mnn_tensor_callback_op_name *self, ailo_error *error) {
  return ailo::client::boundary(error, [&] {
    delete reinterpret_cast<std::function<bool(
        const std::vector<MNN::Tensor *> &, const std::string &)> *>(self);
  });
}
