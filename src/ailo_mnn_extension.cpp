/* Copyright 2026 C89 Systems AB. SPDX-License-Identifier: MIT. */
#include "ailo/mnn_extension.h"
#include "ailo_client_internal.hpp"
#include <MNN/expr/Module.hpp>
#include <MNN/expr/Optimizer.hpp>
#include <cstring>

#define AILO_MNN_PUBLIC extern "C" __attribute__((visibility("default")))

namespace {
using MNN::Express::Module;
using MNN::Express::Optimizer;
using MNN::Express::VARPS;
using parameters_ptr = std::shared_ptr<Optimizer::Parameters>;
using ailo::client::failure;

auto vectors(const VARPS &items) {
  return reinterpret_cast<const ailo_mnn_vector_express_varp *>(&items);
}

void checked(ailo_status status, const ailo_error &error) {
  if (status != AILO_OK)
    throw failure(status,
                  std::string(error.message,
                              strnlen(error.message, sizeof(error.message))));
}

class callback_module final : public Module {
  ailo_mnn_module_callbacks callbacks;

public:
  explicit callback_module(const ailo_mnn_module_callbacks &value)
      : callbacks(value) {}

  VARPS onForward(const VARPS &inputs) override {
    ailo_error error{};
    ailo_mnn_vector_express_varp *out = nullptr;
    const auto status =
        callbacks.forward(callbacks.user, vectors(inputs), &out, &error);
    std::unique_ptr<VARPS> owned(reinterpret_cast<VARPS *>(out));
    checked(status, error);
    // Module::forward indexes the first output. Reject a missing result
    // before returning through that native method.
    if (!owned || owned->empty())
      throw failure(AILO_INVALID_ARGUMENT,
                    "MNN module callback returned no outputs");
    return std::move(*owned);
  }

  Module *clone(CloneContext *context) const override {
    if (!callbacks.clone)
      return nullptr;
    ailo_error error{};
    ailo_mnn_express_module *out = nullptr;
    const auto status = callbacks.clone(
        callbacks.user,
        reinterpret_cast<ailo_mnn_express_module_clone_context *>(context),
        &out, &error);
    Module *clone = reinterpret_cast<Module *>(out);
    if (clone == this)
      throw failure(AILO_INVALID_ARGUMENT,
                    "MNN module clone must own another module");
    std::unique_ptr<Module> owned(clone);
    checked(status, error);
    return owned.release();
  }

protected:
  int onOptimize(MNN::Interpreter::SessionMode stage) override {
    if (!callbacks.optimize)
      return Module::onOptimize(stage);
    ailo_error error{};
    int result = 0;
    checked(callbacks.optimize(
                callbacks.user,
                static_cast<ailo_mnn_interpreter_session_mode>(stage), &result,
                &error),
            error);
    return result;
  }

  void onClearCache() override {
    if (callbacks.clear_cache) {
      ailo_error error{};
      checked(callbacks.clear_cache(callbacks.user, &error), error);
    }
  }
};

class callback_optimizer final : public Optimizer {
  ailo_mnn_optimizer_callbacks callbacks;

  static auto parameters_view(const parameters_ptr &value) {
    return reinterpret_cast<
        const ailo_mnn_shared_ptr_express_optimizer_parameters *>(&value);
  }

public:
  explicit callback_optimizer(const ailo_mnn_optimizer_callbacks &value)
      : callbacks(value) {}

  std::shared_ptr<Parameters> onGetParameters(const VARPS &outputs) override {
    if (!callbacks.parameters)
      return {};
    ailo_error error{};
    ailo_mnn_shared_ptr_express_optimizer_parameters *out = nullptr;
    const auto status =
        callbacks.parameters(callbacks.user, vectors(outputs), &out, &error);
    std::unique_ptr<parameters_ptr> owned(
        reinterpret_cast<parameters_ptr *>(out));
    checked(status, error);
    return owned ? std::move(*owned) : parameters_ptr{};
  }

  Cost onMeasure(const VARPS &outputs, parameters_ptr parameters) override {
    ailo_error error{};
    Cost cost{};
    checked(callbacks.measure(
                callbacks.user, vectors(outputs), parameters_view(parameters),
                reinterpret_cast<ailo_mnn_express_optimizer_cost *>(&cost),
                &error),
            error);
    return cost;
  }

  bool onExecute(const VARPS &outputs, parameters_ptr parameters) override {
    ailo_error error{};
    ailo_bool changed = 0;
    checked(callbacks.execute(callbacks.user, vectors(outputs),
                              parameters_view(parameters), &changed, &error),
            error);
    return changed != 0;
  }
};
} // namespace

AILO_MNN_PUBLIC ailo_status
ailo_mnn_express_module_new(const ailo_mnn_module_callbacks *callbacks,
                            ailo_mnn_express_module **out, ailo_error *error) {
  if (out)
    *out = nullptr;
  return ailo::client::boundary(error, [&] {
    if (!callbacks || !callbacks->forward || !out)
      throw failure(AILO_INVALID_ARGUMENT,
                    "MNN module output and forward callback are required");
    Module *module = new callback_module(*callbacks);
    *out = reinterpret_cast<ailo_mnn_express_module *>(module);
  });
}

AILO_MNN_PUBLIC ailo_status ailo_mnn_express_optimizer_new(
    const ailo_mnn_optimizer_callbacks *callbacks,
    ailo_mnn_express_optimizer **out, ailo_error *error) {
  if (out)
    *out = nullptr;
  return ailo::client::boundary(error, [&] {
    if (!callbacks || !callbacks->measure || !callbacks->execute || !out)
      throw failure(AILO_INVALID_ARGUMENT,
                    "MNN optimizer measure and execute callbacks are required");
    Optimizer *optimizer = new callback_optimizer(*callbacks);
    *out = reinterpret_cast<ailo_mnn_express_optimizer *>(optimizer);
  });
}
