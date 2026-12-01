/* Copyright 2026 C89 Systems AB. SPDX-License-Identifier: MIT.
 * Independent implementation of the Roboflow Inference v1.8.5 wire profile;
 * source protocol reference is recorded in docs/roboflow.md. */
#include "ailo_decimal_internal.hpp"
#include "ailo_roboflow_internal.hpp"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <openssl/rand.h>
#include <optional>

namespace ailo {
namespace roboflow {
[[noreturn]] void invalid(const char *message) {
  throw rejection(422, AILO_INVALID_ARGUMENT, message);
}
std::string uuid() {
  unsigned char data[16];
  if (RAND_bytes(data, sizeof(data)) != 1)
    throw client::failure(AILO_INTERNAL_ERROR,
                          "Cannot create request identity");
  data[6] = (data[6] & 15) | 64;
  data[8] = (data[8] & 63) | 128;
  const char hex[] = "0123456789abcdef";
  std::string result;
  for (size_t i = 0; i < sizeof(data); ++i) {
    if (i == 4 || i == 6 || i == 8 || i == 10)
      result += '-';
    result += hex[data[i] >> 4];
    result += hex[data[i] & 15];
  }
  return result;
}
std::string decode_component(std::string_view s, bool form) {
  std::string result;
  const auto hex = [](char c) {
    return c >= '0' && c <= '9'   ? c - '0'
           : c >= 'A' && c <= 'F' ? c - 'A' + 10
           : c >= 'a' && c <= 'f' ? c - 'a' + 10
                                  : -1;
  };
  for (size_t i = 0; i < s.size(); ++i) {
    unsigned char c = s[i];
    if (c == '%') {
      if (s.size() - i < 3 || hex(s[i + 1]) < 0 || hex(s[i + 2]) < 0)
        throw rejection(400, AILO_INVALID_ARGUMENT, "Invalid URL encoding");
      c = static_cast<unsigned char>(hex(s[i + 1]) * 16 + hex(s[i + 2]));
      i += 2;
    } else if (c == '+' && form)
      c = ' ';
    if (!c || c < 32 || c == 127)
      throw rejection(400, AILO_INVALID_ARGUMENT, "Invalid URL character");
    result += static_cast<char>(c);
  }
  client::require_utf8(result.data(), result.size());
  return result;
}
std::map<std::string, std::string> query(std::string_view s) {
  std::map<std::string, std::string> result;
  while (!s.empty()) {
    const auto end = s.find('&');
    const auto pair = s.substr(0, end);
    const auto equal = pair.find('=');
    const auto key = decode_component(pair.substr(0, equal), true);
    if (result.size() >= 128 || result.count(key))
      throw rejection(400, AILO_INVALID_ARGUMENT,
                      "Duplicate or excessive query fields");
    result[key] = equal == std::string_view::npos
                      ? ""
                      : decode_component(pair.substr(equal + 1), true);
    if (end == std::string_view::npos)
      break;
    s.remove_prefix(end + 1);
  }
  return result;
}
namespace {
std::string_view trim(std::string_view v) {
  while (!v.empty() && (v.front() == ' ' || v.front() == '\t'))
    v.remove_prefix(1);
  while (!v.empty() && (v.back() == ' ' || v.back() == '\t'))
    v.remove_suffix(1);
  return v;
}

std::string lowercase(std::string_view v) {
  std::string result(v);
  for (char &c : result)
    if (c >= 'A' && c <= 'Z')
      c = char(c - 'A' + 'a');
  return result;
}

std::optional<std::string> parameter(std::string_view value,
                                     std::string_view name) {
  std::optional<std::string> found;
  auto separator = value.find(';');
  while (separator != std::string_view::npos) {
    value = trim(value.substr(separator + 1));
    const auto end = value.find_first_of("=;");
    if (end == std::string_view::npos || value[end] != '=')
      invalid("Invalid multipart header parameter");
    const auto key = lowercase(trim(value.substr(0, end)));
    value = trim(value.substr(end + 1));
    std::string decoded;
    if (!value.empty() && value.front() == '"') {
      value.remove_prefix(1);
      while (!value.empty() && value.front() != '"') {
        if (value.front() == '\\')
          value.remove_prefix(1);
        if (value.empty())
          invalid("Invalid multipart quoted parameter");
        decoded += value.front();
        value.remove_prefix(1);
      }
      if (value.empty())
        invalid("Unterminated multipart quoted parameter");
      value = trim(value.substr(1));
      if (!value.empty() && value.front() != ';')
        invalid("Invalid multipart header parameter separator");
      separator = value.empty() ? std::string_view::npos : 0;
    } else {
      separator = value.find(';');
      decoded = trim(value.substr(0, separator));
    }
    if (key == name) {
      if (found)
        invalid("Duplicate multipart header parameter");
      found = std::move(decoded);
    }
  }
  return found;
}

bool multipart_file(std::string_view headers) {
  bool seen = false, file = false;
  while (!headers.empty()) {
    const auto end = headers.find("\r\n");
    const auto line = headers.substr(0, end);
    const auto colon = line.find(':');
    if (colon == std::string_view::npos)
      invalid("Invalid multipart part header");
    if (lowercase(trim(line.substr(0, colon))) == "content-disposition") {
      if (seen)
        invalid("Duplicate multipart Content-Disposition");
      seen = true;
      const auto disposition = trim(line.substr(colon + 1));
      if (lowercase(trim(disposition.substr(0, disposition.find(';')))) ==
          "form-data")
        file = parameter(disposition, "name") == "file";
    }
    if (end == std::string_view::npos)
      break;
    headers.remove_prefix(end + 2);
  }
  return file;
}

bool image_form(std::string_view body) {
  while (!body.empty()) {
    const auto end = body.find('&');
    const auto pair = body.substr(0, end);
    const auto equal = pair.find('=');
    if (equal != std::string_view::npos && equal <= 18) {
      const auto key = pair.substr(0, equal);
      if (key == "image" || key == "base64")
        return true;
      if (key.find('%') != std::string_view::npos) {
        const auto decoded = decode_component(key, true);
        if (decoded == "image" || decoded == "base64")
          return true;
      }
    }
    if (end == std::string_view::npos)
      break;
    body.remove_prefix(end + 1);
  }
  return false;
}
} // namespace

std::string media_type(const char *input) {
  const std::string_view value(input ? input : "");
  return lowercase(trim(value.substr(0, value.find(';'))));
}
value parse(const void *data, size_t size, size_t limit) {
  if (!data || !size)
    invalid("A JSON object body is required");
  try {
    // The public HTTP request is explicitly materialized. Bound its metadata
    // expansion as well as bytes before constructing the small request tree.
    size_t nodes = 0;
    client::storage::events count(
        [&](client::storage::event e, const client::storage::path &,
            std::string_view) {
          using client::storage::event;
          if (e == event::object || e == event::array || e == event::string ||
              e == event::number || e == event::boolean || e == event::null) {
            if (++nodes > 16384)
              throw rejection(413, AILO_OUT_OF_RANGE,
                              "Request has too many JSON values");
          }
        },
        limit);
    count.push(data, size);
    count.finish();
    auto result = client::storage::parse(
        std::string(static_cast<const char *>(data), size), limit);
    if (result.kind != value::object)
      invalid("The request body must be an object");
    return result;
  } catch (const rejection &) {
    throw;
  } catch (const client::failure &e) {
    if (e.status == AILO_NO_MEMORY)
      throw;
    throw rejection(422, AILO_INVALID_JSON, "Invalid JSON request body");
  }
}
const value *field(const value &v, const char *key) {
  if (v.kind != value::object)
    invalid("Expected a JSON object");
  const auto p = v.fields.find(key);
  return p == v.fields.end() || p->second.kind == value::null ? nullptr
                                                              : &p->second;
}
std::string text(const value &v, const char *key) {
  const auto p = field(v, key);
  if (!p || p->kind != value::string || p->text.empty() ||
      p->text.size() > 4096 || p->text.find('\0') != std::string::npos)
    invalid("Required string is missing or invalid");
  return p->text;
}
double real(const value &v) {
  if (v.kind != value::number)
    invalid("Expected a number");
  double n = 0;
  if (!parse_decimal(v.text, n) || !std::isfinite(n))
    invalid("Expected a finite number");
  return n;
}
bool boolean(const value &v) {
  if (v.kind != value::boolean)
    invalid("Expected a boolean");
  return v.text == "true";
}
namespace {
void options(inference_request &r, const value &v) {
  if (const auto p = field(v, "confidence")) {
    if (p->kind == value::string) {
      if (p->text == "best")
        throw rejection(501, AILO_UNSUPPORTED,
                        "The model has no evaluation threshold metadata");
      if (p->text != "default")
        invalid("Unknown confidence threshold policy");
      r.options.score_threshold = .4f;
    } else {
      const auto n = real(*p);
      if (n < 0 || n > 1)
        invalid("Confidence must be in [0,1]");
      r.options.score_threshold = static_cast<float>(n);
    }
  }
  if (const auto p = field(v, "max_detections")) {
    const auto n = real(*p);
    if (n < 0 || n > UINT32_MAX || std::floor(n) != n)
      invalid("max_detections must be an unsigned 32-bit integer");
    r.options.max_results = static_cast<size_t>(n);
  }
  size_t candidates = 3000;
  if (const auto p = field(v, "max_candidates")) {
    const auto n = real(*p);
    if (n < 0 || n > UINT32_MAX || std::floor(n) != n)
      invalid("max_candidates must be an unsigned 32-bit integer");
    candidates = static_cast<size_t>(n);
  }
  // Both engines rank candidates without NMS. Bound their top-k before the
  // handler's class-name filtering and mask decoding.
  r.options.max_results = std::min(r.options.max_results, candidates);
  if (const auto p = field(v, "class_filter")) {
    if (p->kind != value::array || p->elements.size() > 4096)
      invalid("class_filter must be an array of names");
    for (const auto &name : p->elements) {
      if (name.kind != value::string || name.text.size() > 65536)
        invalid("Invalid class name filter");
      r.classes.push_back(name.text);
    }
  }
  if (const auto p = field(v, "response_mask_format")) {
    if (p->kind != value::string || (p->text != "polygon" && p->text != "rle"))
      invalid("response_mask_format must be polygon or rle");
    r.rle = p->text == "rle";
  }
  if (const auto p = field(v, "mask_decode_mode")) {
    if (p->kind != value::string ||
        (p->text != "accurate" && p->text != "fast" && p->text != "tradeoff"))
      invalid("Unknown mask_decode_mode");
    if (p->text != "accurate")
      throw rejection(501, AILO_UNSUPPORTED,
                      "Only accurate full-image mask decoding is supported");
  }
  for (const auto key : {"tradeoff_factor", "iou_threshold"})
    if (const auto p = field(v, key)) {
      const auto n = real(*p);
      if (n < 0 || n > 1)
        invalid("Threshold must be in [0,1]");
    }
  for (const auto key :
       {"visualize_predictions", "allow_reduced_mask_resolution",
        "disable_preproc_auto_orient", "disable_preproc_contrast",
        "disable_preproc_grayscale", "disable_preproc_static_crop"})
    if (const auto p = field(v, key))
      if (boolean(*p))
        throw rejection(501, AILO_UNSUPPORTED,
                        "Requested rendering, preprocessing or reduced mask "
                        "option is unsupported");
  for (const auto key :
       {"class_agnostic_nms", "fix_batch_size", "visualization_labels",
        "enforce_dense_masks_in_inference_models"})
    if (const auto p = field(v, key))
      (void)boolean(*p);
}
input_image image(const value &v) {
  input_image i;
  const auto type = text(v, "type");
  if (type != "base64" && type != "url")
    throw rejection(501, AILO_UNSUPPORTED, "Image type must be base64 or url");
  const auto p = field(v, "value");
  if (!p || p->kind != value::string || p->text.empty() ||
      p->text.find('\0') != std::string::npos)
    invalid("Image value must be a nonempty string");
  i.url = type == "url";
  i.bytes = p->text;
  return i;
}
} // namespace
inference_request::inference_request() {
  ailo_vision_rfdetr_options_init(&options);
  options.score_threshold = .4f;
}
inference_request request_json(const value &v, size_t max_images) {
  inference_request r;
  r.model = text(v, "model_id");
  if (field(v, "id"))
    r.id = text(v, "id");
  options(r, v);
  const auto images = field(v, "image");
  if (!images)
    invalid("image is required");
  r.batch = images->kind == value::array;
  if (r.batch) {
    if (images->elements.empty())
      invalid("Image batch must not be empty");
    if (images->elements.size() > max_images)
      throw rejection(413, AILO_OUT_OF_RANGE,
                      "Invalid or excessive image batch size");
    for (const auto &item : images->elements)
      r.images.push_back(image(item));
  } else
    r.images.push_back(image(*images));
  return r;
}
inference_request request_legacy(const ailo_http_request &input,
                                 const std::string &model,
                                 const std::map<std::string, std::string> &q) {
  inference_request r;
  r.model = model;
  value v;
  for (const auto &item : q) {
    auto x = value(item.second);
    if (item.first == "confidence" || item.first == "max_detections" ||
        item.first == "tradeoff_factor" || item.first == "tradeoff" ||
        item.first == "overlap" || item.first == "max_candidates")
      x.kind = value::number;
    if (item.first == "confidence" &&
        (item.second == "default" || item.second == "best"))
      x.kind = value::string;
    if (x.kind == value::number &&
        (item.first == "confidence" || item.first == "overlap")) {
      double n = real(x);
      // The legacy endpoint also accepts percentages, including the historical
      // confidence=1 -> 0.01 interpretation. JSON v1 requests use fractions.
      if (n >= 1)
        n /= 100;
      if (item.first == "confidence")
        n = std::max(.01, n);
      char number[64];
      const auto written = format_decimal(number, sizeof(number), n);
      if (!written)
        invalid("Invalid numeric query field");
      x.text.assign(number, written);
    }
    for (const auto key :
         {"labels", "class_agnostic_nms", "allow_reduced_mask_resolution",
          "disable_preproc_auto_orient", "disable_preproc_contrast",
          "disable_preproc_grayscale", "disable_preproc_static_crop",
          "visualize_predictions", "fix_batch_size"})
      if (item.first == key) {
        for (char &c : x.text)
          if (c >= 'A' && c <= 'Z')
            c = char(c - 'A' + 'a');
        if (x.text == "1" || x.text == "true" || x.text == "on" ||
            x.text == "yes")
          x.text = "true";
        else if (x.text == "0" || x.text == "false" || x.text == "off" ||
                 x.text == "no")
          x.text = "false";
        else
          invalid("Invalid boolean query field");
        x.kind = value::boolean;
      }
    v.fields[item.first == "mask_decode_mode" ? "mask_decode_mode"
             : item.first == "maskmode"       ? "mask_decode_mode"
             : item.first == "tradeoff"       ? "tradeoff_factor"
             : item.first == "overlap"        ? "iou_threshold"
                                              : item.first] = x;
  }
  options(r, v);
  if (q.count("format") && q.at("format") != "json")
    throw rejection(501, AILO_UNSUPPORTED,
                    "Only JSON inference responses are supported");
  if (q.count("image")) {
    if (q.at("image").empty())
      invalid("Image URL is empty");
    r.images.push_back({true, q.at("image")});
    return r;
  }
  if (!input.body || !input.body_size)
    invalid("An image URL or image body is required");
  if (!input.content_type || !*input.content_type)
    throw rejection(400, AILO_INVALID_ARGUMENT,
                    "Content-Type is required for image bodies");
  if (q.count("image_type") && q.at("image_type") != "base64")
    throw rejection(501, AILO_UNSUPPORTED, "Legacy image_type must be base64");
  std::string_view body(static_cast<const char *>(input.body), input.body_size);
  const auto mime = media_type(input.content_type);
  if (mime == "multipart/form-data") {
    const auto boundary = parameter(input.content_type, "boundary");
    if (!boundary)
      invalid("Multipart boundary is required");
    if (boundary->empty() || boundary->size() > 70 ||
        boundary->find_first_of("\r\n;") != std::string::npos)
      invalid("Invalid multipart boundary");
    const std::string delimiter = "--" + *boundary;
    const std::string part_boundary = "\r\n" + delimiter;
    size_t pos = 0;
    bool found = false, closed = false;
    while (pos < body.size()) {
      if (body.substr(pos, delimiter.size()) != delimiter)
        invalid("Invalid multipart framing");
      pos += delimiter.size();
      if (body.substr(pos, 2) == "--") {
        const auto tail = body.substr(pos + 2);
        closed = tail.empty() || tail.substr(0, 2) == "\r\n";
        break;
      }
      if (body.substr(pos, 2) != "\r\n")
        invalid("Invalid multipart framing");
      pos += 2;
      const auto headers = body.find("\r\n\r\n", pos);
      if (headers == std::string_view::npos || headers - pos > 16384)
        invalid("Invalid multipart headers");
      const auto start = headers + 4;
      auto end = body.find(part_boundary, start);
      while (end != std::string_view::npos) {
        const auto suffix = body.substr(end + part_boundary.size(), 2);
        if (suffix == "\r\n" || suffix == "--")
          break;
        end = body.find(part_boundary, end + 1);
      }
      if (end == std::string_view::npos)
        invalid("Unterminated multipart file");
      if (multipart_file(body.substr(pos, headers - pos))) {
        if (found)
          invalid("Duplicate multipart file");
        found = true;
        r.images.push_back(
            {false, std::string(body.substr(start, end - start))});
      }
      pos = end + 2;
    }
    if (!closed)
      invalid("Multipart closing boundary is required");
    if (!found)
      invalid("Multipart file part is required");
    return r;
  }
  if (mime == "application/x-www-form-urlencoded" && image_form(body)) {
    auto fields = query(body);
    r.images.push_back(
        {false, fields.at(fields.count("image") ? "image" : "base64")});
  } else
    r.images.push_back({false, std::string(body)});
  return r;
}
std::string base64(std::string_view input,
                   const std::function<void()> &checkpoint) {
  if (input.substr(0, 5) == "data:") {
    const auto comma = input.find(',');
    if (comma == std::string_view::npos ||
        (input.substr(0, comma) != "data:image/jpeg;base64" &&
         input.substr(0, comma) != "data:image/png;base64"))
      throw rejection(400, AILO_INVALID_ARGUMENT, "Unsupported image data URL");
    input.remove_prefix(comma + 1);
  }
  std::string output;
  output.reserve(input.size() / 4 * 3);
  unsigned word = 0, digits = 0, padding = 0;
  bool ended = false;
  for (size_t i = 0; i < input.size(); ++i) {
    if (!(i % 4096))
      checkpoint();
    const unsigned char c = input[i];
    if (c == '\r' || c == '\n' || c == '\t' || c == ' ')
      continue;
    if (ended)
      throw rejection(400, AILO_INVALID_ARGUMENT, "Invalid base64 image");
    unsigned n = 0;
    if (c == '=') {
      if (digits < 2 || ++padding > 2)
        throw rejection(400, AILO_INVALID_ARGUMENT, "Invalid base64 padding");
    } else {
      if (padding)
        throw rejection(400, AILO_INVALID_ARGUMENT, "Invalid base64 padding");
      if (c >= 'A' && c <= 'Z')
        n = c - 'A';
      else if (c >= 'a' && c <= 'z')
        n = c - 'a' + 26;
      else if (c >= '0' && c <= '9')
        n = c - '0' + 52;
      else if (c == '+')
        n = 62;
      else if (c == '/')
        n = 63;
      else
        throw rejection(400, AILO_INVALID_ARGUMENT, "Invalid base64 image");
    }
    word = (word << 6) | n;
    if (++digits == 4) {
      if ((padding == 2 && (word & 65535)) || (padding == 1 && (word & 255)))
        throw rejection(400, AILO_INVALID_ARGUMENT,
                        "Invalid base64 trailing bits");
      output += static_cast<char>(word >> 16);
      if (padding < 2)
        output += static_cast<char>(word >> 8);
      if (!padding)
        output += static_cast<char>(word);
      ended = padding != 0;
      digits = word = 0;
    }
  }
  if (digits || output.empty())
    throw rejection(400, AILO_INVALID_ARGUMENT, "Incomplete base64 image");
  return output;
}
} // namespace roboflow
} // namespace ailo
