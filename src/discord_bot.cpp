#include <discord_bot.hpp>
#include <dpp/dpp.h>

discord_bot::discord_bot(std::string auth_token) : bot(auth_token) {
  token = auth_token;
}
int discord_bot::start() {
  bot.on_log(dpp::utility::cout_logger());

  bot.start(dpp::st_wait);
  return 0;
}
