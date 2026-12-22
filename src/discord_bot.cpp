#include <discord_bot.hpp>
#include <dpp/dpp.h>
#include <thread>

discord_bot::discord_bot(std::string auth_token)
    : bot(auth_token, dpp::i_default_intents | dpp::i_message_content) {
  token = auth_token;
}
int discord_bot::start() {
  bot.on_log(dpp::utility::cout_logger());

  bot.start(dpp::st_wait);
  return 0;
}
void discord_bot::create_command(guild *guild_name,
                                 OllamaDBAssistant *assistant) {
  bot.on_slashcommand([this, guild_name,
                       assistant](const dpp::slashcommand_t &event) {
    if (event.command.get_command_name() == "ask") {
      auto param = event.get_parameter("question");
      if (!std::holds_alternative<std::string>(param)) {
        event.reply("Please provide a question, e.g. /ask question:who has "
                    "the most stamina?");
        return;
      }
      if (!assistant) {
        event.reply("The /ask assistant is not available right now.");
        return;
      }
      std::string question = std::get<std::string>(param);
      // The model can take far longer than Discord's 3-second reply window:
      // acknowledge now ("Bot is thinking..."), answer from another thread.
      event.thinking();
      std::thread([this, event, assistant, question] {
        std::string text;
        {
          std::lock_guard<std::mutex> lock(ask_mutex);
          OllamaDBAssistant::Answer ans = assistant->ask(question);
          if (!ans.error.empty())
            bot.log(dpp::ll_warning, "/ask failed: " + ans.error +
                                         " (sql: " + ans.sql + ")");
          text = ans.text;
        }
        if (text.empty())
          text = "I couldn't come up with an answer to that.";
        event.edit_original_response(dpp::message(text));
      }).detach();
      return;
    }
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

      dpp::slashcommand ask_cmd(
          "ask", "Ask a question about the guild's characters", bot.me.id);
      ask_cmd.add_option(dpp::command_option(dpp::co_string, "question",
                                             "Your question",
                                             /*required=*/true));
      bot.global_command_create(ask_cmd);
    }
  });
}
