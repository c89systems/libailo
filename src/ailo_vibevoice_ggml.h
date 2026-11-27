/* Copyright 2026 C89 Systems AB. SPDX-License-Identifier: MIT. */
#ifndef AILO_VIBEVOICE_GGML_H
#define AILO_VIBEVOICE_GGML_H

/* The pinned dependency spells this qualifier with the C99 keyword in two
 * function pointer typedefs. The qualifier is immaterial to their ABI. */
#define restrict
#include <ggml-alloc.h>
#include <ggml-backend.h>
#include <ggml-cpu.h>
#include <ggml.h>
#include <gguf.h>
#include <llama.h>
#undef restrict

#endif
