#ifndef AILO_MODEL_H
#define AILO_MODEL_H
#include "ailo/artifact.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef ailo_artifact_progress ailo_model_progress;
/** SHA-256 is optional for GGUF. NULL entries omit individual checksums. With
 * split_shards, provide the first *-00001-of-NNNNN.gguf file; a failed download
 * may leave already-validated shards cached. */
typedef ailo_artifact_source ailo_model_source;

/** Resolve the primary path and validate options. Reads cwd/cache environment,
 * creates no files, makes no network requests. Returned string is owned;
 * release with ailo_string_free. Output is NULL on failure. */
ailo_status ailo_model_cache_path(const ailo_model_source *source,
                                  char **output, ailo_error *error);

/** Validate local/cached GGUF files or acquire explicitly permitted missing
 * files over verified HTTPS. Streams bytes through bounded buffers to an
 * exclusive partial file, checks header/size/checksum, then atomically
 * publishes without replacing an existing name. Maximum five HTTPS redirects.
 * No resume. Cache directories/files must be real directories/regular files,
 * not symlinks. Success returns an owned primary path; release with
 * ailo_string_free. Reserved .ailo-partial-<target-sha256>-<nonce> files left
 * by process death are removed on the next permitted download of that target,
 * under its lock. Header checks do not establish model architecture or
 * inference capability. */
ailo_status ailo_model_acquire(const ailo_model_source *source, char **output,
                               ailo_error *error);

#ifdef __cplusplus
}
#endif
#endif
