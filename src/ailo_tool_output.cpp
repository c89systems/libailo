#include "ailo_tools_internal.hpp"
#include <algorithm>

namespace ailo {
namespace client {
tool_output_stream::tool_output_stream(
    const tool_plan &value, tool_output_mode output, size_t byte_quota,
    std::function<void(const tool_output_event &)> callback)
    : plan(value), mode(output), quota(byte_quota), sink(std::move(callback)),
      text({},
           [&](const char *data, size_t size) {
             emitted = text.output_offset();
             sink({tool_output_kind::text, calls, data, size});
           }),
      current(mode == tool_output_mode::structured && plan.names.empty()
                  ? stage::answer
                  : stage::text) {
  if (current == stage::text && plan.open.empty())
    throw failure(AILO_INVALID_ARGUMENT, "Tool opening marker is required");
}

void tool_output_stream::complete_call() {
  sink({tool_output_kind::end, calls, nullptr, 0});
  ++calls;
  call_ended = false;
}

size_t tool_output_stream::scan_text(std::string_view input, uint64_t origin) {
  if (!pending.empty() && pending_start + pending.size() != origin)
    throw failure(AILO_INTERNAL_ERROR, "Noncontiguous tool delimiter input");
  const std::string prefix = pending;
  const uint64_t start = prefix.empty() ? origin : pending_start;
  size_t consumed = 0;
  while (consumed < input.size() && pending != plan.open) {
    if (pending.empty()) {
      consumed =
          std::min(input.find(plan.open.front(), consumed), input.size());
      pending_start = origin + consumed;
      if (consumed == input.size())
        break;
    }
    pending += input[consumed++];
    while (plan.open.compare(0, pending.size(), pending) != 0) {
      pending.erase(0, 1);
      ++pending_start;
    }
  }
  // Only a possible marker prefix is retained. The rest can be emitted from
  // the previous short prefix and the current producer chunk in two runs.
  const auto safe = static_cast<size_t>(pending_start - start);
  const auto from_prefix = std::min(safe, prefix.size());
  if (from_prefix)
    (void)text.push(std::string_view(prefix).substr(0, from_prefix),
                    text_boundary::more, start);
  if (safe > from_prefix)
    (void)text.push(input.substr(0, safe - from_prefix), text_boundary::more,
                    origin);
  return consumed;
}

void tool_output_stream::push(const char *data, size_t size, uint64_t origin) {
  if (origin == no_offset)
    origin = next;
  for (size_t offset = 0; offset < size;) {
    if (current == stage::json) {
      offset += json->push(data + offset, size - offset, origin + offset);
      next = origin + offset;
      if (!json->complete())
        return;
      json->finish();
      json.reset();
      current = plan.close.empty() ? stage::text : stage::close;
      closing = 0;
      if (current == stage::text)
        complete_call();
    } else if (current == stage::close) {
      const char ch = data[offset++];
      next = origin + offset;
      if (!closing && (ch == ' ' || ch == '\t' || ch == '\r' || ch == '\n'))
        continue;
      if (ch != plan.close[closing++])
        throw failure(AILO_MODEL_FAILED,
                      "Generated function-call delimiter is invalid");
      if (closing == plan.close.size()) {
        complete_call();
        current = stage::text;
      }
    } else if (current == stage::answer) {
      (void)text.push({data + offset, size - offset}, text_boundary::more,
                      origin + offset);
      next = origin + size;
      return;
    } else {
      if (mode == tool_output_mode::interleaved) {
        offset += scan_text({data + offset, size - offset}, origin + offset);
        next = origin + offset;
      } else {
        if (pending.empty())
          pending_start = origin + offset;
        else if (pending_start + pending.size() != origin + offset)
          throw failure(AILO_INTERNAL_ERROR,
                        "Noncontiguous tool delimiter input");
        pending += data[offset++];
        next = origin + offset;
        // The structured grammar chooses calls or one JSON answer. After
        // selecting an answer, delimiter bytes are part of the JSON value.
        if (plan.open.compare(0, pending.size(), pending) != 0) {
          if (calls || plan.choice != AILO_TOOLS_AUTO)
            throw failure(AILO_MODEL_FAILED,
                          "Generated function-call delimiter is invalid");
          current = stage::answer;
          (void)text.push(pending, text_boundary::more, pending_start);
          pending.clear();
          continue;
        }
      }
      if (pending == plan.open) {
        (void)text.push({}, text_boundary::complete);
        pending.clear();
        if (calls >= plan.limit || plan.names.empty() ||
            (plan.format.array && calls))
          throw failure(AILO_MODEL_FAILED,
                        "Generated function-call count or choice is invalid");
        json = std::make_unique<tool_json_stream>(
            plan.format, plan.names, plan.limit - calls, quota,
            [&](const tool_json_event &event) {
              // Keep the last call open until its envelope closes. A new
              // array element confirms the previous element's boundary.
              if (event.kind == tool_json_kind::end) {
                call_ended = true;
                return;
              }
              if (event.kind == tool_json_kind::begin && call_ended)
                complete_call();
              emitted = json->output_offset();
              const tool_output_kind kinds[] = {tool_output_kind::begin,
                                                tool_output_kind::name,
                                                tool_output_kind::arguments};
              sink({kinds[static_cast<unsigned>(event.kind)], calls, event.data,
                    event.size});
            });
        current = stage::json;
      }
    }
  }
}
void tool_output_stream::finish(bool truncated) {
  if (!between_calls()) {
    if (!truncated)
      throw failure(AILO_MODEL_FAILED, "Function-call output is incomplete");
    return;
  }
  // An unfinished opening marker in a call-only branch is protocol syntax.
  if (truncated &&
      ((mode == tool_output_mode::structured && current == stage::text) ||
       (!calls && (plan.choice == AILO_TOOLS_REQUIRED ||
                   plan.choice == AILO_TOOLS_NAMED))))
    pending.clear();
  (void)text.push(
      pending, truncated ? text_boundary::truncated : text_boundary::complete,
      pending_start);
  pending.clear();
  if (!truncated && !calls &&
      (plan.choice == AILO_TOOLS_REQUIRED || plan.choice == AILO_TOOLS_NAMED))
    throw failure(AILO_MODEL_FAILED, "Required function call is missing");
}
uint64_t tool_output_stream::pending_offset() const {
  return std::min({pending.empty() ? no_offset : pending_start,
                   text.pending_offset(),
                   json ? json->pending_offset() : no_offset});
}
} // namespace client
} // namespace ailo
