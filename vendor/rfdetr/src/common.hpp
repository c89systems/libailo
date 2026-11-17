/* Derived from LocalAI rf-detr.cpp.
 * https://github.com/localai-org/rf-detr.cpp/blob/98d0f381b832ef08a608b65c7dd78db066ed8b9a/src/common.hpp
 * Copyright 2026 Ettore Di Giacinto <mudler@localai.io>.
 * SPDX-License-Identifier: Apache-2.0
 * Local modifications and attribution additions: Copyright 2026 C89 Systems AB.
 */
/* Modified by C89 Systems AB: scope logging to an operation, not a process.
 * Derived from LocalAI rf-detr.cpp, Apache-2.0; see ../IMPORT.md. */
#ifndef RFDETR_COMMON_HPP
#define RFDETR_COMMON_HPP

#include "rfdetr.h"

namespace rfdetr {
class log_scope {
    rfdetr_log_cb previous_callback;
    void* previous_user;
public:
    log_scope(rfdetr_log_cb callback, void* user);
    ~log_scope();
    log_scope(const log_scope&) = delete;
    log_scope& operator=(const log_scope&) = delete;
};
}

/* Internal helper used by every source file to emit a log message
 * via the registered callback. No-op if no callback is set.
 * Uses C++ linkage so it can be re-declared with `extern void ...`
 * in tests without needing to include this header. */
void rfdetr_internal_log(rfdetr_log_level lvl, const char* msg);

/* printf-style wrapper. Builds the string then dispatches. */
void rfdetr_logf(rfdetr_log_level lvl, const char* fmt, ...)
    __attribute__((format(printf, 2, 3)));

#endif
