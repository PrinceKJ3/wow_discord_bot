#pragma once
#include <dpp/dpp.h>
#include <string>
#include <wow_api_types.h>
class discord_bot {
private:
  std::string token;

public:
  dpp::cluster bot;
  discord_bot(std::string auth_token);
  int start();
  void create_command();
  void create_command(guild *guild_name);
};
