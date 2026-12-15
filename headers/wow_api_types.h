#pragma once
#include <string>
#include <unordered_map>
#include <vector>

class CharacterDB;

enum class guild_rank { Warchief, Council, General, Senior_General, Grunt };

class character_wow {
private:
  long long id = 0;

public:
  std::string name;
  std::string class_character;
  int level = 0;
  guild_rank rank = guild_rank::Grunt;

  // Loads id/name/class/level/rank from the db; throws if slug isn't stored.
  character_wow(const CharacterDB &db, const std::string &slug);
  void update_character_data(std::vector<std::string> char_info);
};

class guild {
private:
  int bank_balance;
  std::string database_path;

public:
  int number_of_members;
  std::string guild_name;
  std::vector<long long> member_ids;
  guild(const std::string &name, const std::string &db_path);
  int publish();
  std::string sort(std::string stat);
};
