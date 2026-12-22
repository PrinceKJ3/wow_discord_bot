#include "ollama_db_assistant.h"
#include <cctype>
#include <cpr/cpr.h>
#include <cstdlib>
#include <fstream>
#include <sstream>
#include <stdexcept>

using json = nlohmann::json;

namespace {

std::string env_or(const char *name, const std::string &fallback) {
  const char *v = std::getenv(name);
  return (v && *v) ? std::string(v) : fallback;
}

std::string read_file(const std::string &path) {
  std::ifstream in(path);
  if (!in)
    throw std::runtime_error("cannot open " + path);
  std::stringstream ss;
  ss << in.rdbuf();
  return ss.str();
}

std::string trim(const std::string &s) {
  size_t b = s.find_first_not_of(" \t\r\n");
  if (b == std::string::npos)
    return "";
  size_t e = s.find_last_not_of(" \t\r\n");
  return s.substr(b, e - b + 1);
}

// Models sometimes wrap SQL in ```sql fences even when asked not to.
std::string strip_code_fences(std::string s) {
  s = trim(s);
  if (s.rfind("```", 0) == 0) {
    size_t nl = s.find('\n');
    s = nl == std::string::npos ? "" : s.substr(nl + 1);
    size_t end = s.rfind("```");
    if (end != std::string::npos)
      s = s.substr(0, end);
  }
  return trim(s);
}

const char *SQL_SYSTEM_PROMPT = R"(You translate questions about a World of Warcraft guild into SQLite queries.
Rules:
- Output exactly one read-only SELECT (or WITH ... SELECT) statement.
- Use only the tables and columns in the schema below.
- The characters table holds ONLY identity info (name, class, race, level, guild_rank, ...).
  Stats (health, stamina, strength, crit, resistances, ...) are in character_stats.
  Gear is in character_equipment, professions in character_professions, recipes in character_recipes.
- Every character_* table links to characters via character_id = characters.id.
  Always JOIN characters to get the character's name and surname, e.g.:
  SELECT c.name, c.surname, s.stamina FROM characters c JOIN character_stats s ON s.character_id = c.id ORDER BY s.stamina DESC LIMIT 5
- Whenever the result lists characters, select BOTH c.name and c.surname.
- The guild master is the character with characters.guild_rank = 0.
- Match names case-insensitively, e.g. lower(c.name) = lower('Indreaus').
  If the question gives a full name, match it against both columns:
  lower(c.name || ' ' || c.surname) = lower('Indreaus Stormborn').
- Never select raw_json columns.
- Add a LIMIT of at most 50 unless the question asks for a count or aggregate.

Schema:
)";

const char *ANSWER_SYSTEM_PROMPT =
    R"(You answer questions about a World of Warcraft guild for a Discord channel.
You are given the question, the SQL that was run, and its result rows as JSON.
Answer using only those rows. Be concise (Discord messages max 2000 characters).
Use a short list when there are several results. If the rows are empty, say no matching data was found.
Always refer to a character by full name, name then surname (e.g. "Indreaus Stormborn"), never by first name alone.)";

} // namespace

OllamaDBAssistant::OllamaDBAssistant(const std::string &db_path,
                                     const std::string &schema_path,
                                     std::string model, std::string host)
    : schema_(read_file(schema_path)),
      model_(model.empty() ? env_or("OLLAMA_MODEL", "qwen2.5-coder:7b")
                           : std::move(model)),
      host_(host.empty() ? env_or("OLLAMA_HOST", "http://localhost:11434")
                         : std::move(host)) {
  if (host_.rfind("http", 0) != 0)
    host_ = "http://" + host_; // OLLAMA_HOST is often just "127.0.0.1:11434"
  // Read-only: model-generated SQL can never modify the database.
  if (sqlite3_open_v2(db_path.c_str(), &db_, SQLITE_OPEN_READONLY, nullptr) !=
      SQLITE_OK) {
    std::string msg = db_ ? sqlite3_errmsg(db_) : "out of memory";
    sqlite3_close(db_);
    throw std::runtime_error("cannot open " + db_path + ": " + msg);
  }
  sqlite3_busy_timeout(db_, 5000); // the sync may be writing concurrently
}

OllamaDBAssistant::~OllamaDBAssistant() { sqlite3_close(db_); }

std::string OllamaDBAssistant::chat(const json &messages,
                                    const json &format) const {
  json body = {{"model", model_},
               {"messages", messages},
               {"stream", false},
               {"options", {{"temperature", 0}, {"num_ctx", num_ctx_}}}};
  if (!format.is_null())
    body["format"] = format;

  cpr::Response r = cpr::Post(cpr::Url{host_ + "/api/chat"},
                              cpr::Header{{"Content-Type", "application/json"}},
                              cpr::Body{body.dump()},
                              cpr::Timeout{timeout_ms_});
  if (r.error)
    throw std::runtime_error("Ollama request failed: " + r.error.message);
  if (r.status_code != 200)
    throw std::runtime_error("Ollama returned HTTP " +
                             std::to_string(r.status_code) + ": " + r.text);
  json res = json::parse(r.text, nullptr, /*allow_exceptions=*/false);
  if (!res.contains("message") || !res["message"].contains("content"))
    throw std::runtime_error("unexpected Ollama response: " + r.text);
  return res["message"]["content"].get<std::string>();
}

std::string OllamaDBAssistant::generate_sql(const std::string &question) const {
  // Structured output: forces {"sql": "..."} so there's no prose to strip.
  json format = {{"type", "object"},
                 {"properties", {{"sql", {{"type", "string"}}}}},
                 {"required", {"sql"}}};
  json messages = json::array(
      {{{"role", "system"}, {"content", std::string(SQL_SYSTEM_PROMPT) + schema_}},
       {{"role", "user"}, {"content", question}}});

  std::string content = chat(messages, format);
  json parsed = json::parse(content, nullptr, false);
  std::string sql = parsed.is_object() && parsed.contains("sql") &&
                            parsed["sql"].is_string()
                        ? parsed["sql"].get<std::string>()
                        : content; // older Ollama without schema support
  sql = strip_code_fences(sql);
  while (!sql.empty() && (sql.back() == ';' || std::isspace(
                                                   static_cast<unsigned char>(
                                                       sql.back()))))
    sql.pop_back();
  return sql;
}

json OllamaDBAssistant::run_query(const std::string &sql,
                                  bool &truncated) const {
  sqlite3_stmt *stmt = nullptr;
  const char *tail = nullptr;
  if (sqlite3_prepare_v2(db_, sql.c_str(), -1, &stmt, &tail) != SQLITE_OK) {
    std::string msg = sqlite3_errmsg(db_);
    sqlite3_finalize(stmt);
    throw std::runtime_error("invalid SQL: " + msg);
  }
  if (!stmt)
    throw std::runtime_error("empty SQL");
  if (tail && !trim(tail).empty()) {
    sqlite3_finalize(stmt);
    throw std::runtime_error("only one statement is allowed");
  }
  if (!sqlite3_stmt_readonly(stmt)) {
    sqlite3_finalize(stmt);
    throw std::runtime_error("only read-only queries are allowed");
  }

  json rows = json::array();
  truncated = false;
  int cols = sqlite3_column_count(stmt);
  int rc;
  while ((rc = sqlite3_step(stmt)) == SQLITE_ROW) {
    if (static_cast<int>(rows.size()) >= max_rows_) {
      truncated = true;
      break;
    }
    json row = json::object();
    for (int i = 0; i < cols; ++i) {
      const char *name = sqlite3_column_name(stmt, i);
      switch (sqlite3_column_type(stmt, i)) {
      case SQLITE_INTEGER:
        row[name] = sqlite3_column_int64(stmt, i);
        break;
      case SQLITE_FLOAT:
        row[name] = sqlite3_column_double(stmt, i);
        break;
      case SQLITE_NULL:
        row[name] = nullptr;
        break;
      default: // TEXT / BLOB
        row[name] = reinterpret_cast<const char *>(sqlite3_column_text(stmt, i));
      }
    }
    rows.push_back(std::move(row));
  }
  if (rc != SQLITE_ROW && rc != SQLITE_DONE) {
    std::string msg = sqlite3_errmsg(db_);
    sqlite3_finalize(stmt);
    throw std::runtime_error("query failed: " + msg);
  }
  sqlite3_finalize(stmt);
  return rows;
}

std::string OllamaDBAssistant::summarize(const std::string &question,
                                         const std::string &sql,
                                         const json &rows,
                                         bool truncated) const {
  std::string user = "Question: " + question + "\n\nSQL:\n" + sql +
                     "\n\nRows (" + std::to_string(rows.size()) +
                     (truncated ? ", truncated" : "") + "):\n" + rows.dump();
  json messages =
      json::array({{{"role", "system"}, {"content", ANSWER_SYSTEM_PROMPT}},
                   {{"role", "user"}, {"content", user}}});
  return trim(chat(messages));
}

OllamaDBAssistant::Answer OllamaDBAssistant::ask(const std::string &question) {
  Answer ans;
  try {
    ans.sql = generate_sql(question);
    bool truncated = false;
    json rows;
    try {
      rows = run_query(ans.sql, truncated);
    } catch (const std::exception &e) {
      // One retry: give the model the error so it can fix its query.
      ans.sql = generate_sql(
          question + "\n\nYour previous query:\n" + ans.sql +
          "\nfailed with: " + e.what() +
          "\nCheck which table each column belongs to in the schema and "
          "write a corrected query.");
      rows = run_query(ans.sql, truncated);
    }
    ans.text = summarize(question, ans.sql, rows, truncated);
  } catch (const std::exception &e) {
    ans.error = e.what();
    ans.text = "Sorry, I couldn't answer that: " + ans.error;
  }
  if (ans.text.size() > 2000) // Discord message limit
    ans.text = ans.text.substr(0, 1997) + "...";
  return ans;
}
