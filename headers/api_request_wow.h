#include <auth.h>
#include <cpr/cpr.h>
#include <string>

void update_character_data(std::string character_slug);
void update_guild_info();

// Fetches the guild roster and every member's profile, statistics, equipment,
// professions and PvP summary, and stores them in the SQLite db at db_path.
// Returns the number of characters synced successfully.
int sync_guild_to_db(const std::string &guild_slug, const std::string &db_path);
