#ifndef AILO_CONVERSATION_INTERNAL_HPP
#define AILO_CONVERSATION_INTERNAL_HPP
#include "ailo_client_internal.hpp"
#include <map>
#include <set>
#include <string_view>

namespace ailo {
namespace client {
inline constexpr size_t conversation_text_limit = 4 * 1024 * 1024;
struct chat_call {
  std::string id, name, arguments;
};
struct chat_message {
  std::string role, content, name, call_id;
  std::vector<chat_call> calls;
  std::string reasoning{};
  bool has_reasoning = false;
};
struct media_part;
struct conversation {
  std::vector<chat_message> messages;
  bool rich = false;
  size_t max_parallel_calls = 0;
  size_t pending_calls = 0;
  // Nonempty only after authenticated replay; the actual renderer must preserve
  // this lower-trust message verbatim rather than silently dropping history.
  std::string compaction_text;
  std::vector<std::shared_ptr<const media_part>> media;
};
class tool_history {
  std::map<std::string, std::string> calls;
  std::set<std::string> pending;
  bool results_started = false;

public:
  size_t pending_count() const { return pending.size(); }
  bool has_call(const std::string &id) const { return calls.count(id) != 0; }
  void message(bool assistant) const;
  void reasoning() const;
  void call(const std::string &id, const std::string &name);
  const std::string &result(const std::string &id, const std::string &name);
};
void validate_arguments(std::string_view arguments);
void validate_conversation_text(std::string_view text);
conversation prepare_conversation(const ailo_request &request,
                                  bool allow_pending = false,
                                  bool allow_unanswered_reasoning = false,
                                  size_t compaction_position = SIZE_MAX);
struct template_options {
  bool thinking = false;
  const char *effort = nullptr;
};
std::string apply_template(const char *source, const llama_vocab *vocab,
                           const conversation &input,
                           const std::string &tools = "[]",
                           bool generation = true,
                           const template_options *options = nullptr);
} // namespace client
} // namespace ailo
#endif
