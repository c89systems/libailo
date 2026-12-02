#include "ailo_conversation_internal.hpp"
#include "ailo_media_internal.hpp"
#include <algorithm>
#include <cstring>
#include <lonejson.h>
#include <map>
#include <openssl/rand.h>
#include <set>

namespace ailo {
namespace client {
namespace {
const char *role_name(ailo_role role) {
  switch (role) {
  case AILO_ROLE_USER:
    return "user";
  case AILO_ROLE_SYSTEM:
    return "system";
  case AILO_ROLE_DEVELOPER:
    return "developer";
  case AILO_ROLE_ASSISTANT:
    return "assistant";
  case AILO_ROLE_TOOL:
    break;
  }
  throw failure(
      AILO_INVALID_ARGUMENT,
      "Unknown message role or tool message without a function result");
}
std::string bounded(const char *value, size_t limit, bool required) {
  if (!value) {
    if (required)
      throw failure(AILO_INVALID_ARGUMENT,
                    "A function identity or argument value is missing");
    return {};
  }
  const size_t size = strnlen(value, limit + 1);
  if (!size || size > limit)
    throw failure(
        AILO_INVALID_ARGUMENT,
        "An item identity, name or argument value is empty or too long");
  require_utf8(value, size);
  return std::string(value, size);
}
std::string name(const char *value, bool required = false) {
  auto result = bounded(value, 64, required);
  for (unsigned char ch : result)
    if (!((ch >= 'A' && ch <= 'Z') || (ch >= 'a' && ch <= 'z') ||
          (ch >= '0' && ch <= '9') || ch == '_' || ch == '-'))
      throw failure(AILO_INVALID_ARGUMENT,
                    "Participant/function names use letters, digits, "
                    "underscores or hyphens");
  return result;
}
std::string content(const ailo_item &item, size_t &total, conversation &output,
                    const std::string &prefix) {
  if ((!item.content && item.content_count) || item.content_count > 4096)
    throw failure(AILO_INVALID_ARGUMENT, "Invalid message content array");
  std::string result;
  for (size_t i = 0; i < item.content_count; ++i) {
    const auto &part = item.content[i];
    if (part.kind == AILO_CONTENT_IMAGE || part.kind == AILO_CONTENT_AUDIO) {
      if (item.role != AILO_ROLE_USER || item.kind != AILO_ITEM_MESSAGE)
        throw failure(
            AILO_UNSUPPORTED,
            "This media adapter accepts user message attachments only");
      if (!part.data || !part.size || part.size > 256 * 1024 * 1024)
        throw failure(AILO_INVALID_ARGUMENT,
                      "Resolved finite media bytes are required");
      const auto format = media_format(part.data, part.size, part.kind);
      if (part.media && ((part.media->format && format != part.media->format) ||
                         part.media->detail < AILO_MEDIA_DETAIL_AUTO ||
                         part.media->detail > AILO_MEDIA_DETAIL_ORIGINAL))
        throw failure(AILO_INVALID_ARGUMENT, "Invalid media description");
      auto media = std::make_shared<media_part>();
      media->kind = part.kind;
      media->bytes.assign(static_cast<const char *>(part.data), part.size);
      media->detail = part.media ? part.media->detail : AILO_MEDIA_DETAIL_AUTO;
      media->marker = prefix + std::to_string(output.media.size()) + "|>";
      result += media->marker;
      output.media.push_back(std::move(media));
      continue;
    }
    if (part.media)
      throw failure(AILO_INVALID_ARGUMENT,
                    "Text content cannot have media metadata");
    if (part.kind != AILO_CONTENT_TEXT)
      throw failure(AILO_UNSUPPORTED,
                    "This model adapter accepts text content only");
    if ((!part.data && part.size) ||
        part.size > conversation_text_limit - total)
      throw failure(AILO_INVALID_ARGUMENT,
                    "Request text is missing or exceeds 4 MiB");
    if (part.size) {
      const auto *bytes = static_cast<const char *>(part.data);
      validate_conversation_text({bytes, part.size});
      if (std::string_view(bytes, part.size).find(prefix) !=
          std::string_view::npos)
        throw failure(AILO_INVALID_ARGUMENT,
                      "Text collides with a reserved media marker");
      result.append(bytes, part.size);
      total += part.size;
    }
  }
  return result;
}
} // namespace
void validate_conversation_text(std::string_view text) {
  require_utf8(text.data(), text.size());
  if (text.find('\0') != std::string_view::npos)
    throw failure(AILO_UNSUPPORTED,
                  "This template adapter cannot represent embedded NUL text");
}
void validate_arguments(std::string_view value) {
  const auto first = value.find_first_not_of(" \t\r\n");
  if (first == std::string_view::npos || value[first] != '{')
    throw failure(AILO_INVALID_ARGUMENT,
                  "Function arguments must be a JSON object");
  auto config = lonejson_default_config();
  config.max_alloc_bytes = 4 * 1024 * 1024;
  config.max_depth = 64;
  std::unique_ptr<lonejson, decltype(&lonejson_free)> runtime(
      lonejson_new(&config, nullptr), lonejson_free);
  if (!runtime)
    throw std::bad_alloc();
  const auto status = lonejson_validate_buffer(runtime.get(), value.data(),
                                               value.size(), nullptr);
  if (status != LONEJSON_STATUS_OK)
    throw failure(status == LONEJSON_STATUS_ALLOCATION_FAILED
                      ? AILO_NO_MEMORY
                      : AILO_INVALID_ARGUMENT,
                  "Function arguments are malformed or exceed JSON limits");
}
void tool_history::message(bool assistant) const {
  if (!pending.empty() && (results_started || !assistant))
    throw failure(AILO_INVALID_ARGUMENT,
                  "Function call groups need complete results before "
                  "another turn");
}
void tool_history::reasoning() const {
  if (!pending.empty())
    throw failure(AILO_INVALID_ARGUMENT,
                  "Invalid or interrupted reasoning history item");
}
void tool_history::call(const std::string &id, const std::string &name) {
  if (!pending.empty() && results_started)
    throw failure(AILO_INVALID_ARGUMENT,
                  "A function call cannot interrupt a pending result group");
  if (!calls.emplace(id, name).second)
    throw failure(AILO_INVALID_ARGUMENT, "Function call IDs must be unique");
  if (pending.empty())
    results_started = false;
  pending.insert(id);
}
const std::string &tool_history::result(const std::string &id,
                                        const std::string &name) {
  const auto found = calls.find(id);
  if (found == calls.end() || !pending.count(id))
    throw failure(AILO_INVALID_ARGUMENT,
                  "Function result is orphaned, duplicated or outside its "
                  "pending group");
  if (!name.empty() && name != found->second)
    throw failure(AILO_INVALID_ARGUMENT,
                  "Function result name does not match its call");
  pending.erase(id);
  results_started = true;
  return found->second;
}
conversation prepare_conversation(const ailo_request &request,
                                  bool allow_pending,
                                  bool allow_unanswered_reasoning,
                                  size_t compaction_position) {
  if (!request.items || !request.item_count || request.item_count > 4096)
    throw failure(AILO_INVALID_ARGUMENT,
                  "Request needs between 1 and 4096 items");
  conversation output;
  unsigned char nonce[16];
  if (RAND_bytes(nonce, sizeof(nonce)) != 1)
    throw failure(AILO_INTERNAL_ERROR,
                  "Cannot create typed media marker identity");
  std::string media_prefix = "<|ailo_media_";
  for (auto ch : nonce) {
    media_prefix += "0123456789abcdef"[ch >> 4];
    media_prefix += "0123456789abcdef"[ch & 15];
  }
  media_prefix += '_';
  size_t total = 0, group_size = 0;
  std::string reasoning;
  bool pending_reasoning = false;
  std::set<std::string> item_ids;
  tool_history tools;
  const auto finish_reasoning_turn = [&] {
    // A length-truncated Responses turn can contain only reasoning. Give the
    // template an assistant turn without creating a stored conversation item.
    chat_message message;
    message.role = "assistant";
    message.reasoning = std::move(reasoning);
    message.has_reasoning = true;
    pending_reasoning = false;
    reasoning.clear();
    output.messages.push_back(std::move(message));
  };
  for (size_t i = 0; i < request.item_count; ++i) {
    const auto &item = request.items[i];
    if (pending_reasoning && allow_unanswered_reasoning &&
        (i == compaction_position || (item.kind != AILO_ITEM_FUNCTION_CALL &&
                                      !(item.kind == AILO_ITEM_MESSAGE &&
                                        item.role == AILO_ROLE_ASSISTANT))))
      finish_reasoning_turn();
    if (item.encrypted_content)
      throw failure(
          AILO_INVALID_ARGUMENT,
          "Encrypted content requires authenticated compaction replay");
    const auto id = bounded(item.id, 256, false);
    if (!id.empty() && !item_ids.insert(id).second)
      throw failure(AILO_INVALID_ARGUMENT,
                    "Conversation item IDs must be unique");
    if (item.kind == AILO_ITEM_MESSAGE) {
      if (pending_reasoning && item.role != AILO_ROLE_ASSISTANT)
        throw failure(AILO_INVALID_ARGUMENT,
                      "Reasoning history must precede an assistant message or "
                      "function call");
      if (item.call_id || item.arguments)
        throw failure(AILO_INVALID_ARGUMENT,
                      "Message items cannot contain function call fields");
      tools.message(item.role == AILO_ROLE_ASSISTANT);
      if (tools.pending_count()) {
        // Responses preserves output order. Trailing assistant text still
        // belongs to the same assistant turn as its pending calls.
        auto &message = output.messages.back();
        auto speaker = name(item.name);
        if (!speaker.empty()) {
          if (!message.name.empty() && message.name != speaker)
            throw failure(AILO_INVALID_ARGUMENT,
                          "Assistant turn has conflicting names");
          message.name = std::move(speaker);
        }
        message.content += content(item, total, output, media_prefix);
        continue;
      }
      chat_message message;
      message.role = role_name(item.role);
      message.name = name(item.name);
      message.content = content(item, total, output, media_prefix);
      message.reasoning = std::move(reasoning);
      message.has_reasoning = pending_reasoning;
      pending_reasoning = false;
      reasoning.clear();
      output.rich = output.rich || !message.name.empty();
      output.messages.push_back(std::move(message));
      continue;
    }
    if (item.kind == AILO_ITEM_FUNCTION_CALL) {
      if (item.content || item.content_count ||
          (item.role != AILO_ROLE_USER && item.role != AILO_ROLE_ASSISTANT))
        throw failure(AILO_INVALID_ARGUMENT,
                      "Function call items contain invalid message fields");
      chat_call call;
      call.id = bounded(item.call_id, 256, true);
      call.name = name(item.name, true);
      call.arguments =
          bounded(item.arguments, conversation_text_limit - total, true);
      total += call.arguments.size();
      validate_arguments(call.arguments);
      const bool new_group = !tools.pending_count();
      tools.call(call.id, call.name);
      if (new_group) {
        group_size = 0;
        const bool append = i &&
                            request.items[i - 1].kind == AILO_ITEM_MESSAGE &&
                            request.items[i - 1].role == AILO_ROLE_ASSISTANT;
        if (!append) {
          chat_message message;
          message.role = "assistant";
          output.messages.push_back(std::move(message));
        }
        if (pending_reasoning) {
          output.messages.back().reasoning = std::move(reasoning);
          output.messages.back().has_reasoning = true;
          pending_reasoning = false;
          reasoning.clear();
        }
      }
      output.max_parallel_calls =
          std::max(output.max_parallel_calls, ++group_size);
      output.messages.back().calls.push_back(std::move(call));
      output.rich = true;
      continue;
    }
    if (item.kind == AILO_ITEM_REASONING) {
      tools.reasoning();
      if (pending_reasoning || item.call_id || item.name || item.arguments ||
          (item.role != AILO_ROLE_USER && item.role != AILO_ROLE_ASSISTANT))
        throw failure(AILO_INVALID_ARGUMENT,
                      "Invalid or interrupted reasoning history item");
      reasoning = content(item, total, output, media_prefix);
      pending_reasoning = true;
      output.rich = true;
      continue;
    }
    if (item.kind == AILO_ITEM_FUNCTION_RESULT) {
      if (item.arguments ||
          (item.role != AILO_ROLE_USER && item.role != AILO_ROLE_TOOL))
        throw failure(AILO_INVALID_ARGUMENT,
                      "Function result items contain invalid message fields");
      const auto call_id = bounded(item.call_id, 256, true);
      chat_message message;
      message.role = "tool";
      message.name = tools.result(call_id, name(item.name));
      message.call_id = call_id;
      message.content = content(item, total, output, media_prefix);
      output.messages.push_back(std::move(message));
      output.rich = true;
      continue;
    }
    throw failure(
        AILO_UNSUPPORTED,
        "The requested conversation item kind needs an unavailable adapter");
  }
  if (!allow_pending && tools.pending_count())
    throw failure(
        AILO_INVALID_ARGUMENT,
        "Unresolved function calls need their results before generation");
  if (pending_reasoning) {
    if (!allow_unanswered_reasoning)
      throw failure(AILO_INVALID_ARGUMENT,
                    "Reasoning history needs its assistant message or call");
    finish_reasoning_turn();
  }
  output.pending_calls = tools.pending_count();
  return output;
}
} // namespace client
} // namespace ailo
