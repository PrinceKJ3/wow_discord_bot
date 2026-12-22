#include <api_request_wow.h>
#include <character_db.h>
#include <cstdlib>
#include <discord_bot.hpp>
#include <iostream>
#include <memory>
#include <ollama_db_assistant.h>
#include <string>
#include <wow_api_types.h>
// Usage:
//   wow_api                          sync default guild into wow.db
//   wow_api guild <guild-slug> [db]  sync a guild roster + all members
//   wow_api char  <char-slug>  [db]  print one character's stored stats
//                                    (read-only; run a guild sync to refresh)
int main(int argc, char **argv) {
  std::string mode = argc > 1 ? argv[1] : "";
  std::string target = argc > 2 ? argv[2] : "two-gruuls-one-lair";
  std::string db_path =
      argc > 3 ? argv[3] : "/home/kumar/wow_discord_bot/wow.db";
  guild two_gruuls_one_lair("two-gruuls-one-lair",
                            "/home/kumar/wow_discord_bot/wow.db");

  try {
    //   if (mode == "char") {
    //     nlohmann::json stats =
    //         CharacterDB(db_path,
    //         /*read_only=*/true).get_character_stats(target);
    //     if (stats.is_null()) {
    //       std::cerr << "No stats for " << target << " in " << db_path
    //                 << std::endl;
    //       return 1;
    //     }
    //     std::cout << stats.dump(4) << std::endl;
    //     return 0;
    //   }
    if (mode == "update") {
      int n = 1;
      n = sync_guild_to_db(target, db_path);
      std::cout << "Synced " << n << " characters from " << target << " -> "
                << db_path << std::endl;
      return n > 0 ? 0 : 1;
    }
    //   if (mode == "members") {
    //     for (const auto &x : two_gruuls_one_lair.member_ids) {
    //       std::cout << CharacterDB(db_path, true).get_name(x) << std::endl;
    //     }
    //     if (two_gruuls_one_lair.publish()) {
    //       std::cout << "upload failed" << std::endl;
    //     }
    //     return 0;
    //   }
    //   std::cerr << "unknown mode: " << mode << " (use update|char|members)"
    //             << std::endl;
  } catch (const std::exception &e) {
    std::cerr << "error: " << e.what() << std::endl;
  }
  discord_bot wow_bot(std::getenv("WOW_DISCORD_BOT_TOKEN"));
  // /ask: answers questions about wow.db with a local Ollama model.
  std::unique_ptr<OllamaDBAssistant> assistant;
  try {
    assistant = std::make_unique<OllamaDBAssistant>(
        "/home/kumar/wow_discord_bot/wow.db",
        "/home/kumar/wow_discord_bot/wow.schema");
  } catch (const std::exception &e) {
    std::cerr << "/ask disabled: " << e.what() << std::endl;
  }
  wow_bot.create_command(&two_gruuls_one_lair, assistant.get());
  wow_bot.start();

  return 0;
}
