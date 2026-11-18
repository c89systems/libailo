/* Copyright 2026 C89 Systems AB. SPDX-License-Identifier: MIT. */
#include "ailo_roboflow_internal.hpp"
#include <algorithm>
#include <array>

namespace ailo {
namespace roboflow {
void mask_rle(wire_json &out, const ailo_vision_detection &d,
              const std::function<void()> &checkpoint) {
  out.key("mask_format");
  out.string("rle");
  out.key("rle");
  out.object();
  out.key("size");
  out.array();
  out.number(d.mask_height);
  out.number(d.mask_width);
  out.end_array();
  out.key("counts");
  out.string_begin();
  char buffer[512];
  size_t used = 0, index = 0;
  int64_t previous[2] = {0, 0};
  const auto emit = [&](int64_t count) {
    // COCO compressed RLE: signed 5-bit groups and a two-run delta, starting
    // only at the fourth count. Pixels are visited by columns, zero run first.
    int64_t n = index > 2 ? count - previous[index % 2] : count;
    previous[index % 2] = count;
    ++index;
    bool more;
    do {
      unsigned c = static_cast<unsigned>(n & 31);
      n >>= 5;
      more = (c & 16) ? n != -1 : n != 0;
      if (more)
        c |= 32;
      buffer[used++] = static_cast<char>(c + 48);
      if (used == sizeof(buffer)) {
        out.string_chunk(buffer, used);
        used = 0;
      }
    } while (more);
  };
  bool foreground = false;
  int64_t run = 0;
  for (size_t x = 0; x < d.mask_width; ++x) {
    checkpoint();
    for (size_t y = 0; y < d.mask_height; ++y) {
      const bool bit = d.mask[y * d.mask_stride + x] != 0;
      if (bit != foreground) {
        emit(run);
        run = 0;
        foreground = bit;
      }
      ++run;
    }
  }
  emit(run);
  if (used)
    out.string_chunk(buffer, used);
  out.string_end();
  out.end_object();
}
void mask_polygon(wire_json &out, const ailo_vision_detection &d, size_t limit,
                  const std::function<void()> &checkpoint) {
  using point = std::array<int, 2>;
  const size_t w = d.mask_width, h = d.mask_height;
  if (!w || !h || w > SIZE_MAX / h || w * h > limit)
    throw client::failure(AILO_OUT_OF_RANGE,
                          "Polygon scratch exceeds its limit");
  std::vector<unsigned char> visited(w * h);
  std::vector<point> best, contour;
  const int dx[] = {1, 1, 0, -1, -1, -1, 0, 1};
  const int dy[] = {0, 1, 1, 1, 0, -1, -1, -1};
  const auto bit = [&](int x, int y) {
    return x >= 0 && y >= 0 && size_t(x) < w && size_t(y) < h &&
           d.mask[size_t(y) * d.mask_stride + size_t(x)];
  };
  const auto budget = [&](size_t extra) {
    const size_t available = (limit - w * h) / sizeof(point);
    if (best.capacity() > available ||
        contour.size() + extra > available - best.capacity())
      throw client::failure(AILO_OUT_OF_RANGE,
                            "Polygon contour exceeds its limit");
    if (contour.size() + extra > contour.capacity()) {
      const size_t room = available - best.capacity() - contour.capacity();
      const size_t growth = contour.capacity() > SIZE_MAX / 2
                                ? room
                                : std::max(size_t(8), contour.capacity() * 2);
      const size_t capacity = std::min(room, growth);
      if (capacity < contour.size() + extra)
        throw client::failure(AILO_OUT_OF_RANGE,
                              "Polygon contour growth exceeds its limit");
      contour.reserve(capacity);
    }
  };
  const auto straight = [](point a, point b, point c) {
    return int64_t(b[0] - a[0]) * (c[1] - b[1]) ==
               int64_t(b[1] - a[1]) * (c[0] - b[0]) &&
           int64_t(b[0] - a[0]) * (c[0] - b[0]) +
                   int64_t(b[1] - a[1]) * (c[1] - b[1]) >
               0;
  };
  // RETR_EXTERNAL excludes holes AND islands nested inside holes. Mark the
  // exterior background with a heap-backed scanline flood before tracing; a
  // boundary's orientation alone cannot distinguish a nested foreground island.
  const auto exterior = [&](int seed_x, int seed_y) {
    if (bit(seed_x, seed_y) ||
        (visited[size_t(seed_y) * w + size_t(seed_x)] & 2))
      return;
    budget(1);
    contour.push_back({seed_x, seed_y});
    while (!contour.empty()) {
      checkpoint();
      const auto seed = contour.back();
      contour.pop_back();
      const int row = seed[1];
      if (bit(seed[0], row) || (visited[size_t(row) * w + size_t(seed[0])] & 2))
        continue;
      int left = seed[0], right = seed[0];
      while (left > 0 && !bit(left - 1, row) &&
             !(visited[size_t(row) * w + size_t(left - 1)] & 2))
        --left;
      while (size_t(right + 1) < w && !bit(right + 1, row) &&
             !(visited[size_t(row) * w + size_t(right + 1)] & 2))
        ++right;
      bool above = false, below = false;
      for (int x = left; x <= right; ++x) {
        visited[size_t(row) * w + size_t(x)] |= 2;
        const bool a = row > 0 && !bit(x, row - 1) &&
                       !(visited[size_t(row - 1) * w + size_t(x)] & 2);
        const bool b = size_t(row + 1) < h && !bit(x, row + 1) &&
                       !(visited[size_t(row + 1) * w + size_t(x)] & 2);
        if (a && !above) {
          budget(1);
          contour.push_back({x, row - 1});
        }
        if (b && !below) {
          budget(1);
          contour.push_back({x, row + 1});
        }
        above = a;
        below = b;
      }
    }
  };
  for (size_t x = 0; x < w; ++x) {
    exterior(int(x), 0);
    exterior(int(x), int(h) - 1);
  }
  for (size_t y = 0; y < h; ++y) {
    exterior(0, int(y));
    exterior(int(w) - 1, int(y));
  }
  for (size_t y = 0; y < h; ++y) {
    checkpoint();
    for (size_t x = 0; x < w; ++x) {
      if (!bit(int(x), int(y)) || (visited[y * w + x] & 1) ||
          (x && !(visited[y * w + x - 1] & 2)))
        continue;
      // Moore tracing follows foreground pixel centres. Exclude interior rings
      // by orientation, compress collinear runs, and choose the longest
      // external simplified contour (Roboflow's polygon contract), rather than
      // largest area.
      contour.clear();
      point current{int(x), int(y)}, first{-1, -1};
      int back = 4;
      size_t steps = 0;
      int64_t area = 0;
      for (;;) {
        if (!(steps++ % 4096))
          checkpoint();
        if (steps > 8 * w * h)
          throw client::failure(AILO_MODEL_FAILED,
                                "Mask contour did not close");
        visited[size_t(current[1]) * w + size_t(current[0])] |= 1;
        int direction = -1;
        for (int k = 1; k <= 8; ++k) {
          const int n = (back + k) % 8;
          if (bit(current[0] + dx[n], current[1] + dy[n])) {
            direction = n;
            break;
          }
        }
        if (direction < 0) {
          budget(1);
          contour.push_back(current);
          break;
        }
        const point next{current[0] + dx[direction],
                         current[1] + dy[direction]};
        if (current == point{int(x), int(y)} && next == first)
          break;
        if (first[0] < 0)
          first = next;
        area += int64_t(current[0]) * next[1] - int64_t(next[0]) * current[1];
        if (contour.size() >= 2) {
          const auto a = contour[contour.size() - 2], b = contour.back();
          if (straight(a, b, current))
            contour.pop_back();
        }
        budget(1);
        contour.push_back(current);
        const int old_x = current[0] + dx[(direction + 7) % 8];
        const int old_y = current[1] + dy[(direction + 7) % 8];
        current = next;
        for (int n = 0; n < 8; ++n)
          if (current[0] + dx[n] == old_x && current[1] + dy[n] == old_y) {
            back = n;
            break;
          }
      }
      if (contour.size() > 1 && contour.front() == contour.back())
        contour.pop_back();
      while (contour.size() > 2 && straight(contour[contour.size() - 2],
                                            contour.back(), contour.front()))
        contour.pop_back();
      while (contour.size() > 2 &&
             straight(contour.back(), contour.front(), contour[1]))
        contour.erase(contour.begin());
      if (area >= 0 && !contour.empty() && contour.size() >= best.size())
        best.swap(contour);
    }
  }
  out.key("mask_format");
  out.string("polygon");
  out.key("points");
  out.array();
  for (const auto &p : best) {
    checkpoint();
    out.object();
    out.key("x");
    out.number(p[0]);
    out.key("y");
    out.number(p[1]);
    out.end_object();
  }
  out.end_array();
}
} // namespace roboflow
} // namespace ailo
