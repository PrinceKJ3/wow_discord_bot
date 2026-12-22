#include "wow_api_types.h"
#include <auth.h>
#include <character_db.h>
#include <cpr/cpr.h>
#include <iostream>
#include <nlohmann/json.hpp>
#include <stdexcept>
#include <utility>

character_wow::character_wow(const CharacterDB &db, const std::string &slug)
    : name(slug) {
  nlohmann::json row = db.get_character(slug);
  if (row.is_null())
    throw std::runtime_error("character not in db: " + slug);

  id = row["id"].get<long long>();
  name = row["name"].get<std::string>();
  // class is only filled by a profile sync; a roster-only row has NULL.
  if (row["class"].is_string())
    class_character = row["class"].get<std::string>();
  if (row["level"].is_number_integer())
    level = row["level"].get<int>();
  // Blizzard ranks are 0 (guild master) upward; the enum follows that order,
  // and anything past it counts as Grunt.
  if (row["guild_rank"].is_number_integer()) {
    int r = row["guild_rank"].get<int>();
    if (r >= 0 && r <= static_cast<int>(guild_rank::Grunt))
      rank = static_cast<guild_rank>(r);
  }
}

void character_wow::update_character_data(std::vector<std::string> char_info) {
  std::string access_token = get_Oauth_token();

  cpr::Response api_res = cpr::Get(
      cpr::Url{"https://us.api.blizzard.com/profile/wow/character/" + name},
      cpr::Bearer{access_token},
      cpr::Parameters{{"namespace", "profile-forever-us"},
                      {"locale", "en_US"}});
  if (api_res.error) {
    std::cerr << "ERROR: " << api_res.error.message << '\n';
    return;
  }
  nlohmann::json data = nlohmann::json::parse(api_res.text);
  std::cout << data.dump(4) << '\n';

  for (const auto &x : char_info) {
    api_res =
        cpr::Get(cpr::Url{"https://us.api.blizzard.com/profile/wow/character/" +
                          name + "/" + x},
                 cpr::Bearer{access_token},
                 cpr::Parameters{{"namespace", "profile-forever-us"},
                                 {"locale", "en_US"}});
    if (api_res.error) {
      std::cerr << "ERROR: " << api_res.error.message << '\n';
      continue;
    }
    std::cout << nlohmann::json::parse(api_res.text).dump(4) << '\n';
  }
}

guild::guild(const std::string &name, const std::string &db_path) {
  database_path = db_path;
  CharacterDB db(database_path, true);
  guild_name = name;
  member_ids = db.get_character_ids();
  bank_balance = 0;
  number_of_members = member_ids.size();
}

std::string guild::sort(std::string stat) {
  CharacterDB db(database_path, true);
  std::vector<std::pair<long long, int>> stat_list;
  std::string output = "";
  for (long long x : member_ids) {
    nlohmann::json character_stats = db.get_character_stats(db.get_slug(x));
    int value = 0;
    if (!character_stats[stat].is_null()) {
      value = character_stats[stat];
    }
    stat_list.push_back(std::make_pair(x, value));
  }
  std::sort(stat_list.begin(), stat_list.end(),
            [](const auto &a, const auto &b) {
              return a.second > b.second; // Use '>' for descending order
            });
  static const std::string medals[] = {"🥇", "🥈", "🥉"};
  std::size_t rank = 1;
  for (auto [id, value] : stat_list) {
    std::string char_name = db.get_name(id);
    std::string prefix =
        rank < 3 ? medals[rank] + " " : std::to_string(rank) + ": ";
    output += prefix + char_name + "- " + std::to_string(value) + "\n";
    ++rank;
  }
  std::cout << output << std::endl;
  return output;
}
