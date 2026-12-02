#include "ailo_schema_internal.hpp"
#include <cmath>
#include <cstdio>
#include <stdexcept>

using namespace ailo::client;
#define CHECK(condition)                                                       \
  do {                                                                         \
    if (!(condition))                                                          \
      throw std::runtime_error(#condition);                                    \
  } while (0)

bool accepts(const llama_vocab *vocab, const std::string &grammar,
             const std::string &value) {
  std::unique_ptr<llama_sampler, decltype(&llama_sampler_free)> sampler(
      llama_sampler_init_grammar(vocab, grammar.c_str(), "root"),
      llama_sampler_free);
  CHECK(sampler);
  auto allowed = [&](llama_token token) {
    llama_token_data data{token, 0, 0};
    llama_token_data_array view{&data, 1, -1, false};
    llama_sampler_apply(sampler.get(), &view);
    return std::isfinite(data.logit);
  };
  for (unsigned char ch : value) {
    const auto token = static_cast<llama_token>(ch) + 3;
    if (!allowed(token))
      return false;
    llama_sampler_accept(sampler.get(), token);
  }
  if (!allowed(2))
    return false;
  json_validation validation(16384);
  for (char ch : value)
    validation.push(&ch, 1);
  validation.finish();
  return true;
}

std::string compile(const char *schema) {
  auto request = ailo_request_default();
  request.output_format = AILO_OUTPUT_JSON_SCHEMA;
  request.json_schema = schema;
  return output_grammar(request);
}

void grammar_contract(const llama_vocab *vocab) {
  const auto object = compile(
      R"({"type":"object","properties":{"x":{"type":"integer","minimum":-2,"maximum":3}},"required":["x"],"additionalProperties":false})");
  CHECK(accepts(vocab, object, "{\"x\":-2}"));
  CHECK(accepts(vocab, object, "{\"x\":3}"));
  for (const char *bad :
       {"{}", "{\"x\":4}", "{\"x\":-3}", "{\"x\":2.5}", "{\"x\":1,\"y\":2}"})
    CHECK(!accepts(vocab, object, bad));
  const auto lower = compile(R"({"type":"integer","minimum":100})");
  const auto upper = compile(R"({"type":"integer","maximum":-100})");
  for (const char *magnitude : {"1", "10", "99", "100", "101", "200", "999",
                                "1000", "9999999999999999"}) {
    const bool allowed = std::string_view(magnitude).size() >= 3;
    CHECK(accepts(vocab, lower, magnitude) == allowed);
    CHECK(accepts(vocab, upper, std::string("-") + magnitude) == allowed);
  }
  CHECK(!accepts(vocab, lower, "10000000000000000"));
  CHECK(!accepts(vocab, upper, "-10000000000000000"));
  const auto offset = compile(R"({"type":"integer","minimum":1001})");
  CHECK(!accepts(vocab, offset, "1000"));
  CHECK(accepts(vocab, offset, "1001"));
  const auto array = compile(
      R"({"type":"array","items":{"enum":[true,null]},"minItems":1,"maxItems":2})");
  CHECK(accepts(vocab, array, "[true,null]"));
  CHECK(!accepts(vocab, array, "[]"));
  CHECK(!accepts(vocab, array, "[true,true,true]"));
  CHECK(!accepts(vocab, array, "[false]"));
  const auto zeros = [](size_t count) {
    std::string text = "[0";
    for (size_t i = 1; i < count; ++i)
      text += ",0";
    return text + "]";
  };
  const auto max_array =
      compile(R"({"type":"array","items":{"const":0},"maxItems":4096})");
  CHECK(accepts(vocab, max_array, "[]"));
  CHECK(accepts(vocab, max_array, zeros(4096)));
  CHECK(!accepts(vocab, max_array, zeros(4097)));
  const auto min_array =
      compile(R"({"type":"array","items":{"const":0},"minItems":4096})");
  CHECK(!accepts(vocab, min_array, zeros(4095)));
  CHECK(accepts(vocab, min_array, zeros(4096)));
  CHECK(accepts(vocab, min_array, zeros(4097)));
  const auto ref = compile(
      R"({"$defs":{"a/b":{"type":["string","null"]}},"$ref":"#/$defs/a~1b"})");
  CHECK(accepts(vocab, ref, "null"));
  CHECK(accepts(vocab, ref, "\"ok\""));
  CHECK(!accepts(vocab, ref, "3"));
  const auto fragment =
      compile(R"({"$defs":{"a /b":{"const":true}},"$ref":"#/$defs/a%20~1b"})");
  CHECK(accepts(vocab, fragment, "true"));
  CHECK(!accepts(vocab, fragment, "false"));
  for (const char *malformed :
       {R"({"$defs":{"a%":{"const":true}},"$ref":"#/$defs/a%"})",
        R"({"$defs":{"a%2g":{"const":true}},"$ref":"#/$defs/a%2g"})"}) {
    try {
      compile(malformed);
      CHECK(false);
    } catch (const failure &e) {
      CHECK(e.status == AILO_INVALID_ARGUMENT &&
            std::string(e.what()).find("Malformed percent escape") !=
                std::string::npos);
    }
  }
  const auto alt = compile(
      R"({"anyOf":[{"const":true},{"type":"string","enum":["a","b"]}]})");
  CHECK(accepts(vocab, alt, "true"));
  CHECK(accepts(vocab, alt, "\"a\""));
  CHECK(!accepts(vocab, alt, "false"));
  CHECK(!accepts(vocab, alt, "\"c\""));
  const auto decimal = compile(R"({"enum":[1e-1,2.50,-0.00]})");
  CHECK(accepts(vocab, decimal, "0.1"));
  CHECK(accepts(vocab, decimal, "2.5"));
  for (const char *rounded : {R"({"const":0.10000000000000001})",
                              R"({"enum":[{"value":0.10000000000000001}]})",
                              R"({"const":9223372036854775808123})"}) {
    try {
      compile(rounded);
      CHECK(false);
    } catch (const failure &e) {
      CHECK(e.status == AILO_INVALID_ARGUMENT &&
            std::string(e.what()).find("cannot be represented exactly") !=
                std::string::npos);
    }
  }
  auto budgeted = ailo_request_default();
  budgeted.output_format = AILO_OUTPUT_JSON_SCHEMA;
  budgeted.json_schema =
      R"({"type":"object","properties":{"a":{"const":1},"b":{"const":2}}})";
  const auto grammar = output_grammar(budgeted);
  CHECK(output_grammar(budgeted, grammar.size()) == grammar);
  try {
    output_grammar(budgeted, grammar.size() - 1);
    CHECK(false);
  } catch (const failure &e) {
    CHECK(e.status == AILO_OUT_OF_RANGE &&
          std::string(e.what()).find("Compiled JSON grammar") !=
              std::string::npos);
  }
  const char *reused =
      R"({"$defs":{"word":{"const":"hello"}},"anyOf":[{"$ref":"#/$defs/word"},{"$ref":"#/$defs/word"}]})";
  CHECK(schema_document(reused, true, 4096) ==
        R"({"anyOf":[{"const":"hello"},{"const":"hello"}]})");
  try {
    schema_document(reused, true, 512);
    CHECK(false);
  } catch (const failure &e) {
    CHECK(e.status == AILO_OUT_OF_RANGE &&
          std::string(e.what()).find("byte budget") != std::string::npos);
  }
  const auto additional = compile(
      R"({"type":"object","properties":{"x":{"type":"boolean"}},"additionalProperties":{"type":"null"}})");
  CHECK(accepts(vocab, additional, "{\"z\":null}"));
  CHECK(!accepts(vocab, additional, "{\"z\":true}"));
  const auto defaults =
      compile(R"({"type":"object","properties":{"x":{"type":"boolean"}}})");
  CHECK(accepts(vocab, defaults, "{\"z\":1}"));
  std::string wide_source = R"({"type":"object","properties":{)";
  for (int i = 0; i < 256; ++i) {
    if (i)
      wide_source += ',';
    wide_source += "\"field" + std::to_string(i) + "\":{\"const\":true}";
  }
  const auto wide_optional = compile((wide_source + "}}").c_str());
  CHECK(accepts(vocab, wide_optional, "{}"));
  CHECK(accepts(vocab, wide_optional, R"({"field255":true})"));
  CHECK(accepts(
      vocab, wide_optional,
      R"({"field0":true,"field128":true,"field255":true,"x":1,"y":2})"));
  CHECK(!accepts(vocab, wide_optional, R"({"field255":123})"));
  const auto wide_required = compile(
      (wide_source + R"(},"required":["field0"],"additionalProperties":false})")
          .c_str());
  CHECK(accepts(vocab, wide_required, R"({"field0":true,"field255":true})"));
  CHECK(!accepts(vocab, wide_required, R"({"field255":true})"));
  const auto star = compile(
      R"({"type":"object","properties":{"*":{"type":"boolean"}},"required":["*"]})");
  CHECK(accepts(vocab, star, R"({"*":true,"x":1})"));
  CHECK(!accepts(vocab, star, R"({"*":1})"));
  CHECK(!accepts(vocab, star, R"({"x":1})"));
  const auto empty_name = compile(
      R"({"type":"object","properties":{"":{"const":7}},"required":[""]})");
  CHECK(accepts(vocab, empty_name, R"({"":7})"));
  CHECK(!accepts(vocab, empty_name, "7"));
  const auto reserved = compile(
      R"({"type":"object","properties":{"integral_part":{"const":true},"amount":{"type":"number"}},"required":["integral_part","amount"]})");
  CHECK(accepts(vocab, reserved, R"({"integral_part":true,"amount":1})"));
  CHECK(!accepts(vocab, reserved, R"({"integral_part":true,"amount":true})"));
  const std::string long_key(1024, 'x');
  const auto long_source =
      R"({"type":"object","properties":{")" + long_key +
      R"(":{"type":"boolean"}},"additionalProperties":{"type":"integer"}})";
  const auto long_property = compile(long_source.c_str());
  CHECK(accepts(vocab, long_property, "{\"" + long_key + "\":true}"));
  CHECK(!accepts(vocab, long_property, "{\"" + long_key + "\":4}"));
  CHECK(accepts(vocab, long_property,
                "{\"" + long_key.substr(0, 1023) + "\":4}"));

  const auto escaped = compile(
      R"({"type":"object","properties":{"x":{"type":"boolean"},"xyz":{"type":"boolean"},"\u00e9":{"type":"boolean"},"\uD83D\uDE03":{"type":"boolean"},"\n":{"type":"boolean"}},"additionalProperties":{"type":"integer"}})");
  for (const char *name : {"x", R"(\u0078)", R"(\u0078yz)", R"(\u00E9)",
                           R"(\uD83d\uDe03)", R"(\u000a)", R"(\n)"}) {
    const std::string key = std::string("{\"") + name + "\":";
    CHECK(accepts(vocab, escaped, key + "true}"));
    CHECK(!accepts(vocab, escaped, key + "1}"));
  }
  for (const char *other : {"", R"(\u0078y)", R"(\u0078yaw)", R"(\u0079)",
                            R"(\uD83D\uDE04)", R"(\uD83E\uDE03)"}) {
    const std::string key = std::string("{\"") + other + "\":";
    CHECK(accepts(vocab, escaped, key + "1}"));
    CHECK(!accepts(vocab, escaped, key + "true}"));
  }
  for (const char *empty_type :
       {R"({"type":""})", R"({"type":["integer",""]})"}) {
    try {
      compile(empty_type);
      CHECK(false);
    } catch (const failure &e) {
      CHECK(e.status == AILO_INVALID_ARGUMENT);
    }
  }
  for (
      const char *invalid :
      {R"({"type":"number","minimum":1})",
       R"({"oneOf":[{"type":"number"},{"type":"integer"}]})",
       R"({"type":"string","pattern":"^a$"})",
       R"({"type":"object","properties":{"x":{"type":"integer","multipleOf":2}}})",
       R"({"type":"integer","minimum":4,"maximum":3})",
       R"({"type":"object","required":["missing"]})",
       R"({"type":"array","minItems":2,"maxItems":1})",
       R"({"$defs":{"x":{"$ref":"#/$defs/x"}},"$ref":"#/$defs/x"})",
       R"({"$ref":"https://example.invalid/schema"})",
       R"({"$ref":"#/$defs/missing"})", R"({"type":"string","type":"integer"})",
       R"({"type":"string","const":1})", R"({"type":"string","unknown":true})",
       "{"}) {
    try {
      compile(invalid);
      CHECK(false);
    } catch (const failure &e) {
      CHECK(e.status == AILO_INVALID_ARGUMENT || e.status == AILO_UNSUPPORTED);
    }
  }
  const std::string oversized(65537, ' ');
  try {
    compile(oversized.c_str());
    CHECK(false);
  } catch (const failure &e) {
    CHECK(e.status == AILO_OUT_OF_RANGE);
  }
  json_validation incomplete(1024);
  incomplete.push("{", 1);
  try {
    incomplete.finish();
    CHECK(false);
  } catch (const failure &e) {
    CHECK(e.status == AILO_MODEL_FAILED);
  }
}

struct observation {
  std::string text;
  unsigned deltas = 0, complete = 0;
  unsigned choice_deltas = 0, prompt_base = 0, token_events = 0;
  int action = 1;
};
int observe(void *data, const ailo_event *event) {
  auto &seen = *static_cast<observation *>(data);
  if (event->kind == AILO_EVENT_CHOICE_BEGIN) {
    seen.choice_deltas = 0;
    seen.prompt_base = event->usage.completion_tokens.lo;
  }
  if (event->kind == AILO_EVENT_TOKEN) {
    CHECK(event->token && event->token->top_count > 0 &&
          event->token->top_count <= 5);
    CHECK(std::isfinite(event->token->chosen.logprob) &&
          event->token->chosen.logprob <= 0);
    if (!seen.token_events)
      CHECK(event->token->chosen.logprob == 0);
    ++seen.token_events;
  }
  if (event->kind == AILO_EVENT_TEXT_DELTA) {
    ++seen.deltas;
    seen.text.append(static_cast<const char *>(event->data), event->size);
    CHECK(event->usage.completion_tokens.lo ==
          seen.prompt_base + ++seen.choice_deltas);
    return seen.action;
  }
  if (event->kind == AILO_EVENT_RUN_END)
    ++seen.complete;
  return 1;
}

void receiver_contract(const char *path) {
  ailo_client_config config{};
  config.source.local_path = path;
  config.backend = AILO_BACKEND_CPU;
  ailo_client *raw = nullptr;
  ailo_error error{};
  CHECK(ailo_client_new(&config, &raw, &error) == AILO_OK);
  std::unique_ptr<ailo_client, decltype(&ailo_client_destroy)> client(
      raw, ailo_client_destroy);
  ailo_content content{AILO_CONTENT_TEXT, "hello", 5, nullptr};
  ailo_item item{};
  item.content = &content;
  item.content_count = 1;
  auto request = ailo_request_default();
  request.items = &item;
  request.item_count = 1;
  request.temperature = 0;
  request.max_tokens = 32;
  request.output_format = AILO_OUTPUT_JSON_SCHEMA;
  request.json_schema = R"({"const":{"answer":4}})";
  request.logprobs = 1;
  request.top_logprobs = 5;
  ailo_logit_bias bias[] = {{2, 100}};
  request.logit_bias = bias;
  request.logit_bias_count = 1;
  ailo_run_info info{};
  observation seen;
  CHECK(client->generate(client.get(), &request, observe, &seen, &info,
                         &error) == AILO_OK);
  CHECK(seen.text == "{\"answer\":4}" && seen.deltas == seen.text.size());
  CHECK(info.finish_reason == AILO_FINISH_STOP && seen.complete == 1);
  CHECK(seen.token_events == seen.deltas + 1);
  request.candidates = 2;
  seen = {};
  CHECK(client->generate(client.get(), &request, observe, &seen, &info,
                         &error) == AILO_OK);
  CHECK(seen.text == "{\"answer\":4}{\"answer\":4}" &&
        info.completed_candidates == 2);
  request.candidates = 1;
  for (int action : {0, -1}) {
    seen = {};
    seen.action = action;
    CHECK(client->generate(client.get(), &request, observe, &seen, &info,
                           &error) ==
          (action ? AILO_SINK_FAILED : AILO_CANCELLED));
    CHECK(seen.deltas == 1 && !seen.complete);
  }
  request.max_tokens = 1;
  seen = {};
  CHECK(client->generate(client.get(), &request, observe, &seen, &info,
                         &error) == AILO_OK);
  CHECK(seen.text == "{" && info.finish_reason == AILO_FINISH_LENGTH);
  request.max_tokens = 32;
  const char *stop[] = {"4"};
  request.stop = stop;
  request.stop_count = 1;
  seen = {};
  CHECK(client->generate(client.get(), &request, observe, &seen, &info,
                         &error) == AILO_MODEL_FAILED);
  CHECK(!seen.complete && !info.completed_candidates);
  request.stop = nullptr;
  request.stop_count = 0;
  seen = {};
  CHECK(client->generate(client.get(), &request, observe, &seen, &info,
                         &error) == AILO_OK);
  CHECK(seen.text == "{\"answer\":4}");
  // Grammar matching includes special-token text. Suppressing a matched BOS
  // piece would silently change this constant to an empty JSON string.
  request.json_schema = R"({"const":"<s>"})";
  ailo_logit_bias special_bias[] = {{1, 100}, {2, 100}};
  request.logit_bias = special_bias;
  request.logit_bias_count = 2;
  seen = {};
  CHECK(client->generate(client.get(), &request, observe, &seen, &info,
                         &error) == AILO_OK);
  CHECK(seen.text == "\"<s>\"");
  request.output_format = AILO_OUTPUT_JSON_OBJECT;
  request.json_schema = nullptr;
  ailo_logit_bias object_bias[] = {{2, 100}, {100, -100}, {128, 100}};
  request.logit_bias = object_bias;
  request.logit_bias_count = 3;
  seen = {};
  CHECK(client->generate(client.get(), &request, observe, &seen, &info,
                         &error) == AILO_OK);
  CHECK(seen.text == "{}" && info.finish_reason == AILO_FINISH_STOP);

  request.output_format = AILO_OUTPUT_JSON_SCHEMA;
  request.json_schema = R"({"const":"\u00e9"})";
  request.logprobs = 0;
  request.top_logprobs = 0;
  request.logit_bias = nullptr;
  request.logit_bias_count = 0;
  auto append_text = [](void *user, const ailo_event *event) {
    if (event->kind == AILO_EVENT_TEXT_DELTA)
      static_cast<std::string *>(user)->append(
          static_cast<const char *>(event->data), event->size);
    return 1;
  };
  std::string utf8;
  request.max_tokens = 2;
  CHECK(client->generate(client.get(), &request, append_text, &utf8, &info,
                         &error) == AILO_OK);
  CHECK(utf8 == "\"" && info.finish_reason == AILO_FINISH_LENGTH &&
        info.usage.completion_tokens.lo == 2);
  utf8.clear();
  request.max_tokens = 32;
  CHECK(client->generate(client.get(), &request, append_text, &utf8, &info,
                         &error) == AILO_OK);
  CHECK(utf8 == "\"\xc3\xa9\"" && info.finish_reason == AILO_FINISH_STOP);
}

int main(int argc, char **argv) {
  try {
    CHECK(argc == 2);
    ailo_client_config config{};
    config.source.local_path = argv[1];
    config.backend = AILO_BACKEND_CPU;
    state self(config, nullptr);
    self.ensure_loaded();
    grammar_contract(llama_model_get_vocab(self.model.get()));
    receiver_contract(argv[1]);
    std::puts("Schema constraints, immediate deltas, incomplete output and "
              "failure recovery passed");
  } catch (const std::exception &e) {
    std::fprintf(stderr, "schema: %s\n", e.what());
    return 1;
  }
}
