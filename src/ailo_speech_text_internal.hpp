/* Copyright 2026 C89 Systems AB. SPDX-License-Identifier: MIT. */
#pragma once

#include <cstdint>
#include <string_view>

namespace ailo::speech {

// Han, kana and Thai commonly have several words per space-delimited run.
inline bool starts_unspaced(std::string_view text) {
  if (text.empty())
    return false;
  const auto lead = static_cast<unsigned char>(text.front());
  const unsigned width = lead >= 0xe0 && lead <= 0xef   ? 3
                         : lead >= 0xf0 && lead <= 0xf4 ? 4
                                                        : 0;
  if (!width || text.size() < width)
    return false;
  uint32_t scalar = lead & (0x7fU >> width);
  for (unsigned i = 1; i < width; ++i) {
    const auto byte = static_cast<unsigned char>(text[i]);
    if ((byte & 0xc0) != 0x80)
      return false;
    scalar = (scalar << 6) | (byte & 63U);
  }
  return (scalar >= 0x3040 && scalar <= 0x9fff) ||
         (scalar >= 0x20000 && scalar <= 0x323af) ||
         (scalar >= 0x0e00 && scalar <= 0x0e7f);
}

inline bool has_unspaced(std::string_view text) {
  for (size_t i = 0; i < text.size(); ++i)
    if (starts_unspaced(text.substr(i)))
      return true;
  return false;
}

} // namespace ailo::speech
