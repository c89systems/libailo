/* Copyright 2026 C89 Systems AB. SPDX-License-Identifier: MIT. */
#pragma once
#include <sys/stat.h>

namespace ailo {
inline bool file_unchanged(const struct stat &before,
                           const struct stat &after) {
#if defined(__APPLE__)
  const auto &before_mtime = before.st_mtimespec,
             &after_mtime = after.st_mtimespec;
  const auto &before_ctime = before.st_ctimespec,
             &after_ctime = after.st_ctimespec;
#else
  const auto &before_mtime = before.st_mtim, &after_mtime = after.st_mtim;
  const auto &before_ctime = before.st_ctim, &after_ctime = after.st_ctim;
#endif
  return before.st_size == after.st_size &&
         before_mtime.tv_sec == after_mtime.tv_sec &&
         before_mtime.tv_nsec == after_mtime.tv_nsec &&
         before_ctime.tv_sec == after_ctime.tv_sec &&
         before_ctime.tv_nsec == after_ctime.tv_nsec;
}
} // namespace ailo
