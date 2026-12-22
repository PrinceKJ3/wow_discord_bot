#pragma once
#include <nlohmann/json.hpp>
#include <sqlite3.h>
#include <string>
#include <vector>

// Thin wrapper around a SQLite database holding WoW Forever character data.
// Each save_* method takes the raw JSON returned by the matching Blizzard
// endpoint and upserts it, so re-running a sync refreshes existing rows.
class CharacterDB {
public:
  // read_only opens an existing database without creating it or its schema;
  // it throws if the file doesn't exist, and every write fails.
  explicit CharacterDB(const std::string &path, bool read_only = false);
  ~CharacterDB();
  CharacterDB(const CharacterDB &) = delete;
  CharacterDB &operator=(const CharacterDB &) = delete;

  void begin();
  void commit();
  void rollback();

  // /data/wow/guild/{slug}/roster
  void save_guild_roster(const nlohmann::json &roster);
  // /profile/wow/character/{slug}
  void save_profile(const std::string &slug, const nlohmann::json &profile);
  // /profile/wow/character/{slug}/statistics
  void save_statistics(long long character_id, const nlohmann::json &stats);
  // /profile/wow/character/{slug}/equipment
  void save_equipment(long long character_id, const nlohmann::json &equipment);
  // /profile/wow/character/{slug}/professions
  void save_professions(long long character_id, const nlohmann::json &profs);
  // /profile/wow/character/{slug}/pvp-summary
  void save_pvp_summary(long long character_id, const nlohmann::json &pvp);
  // /profile/wow/character/{slug}/achievements/statistics
  // One row per statistic (total deaths, quests completed, ...).
  void save_achievement_statistics(long long character_id,
                                   const nlohmann::json &stats);

  // Every character id in the database, ascending.
  std::vector<long long> get_character_ids() const;

  // Stats for one character (looked up by slug) as a flat JSON object:
  // name/class/level plus every character_stats column except raw_json.
  // Returns null if the character or its stats aren't in the database.
  nlohmann::json get_character_stats(const std::string &slug) const;

  // Names of the numeric (INTEGER/REAL) stat columns in character_stats, in
  // table order, e.g. "health", "strength", "melee_crit". Each one is a valid
  // key into get_character_stats(). Excludes character_id, power_type,
  // raw_json and updated_at.
  std::vector<std::string> get_available_stats() const;

  // Core row for one character (looked up by slug): id, name, class, level,
  // guild_rank. Returns null if the character isn't in the database.
  nlohmann::json get_character(const std::string &slug) const;

  // Slug of the character with this id (e.g. "indreaus-stormborn").
  // Throws std::out_of_range if the character isn't in the database.
  std::string get_slug(long long character_id) const;

  // Display name of the character with this id: "Name Surname", or just
  // "Name" if it has no surname. Throws std::out_of_range if the character
  // isn't in the database.
  std::string get_name(long long character_id) const;

private:
  sqlite3 *db_ = nullptr;
  void exec(const std::string &sql);
  void create_schema();
};
