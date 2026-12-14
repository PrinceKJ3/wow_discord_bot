#include <api_request_wow.h>
#include <character_db.h>
#include <cstdlib>
#include <discord_bot.hpp>
#include <iostream>
#include <string>
#include <wow_api_types.h>
// Usage:
//   wow_api                          sync default guild into wow.db
//   wow_api guild <guild-slug> [db]  sync a guild roster + all members
//   wow_api char  <char-slug>  [db]  print one character's stored stats
//                                    (read-only; run a guild sync to refresh)
int main(int argc, char **argv) {
  std::string mode = argc > 1 ? argv[1] : "update";
  std::string target = argc > 2 ? argv[2] : "two-gruuls-one-lair";
  std::string db_path = argc > 3 ? argv[3] : "wow.db";
  guild two_gruuls_one_lair("two-gruuls-one-lair", "wow.db");
  discord_bot wow_bot(std::getenv("DISCORD_TOKEN"));
  int n = 1;
  try {
    if (mode == "char") {
      nlohmann::json stats =
          CharacterDB(db_path, /*read_only=*/true).get_character_stats(target);
      if (stats.is_null()) {
        std::cerr << "No stats for " << target << " in " << db_path
                  << std::endl;
        return 1;
      }
      std::cout << stats.dump(4) << std::endl;
      return 0;
    }
    if (mode == "update") {
      n = sync_guild_to_db(target, db_path);
      std::cout << "Synced " << n << " characters from " << target << " -> "
                << db_path << std::endl;
      n = n > 0 ? 0 : 1;
    }
    if (mode == "members") {
      for (const auto &x : two_gruuls_one_lair.member_ids) {
        std::cout << CharacterDB(db_path, true).get_name(x) << std::endl;
      }
      if (two_gruuls_one_lair.publish()) {
        std::cout << "upload failed" << std::endl;
      }
      return 0;
    }
    std::cerr << "unknown mode: " << mode << " (use update|char|members)"
              << std::endl;
  } catch (const std::exception &e) {
    std::cerr << "error: " << e.what() << std::endl;
  }
  // wow_bot.bot.on_slashcommand([](const dpp::slashcommand_t &event) {
  //   if (event.command.get_command_name() == "ping") {
  //     event.reply("Pong!");
  //   }
  // });
  //
  // wow_bot.bot.on_ready([&wow_bot](const dpp::ready_t &event) {
  //   if (dpp::run_once<struct register_bot_commands>()) {
  //     wow_bot.bot.global_command_create(
  //         dpp::slashcommand("ping", "Ping pong!", wow_bot.bot.me.id));
  //   }
  // });

  return n;
}
