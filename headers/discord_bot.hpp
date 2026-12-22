#pragma once
#include <dpp/dpp.h>
#include <mutex>
#include <ollama_db_assistant.h>
#include <string>
#include <wow_api_types.h>
class discord_bot {
private:
  std::string token;
  // CPU-only Ollama: run one /ask at a time instead of piling up requests.
  std::mutex ask_mutex;

public:
  dpp::cluster bot;
  discord_bot(std::string auth_token);
  int start();
  void create_command();
  // assistant may be null; /ask then replies that it is unavailable.
  void create_command(guild *guild_name, OllamaDBAssistant *assistant);
};
