#pragma once
#include <nlohmann/json.hpp>
#include <sqlite3.h>
#include <string>

// Answers natural-language questions about wow.db with a local Ollama model.
//
// The whole database is too large for a small model's context, so instead:
//   1. the model gets only the schema (wow.schema) plus the question and
//      writes one SQLite SELECT;
//   2. that query runs against a READ-ONLY connection to wow.db;
//   3. the model gets the (row-capped) results back and writes the answer.
//
// Each ask() blocks for as long as the model takes, so call it off the
// Discord event thread (e.g. after event.thinking()).
class OllamaDBAssistant {
public:
  struct Answer {
    std::string text;  // final answer for the user
    std::string sql;   // query the model generated (empty if it failed)
    std::string error; // non-empty if any step failed; text is then a
                       // user-facing explanation
  };

  // model / host default to $OLLAMA_MODEL / $OLLAMA_HOST, then to
  // "qwen2.5-coder:7b" / "http://localhost:11434".
  OllamaDBAssistant(const std::string &db_path, const std::string &schema_path,
                    std::string model = "", std::string host = "");
  ~OllamaDBAssistant();
  OllamaDBAssistant(const OllamaDBAssistant &) = delete;
  OllamaDBAssistant &operator=(const OllamaDBAssistant &) = delete;

  Answer ask(const std::string &question);

  // Rows beyond this are dropped before results go back to the model.
  void set_max_rows(int n) { max_rows_ = n; }
  // Context window sent as options.num_ctx (Ollama's default is small).
  void set_num_ctx(int n) { num_ctx_ = n; }
  // HTTP timeout per model call, in milliseconds.
  void set_timeout_ms(int ms) { timeout_ms_ = ms; }

private:
  sqlite3 *db_ = nullptr;
  std::string schema_;
  std::string model_;
  std::string host_;
  int max_rows_ = 50;
  int num_ctx_ = 8192;
  int timeout_ms_ = 120000;

  // POST /api/chat (non-streaming); returns message.content. `format` is
  // passed through as Ollama's structured-output schema when not null.
  std::string chat(const nlohmann::json &messages,
                   const nlohmann::json &format = nullptr) const;
  std::string generate_sql(const std::string &question) const;
  // Runs one read-only statement; returns rows as a JSON array of objects.
  // `truncated` is set if more than max_rows_ rows existed.
  nlohmann::json run_query(const std::string &sql, bool &truncated) const;
  std::string summarize(const std::string &question, const std::string &sql,
                        const nlohmann::json &rows, bool truncated) const;
};
