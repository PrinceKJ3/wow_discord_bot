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
  CharacterDB db(db_path, true);
  guild_name = name;
  member_ids = db.get_character_ids();
  bank_balance = 0;
  number_of_members = member_ids.size();
}

int guild::publish() {
  this->sort("health");
  return 0;
}

void guild::sort(std::string stat) {}
