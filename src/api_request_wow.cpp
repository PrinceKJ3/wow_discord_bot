#include <api_request_wow.h>
#include <auth.h>
#include <cpr/cpr.h>
#include <iostream>
#include <nlohmann/json.hpp>

static std::string access_token;

void update_character_data(std::string character_slug) {
  access_token = get_Oauth_token();
  // std::string character_name = "indreaus-stormborn";
  cpr::Response api_res =
      cpr::Get(cpr::Url{"https://us.api.blizzard.com/profile/wow/character/" +
                        character_slug + "/statistics"},
               cpr::Bearer{access_token},
               cpr::Parameters{{"namespace", "profile-forever-us"},
                               {"locale", "en_US"}});
  nlohmann::json data = nlohmann::json::parse(api_res.text);
  if (api_res.error) {
    std::cout << "ERROR";
  }

  // std::cout << data["level"] << std::endl;
  std::cout << data.dump(4);
}
void update_guild_info() {

  access_token = get_Oauth_token();
  std::string guild_name = "two-gruuls-one-lair";
  cpr::Response api_res =
      cpr::Get(cpr::Url{"https://us.api.blizzard.com/data/wow/guild/" +
                        guild_name + "/roster"},
               cpr::Bearer{access_token},
               cpr::Parameters{{"namespace", "profile-forever-us"},
                               {"locale", "en_US"}});
  nlohmann::json data = nlohmann::json::parse(api_res.text);
  if (api_res.error) {
    std::cout << "ERROR";
  }
  // update_character_data(data["members"][0]["character"]["slug"]);
  // std::cout << data.dump(4) << std::endl;
  std::cout << data["members"].size() << std::endl;
}

// ---------------------------------------------------------------------------
// SQLite sync
// ---------------------------------------------------------------------------
#include <character_db.h>

namespace {
const std::string API_BASE = "https://us.api.blizzard.com";

// GET an API path; returns null json on HTTP / parse failure.
nlohmann::json api_get(const std::string &path, const std::string &token) {
  cpr::Response r =
      cpr::Get(cpr::Url{API_BASE + path}, cpr::Bearer{token},
               cpr::Parameters{{"namespace", "profile-forever-us"},
                               {"locale", "en_US"}});
  if (r.error || r.status_code != 200) {
    std::cerr << "GET " << path << " failed: "
              << (r.error ? r.error.message : std::to_string(r.status_code))
              << std::endl;
    return nullptr;
  }
  try {
    return nlohmann::json::parse(r.text);
  } catch (const nlohmann::json::exception &e) {
    std::cerr << "GET " << path << " bad JSON: " << e.what() << std::endl;
    return nullptr;
  }
}

// Each character is written in its own transaction, so one failure
// doesn't lose the rest of the sync.
bool sync_one(CharacterDB &db, const std::string &slug,
              const std::string &token) {
  const std::string base = "/profile/wow/character/" + slug;
  nlohmann::json profile = api_get(base, token);
  if (profile.is_null())
    return false;
  // Sub-resources are optional: a hidden/blank one just gets skipped.
  nlohmann::json stats = api_get(base + "/statistics", token);
  nlohmann::json equipment = api_get(base + "/equipment", token);
  nlohmann::json professions = api_get(base + "/professions", token);
  nlohmann::json pvp = api_get(base + "/pvp-summary", token);
  nlohmann::json ach_stats = api_get(base + "/achievements/statistics", token);

  try {
    db.begin();
    db.save_profile(slug, profile);
    long long id = profile.at("id").get<long long>();
    if (!stats.is_null())
      db.save_statistics(id, stats);
    if (!equipment.is_null())
      db.save_equipment(id, equipment);
    if (!professions.is_null())
      db.save_professions(id, professions);
    if (!pvp.is_null())
      db.save_pvp_summary(id, pvp);
    if (!ach_stats.is_null())
      db.save_achievement_statistics(id, ach_stats);
    db.commit();
  } catch (const std::exception &e) {
    db.rollback();
    std::cerr << "save " << slug << " failed: " << e.what() << std::endl;
    return false;
  }
  return true;
}
} // namespace

int sync_guild_to_db(const std::string &guild_slug,
                     const std::string &db_path) {
  CharacterDB db(db_path);
  std::string token = get_Oauth_token();

  nlohmann::json roster =
      api_get("/data/wow/guild/" + guild_slug + "/roster", token);
  if (roster.is_null())
    return 0;
  db.begin();
  db.save_guild_roster(roster);
  db.commit();

  int ok = 0;
  const auto &members = roster["members"];
  for (size_t i = 0; i < members.size(); ++i) {
    std::string slug = members[i]["character"]["slug"];
    std::cout << "[" << i + 1 << "/" << members.size() << "] " << slug
              << std::flush;
    bool good = sync_one(db, slug, token);
    ok += good;
    std::cout << (good ? " ok" : " FAILED") << std::endl;
  }
  return ok;
}
