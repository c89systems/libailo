/* Copyright 2026 C89 Systems AB. SPDX-License-Identifier: MIT. */
#ifndef AILO_ARTIFACT_H
#define AILO_ARTIFACT_H
#include "ailo/base.h"

#ifdef __cplusplus
extern "C" {
#endif

/** Synchronous progress. Return zero to cancel. Files are numbered from 1;
 * total zero means unknown. Counts are per file/attempt. Validation and lock
 * waiting can also invoke the callback. Do not mutate the source in it. */
typedef int (*ailo_artifact_progress)(void *, unsigned int, unsigned int,
                                      ailo_u64 received, ailo_u64 total);

/** Choose a caller-owned local file or a Hugging Face repo/revision/filename
 * triple. All fields are borrowed during acquisition. Zero disables downloads.
 * The struct tag is shared with the GGUF model API. */
typedef struct ailo_model_source {
  const char
      *local_path;      /**< Relative paths resolve against the current cwd. */
  const char *repo;     /**< Hugging Face namespace/repository. */
  const char *revision; /**< Explicit revision. Prefer an immutable commit. */
  const char
      *filename; /**< Relative path, without traversal or .ailo- components. */
  const char *cache_root;    /**< Absolute override, then XDG_CACHE_HOME/ailo or
                                HOME/.cache/ailo. */
  const char *const *sha256; /**< One checksum per file. Generic remote
                                artifacts require one. */
  size_t sha256_count;       /**< Zero requires a NULL checksum array. */
  ailo_bool allow_download;  /**< Missing remote files may be downloaded. */
  ailo_bool split_shards;    /**< GGUF model API only. */
  const char
      *bearer_token;  /**< Explicit token, never forwarded across origins. */
  ailo_u64 max_bytes; /**< Per-file limit. Zero selects 32 GiB. */
  long connect_timeout_ms;   /**< Zero selects 15000 ms, also for publication
                                locks. */
  long transfer_timeout_ms;  /**< Zero selects 3600000 ms per attempt. */
  unsigned int max_attempts; /**< Zero selects 3 attempts. Maximum 6. */
  ailo_artifact_progress progress;
  void *user_data;
} ailo_artifact_source;

/** Resolve the path with the same cache namespace as GGUF models. No network
 * requests, directory creation or file checks. Free the result with
 * ailo_string_free. Output is NULL on failure. */
ailo_status ailo_artifact_cache_path(const ailo_artifact_source *, char **,
                                     ailo_error *);

/** Validate a local or cached file, or download a missing remote file over
 * verified HTTPS. A remote file requires SHA-256 even in offline mode. The
 * cache publishes complete files atomically and preserves existing entries.
 * Local files are validated in place. Free the result with ailo_string_free.
 * Use ailo_model_acquire for GGUF validation and split models. */
ailo_status ailo_artifact_acquire(const ailo_artifact_source *, char **,
                                  ailo_error *);

#ifdef __cplusplus
}
#endif
#endif
