/* Derived from LocalAI rf-detr.cpp.
 * https://github.com/localai-org/rf-detr.cpp/blob/98d0f381b832ef08a608b65c7dd78db066ed8b9a/src/common.cpp
 * Copyright 2026 Ettore Di Giacinto <mudler@localai.io>.
 * SPDX-License-Identifier: Apache-2.0
 * Local modifications and attribution additions: Copyright 2026 C89 Systems AB.
 */
/* Modified by C89 Systems AB: eliminate shared callback ownership between contexts.
 * Derived from LocalAI rf-detr.cpp, Apache-2.0; see ../IMPORT.md. */
#include "common.hpp"

#include <cstdarg>
#include <cstdio>
#include <cstring>

namespace {

thread_local rfdetr_log_cb active_callback = nullptr;
thread_local void* active_user = nullptr;

}  // namespace

extern "C" const char* rfdetr_status_str(rfdetr_status s) {
    switch (s) {
        case RFDETR_OK:                  return "ok";
        case RFDETR_ERR_INVALID_ARG:     return "invalid argument";
        case RFDETR_ERR_FILE_NOT_FOUND:  return "file not found";
        case RFDETR_ERR_IO:              return "i/o error";
        case RFDETR_ERR_OUT_OF_MEMORY:   return "out of memory";
        case RFDETR_ERR_DECODE:          return "image decode error";
        case RFDETR_ERR_MODEL_FORMAT:    return "model format error";
        case RFDETR_ERR_MODEL_LOAD:      return "model load error";
        case RFDETR_ERR_INFERENCE:       return "inference error";
        case RFDETR_ERR_RESOURCE_LIMIT:  return "resource limit exceeded";
        case RFDETR_ERR_CANCELLED:       return "cancelled";
        case RFDETR_ERR_NOT_IMPLEMENTED: return "not implemented";
    }
    return "unknown error";
}

rfdetr::log_scope::log_scope(rfdetr_log_cb cb, void* user)
    : previous_callback(active_callback), previous_user(active_user) {
    // Scope nesting also preserves the owner across synchronous callback reentry.
    active_callback = cb;
    active_user = user;
}
rfdetr::log_scope::~log_scope() {
    active_callback = previous_callback;
    active_user = previous_user;
}

void rfdetr_internal_log(rfdetr_log_level lvl, const char* msg) {
    if (active_callback && msg) {
        active_callback(lvl, msg, active_user);
    }
}

void rfdetr_logf(rfdetr_log_level lvl, const char* fmt, ...) {
    char buf[1024];
    va_list ap;
    va_start(ap, fmt);
    int n = std::vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    if (n < 0) return;
    rfdetr_internal_log(lvl, buf);
}
