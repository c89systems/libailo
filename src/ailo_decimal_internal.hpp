/* Copyright 2026 C89 Systems AB. SPDX-License-Identifier: MIT. */
#pragma once
#include <string>

#if defined(__APPLE__)
#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <xlocale.h>
#else
#include <charconv>
#endif

namespace ailo {
#if defined(__APPLE__)
inline locale_t decimal_locale() {
  struct c_locale {
    locale_t value = newlocale(LC_NUMERIC_MASK, "C", nullptr);
    ~c_locale() {
      if (value)
        freelocale(value);
    }
  };
  static const c_locale locale;
  return locale.value;
}
#endif

inline bool parse_decimal(const std::string &text, double &value) {
#if defined(__APPLE__)
  // libc++ did not export floating-point from_chars until macOS 26.
  const auto locale = decimal_locale();
  if (!locale || text.empty() || text.front() == '+' ||
      text.find_first_not_of("0123456789.eE+-") != std::string::npos)
    return false;
  char *end = nullptr;
  errno = 0;
  value = strtod_l(text.c_str(), &end, locale);
  return end == text.c_str() + text.size() && (errno != ERANGE || value != 0);
#else
  const auto result =
      std::from_chars(text.data(), text.data() + text.size(), value);
  return result.ec == std::errc{} && result.ptr == text.data() + text.size();
#endif
}

inline size_t format_decimal(char *buffer, size_t size, double value) {
#if defined(__APPLE__)
  const auto locale = decimal_locale();
  if (!locale)
    return 0;
  const int written = snprintf_l(buffer, size, locale, "%.17g", value);
  return written > 0 && static_cast<size_t>(written) < size
             ? static_cast<size_t>(written)
             : 0;
#else
  const auto result = std::to_chars(buffer, buffer + size, value);
  return result.ec == std::errc{} ? static_cast<size_t>(result.ptr - buffer)
                                  : 0;
#endif
}
} // namespace ailo
