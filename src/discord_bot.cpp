#include <discord_bot.hpp>
#include <dpp/dpp.h>

discord_bot::discord_bot(std::string auth_token)
    : bot(auth_token, dpp::i_default_intents | dpp::i_message_content) {
  token = auth_token;
}
int discord_bot::start() {
  bot.on_log(dpp::utility::cout_logger());

  bot.start(dpp::st_wait);
  return 0;
}
void discord_bot::create_command(guild *guild_name) {
  bot.on_slashcommand([guild_name](const dpp::slashcommand_t &event) {
    if (event.command.get_command_name() == "get-stat") {
      auto param = event.get_parameter("stat");
      if (!std::holds_alternative<std::string>(param)) {
        event.reply("Please provide a stat, e.g. /get-stat stat:health");
        return;
      }
      std::string stat = std::get<std::string>(param);
      event.reply(guild_name->sort(stat));
    }
  });
  bot.on_ready([this](const dpp::ready_t &event) {
    if (dpp::run_once<struct register_bot_commands>()) {
      dpp::slashcommand cmd("get-stat", "Returns ordered list of stats",
                            bot.me.id);
      dpp::command_option stat_opt(dpp::co_string, "stat", "Stat to sort by",
                                   /*required=*/true);
      // {display name, character_stats column}; Discord allows max 25
      const std::pair<const char *, const char *> stats[] = {
          {"Health", "health"},
          {"Power", "power"},
          {"Strength", "strength"},
          {"Agility", "agility"},
          {"Stamina", "stamina"},
          {"Intellect", "intellect"},
          {"Spirit", "spirit"},
          {"Armor", "armor"},
          {"Defense", "defense"},
          {"Attack Power", "attack_power"},
          {"Ranged Attack Power", "ranged_attack_power"},
          {"Spell Power", "spell_power"},
          {"Spell Healing", "spell_healing"},
          {"Spell Penetration", "spell_penetration"},
          {"Fire Resistance", "fire_resistance"},
          {"Frost Resistance", "frost_resistance"},
          {"Nature Resistance", "nature_resistance"},
          {"Shadow Resistance", "shadow_resistance"},
          {"Arcane Resistance", "arcane_resistance"},
      };
      for (const auto &[label, column] : stats) {
        stat_opt.add_choice(
            dpp::command_option_choice(label, std::string(column)));
      }
      cmd.add_option(stat_opt);
      bot.global_command_create(cmd);
    }
  });
}
