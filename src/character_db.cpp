#include "character_db.h"
#include <stdexcept>

using json = nlohmann::json;

namespace {

const char *SCHEMA = R"SQL(
PRAGMA foreign_keys = ON;

CREATE TABLE IF NOT EXISTS guilds (
    id          INTEGER PRIMARY KEY,
    slug        TEXT UNIQUE NOT NULL,
    name        TEXT NOT NULL,
    faction     TEXT,
    updated_at  TEXT NOT NULL DEFAULT (datetime('now'))
);

CREATE TABLE IF NOT EXISTS characters (
    id                    INTEGER PRIMARY KEY,
    slug                  TEXT UNIQUE NOT NULL,   -- name-surname, e.g. indreaus-stormborn
    name                  TEXT NOT NULL,
    surname               TEXT,
    gender                TEXT,
    faction               TEXT,
    race_id               INTEGER,
    race                  TEXT,
    class_id              INTEGER,
    class                 TEXT,
    level                 INTEGER,
    experience            INTEGER,
    achievement_points    INTEGER,
    ruleset               TEXT,
    is_remix              INTEGER,
    last_login_timestamp  INTEGER,                -- ms since epoch
    guild_id              INTEGER REFERENCES guilds(id),
    guild_rank            INTEGER,                -- 0 = guild master
    honorable_kills       INTEGER,
    pvp_rank              INTEGER,
    updated_at            TEXT NOT NULL DEFAULT (datetime('now'))
);

CREATE TABLE IF NOT EXISTS character_stats (
    character_id        INTEGER PRIMARY KEY REFERENCES characters(id) ON DELETE CASCADE,
    health              INTEGER,
    power               INTEGER,
    power_type          TEXT,
    strength            INTEGER,
    agility             INTEGER,
    stamina             INTEGER,
    intellect           INTEGER,
    spirit              INTEGER,
    armor               INTEGER,
    defense             INTEGER,
    attack_power        INTEGER,
    ranged_attack_power INTEGER,
    spell_power         INTEGER,
    spell_healing       INTEGER,
    spell_penetration   INTEGER,
    melee_crit          REAL,
    ranged_crit         REAL,
    spell_crit          REAL,
    melee_hit           REAL,
    spell_hit           REAL,
    dodge               REAL,
    parry               REAL,
    block               REAL,
    mana_regen          REAL,
    mana_regen_combat   REAL,
    main_hand_dps       REAL,
    fire_resistance     INTEGER,
    frost_resistance    INTEGER,
    nature_resistance   INTEGER,
    shadow_resistance   INTEGER,
    arcane_resistance   INTEGER,
    raw_json            TEXT,                     -- full response, for fields not broken out
    updated_at          TEXT NOT NULL DEFAULT (datetime('now'))
);

CREATE TABLE IF NOT EXISTS character_equipment (
    character_id    INTEGER NOT NULL REFERENCES characters(id) ON DELETE CASCADE,
    slot            TEXT NOT NULL,                -- HEAD, CHEST, MAIN_HAND, ...
    item_id         INTEGER NOT NULL,
    name            TEXT,
    quality         TEXT,
    item_class      TEXT,
    item_subclass   TEXT,
    binding         TEXT,
    armor           INTEGER,
    required_level  INTEGER,
    durability      TEXT,
    sell_price      INTEGER,                      -- copper
    stats_json      TEXT,                         -- [{"type":"INTELLECT","value":12}, ...]
    PRIMARY KEY (character_id, slot)
);

CREATE TABLE IF NOT EXISTS character_professions (
    character_id      INTEGER NOT NULL REFERENCES characters(id) ON DELETE CASCADE,
    tier_id           INTEGER NOT NULL,
    profession_id     INTEGER NOT NULL,
    profession        TEXT,
    tier              TEXT,
    is_primary        INTEGER NOT NULL,
    skill_points      INTEGER,
    max_skill_points  INTEGER,
    PRIMARY KEY (character_id, tier_id)
);

CREATE TABLE IF NOT EXISTS character_recipes (
    character_id  INTEGER NOT NULL REFERENCES characters(id) ON DELETE CASCADE,
    tier_id       INTEGER NOT NULL,
    recipe_id     INTEGER NOT NULL,
    name          TEXT,
    PRIMARY KEY (character_id, recipe_id)
);

CREATE TABLE IF NOT EXISTS character_achievement_stats (
    character_id            INTEGER NOT NULL REFERENCES characters(id) ON DELETE CASCADE,
    statistic_id            INTEGER NOT NULL,
    category                TEXT NOT NULL,        -- e.g. "Deaths", "Kills", "Travel"
    sub_category            TEXT,                 -- e.g. "Consumables"; NULL if top-level
    name                    TEXT NOT NULL,        -- e.g. "Total deaths", "Number of times hearthed"
    quantity                REAL,                 -- the counter's value
    description             TEXT,                 -- text detail, e.g. "Linen Bandage" for "Bandage used most"
    last_updated_timestamp  INTEGER,              -- ms since epoch
    PRIMARY KEY (character_id, statistic_id)
);

CREATE INDEX IF NOT EXISTS idx_characters_guild ON characters(guild_id);
)SQL";

// RAII prepared statement with typed binding helpers.
class Stmt {
public:
  Stmt(sqlite3 *db, const char *sql) : db_(db) {
    if (sqlite3_prepare_v2(db, sql, -1, &s_, nullptr) != SQLITE_OK)
      throw std::runtime_error(std::string("prepare: ") + sqlite3_errmsg(db));
  }
  ~Stmt() { sqlite3_finalize(s_); }

  // Binds a JSON value by type; null / missing becomes SQL NULL.
  Stmt &bind(int i, const json &v) {
    if (v.is_null())
      sqlite3_bind_null(s_, i);
    else if (v.is_boolean())
      sqlite3_bind_int(s_, i, v.get<bool>());
    else if (v.is_number_integer())
      sqlite3_bind_int64(s_, i, v.get<long long>());
    else if (v.is_number())
      sqlite3_bind_double(s_, i, v.get<double>());
    else if (v.is_string())
      sqlite3_bind_text(s_, i, v.get_ref<const std::string &>().c_str(), -1,
                        SQLITE_TRANSIENT);
    else {
      std::string d = v.dump();
      sqlite3_bind_text(s_, i, d.c_str(), -1, SQLITE_TRANSIENT);
    }
    return *this;
  }
  Stmt &bind(int i, const std::string &v) {
    sqlite3_bind_text(s_, i, v.c_str(), -1, SQLITE_TRANSIENT);
    return *this;
  }
  Stmt &bind(int i, long long v) {
    sqlite3_bind_int64(s_, i, v);
    return *this;
  }

  void run() {
    if (sqlite3_step(s_) != SQLITE_DONE)
      throw std::runtime_error(std::string("step: ") + sqlite3_errmsg(db_));
    sqlite3_reset(s_);
    sqlite3_clear_bindings(s_);
  }

  // Advances to the next result row; false when there are no more.
  bool next() {
    int rc = sqlite3_step(s_);
    if (rc == SQLITE_ROW)
      return true;
    if (rc != SQLITE_DONE)
      throw std::runtime_error(std::string("step: ") + sqlite3_errmsg(db_));
    return false;
  }
  long long col_int64(int i) const { return sqlite3_column_int64(s_, i); }
  int col_count() const { return sqlite3_column_count(s_); }
  const char *col_name(int i) const { return sqlite3_column_name(s_, i); }
  // Current row's column i as JSON, keeping SQLite's storage type.
  json col_json(int i) const {
    switch (sqlite3_column_type(s_, i)) {
    case SQLITE_INTEGER:
      return sqlite3_column_int64(s_, i);
    case SQLITE_FLOAT:
      return sqlite3_column_double(s_, i);
    case SQLITE_NULL:
      return nullptr;
    default:
      return std::string(
          reinterpret_cast<const char *>(sqlite3_column_text(s_, i)));
    }
  }

private:
  sqlite3 *db_;
  sqlite3_stmt *s_ = nullptr;
};

// Safe nested lookup: get(j, "race", "name") -> j["race"]["name"] or null.
template <typename... Keys> json get(const json &j, Keys... keys) {
  const json *cur = &j;
  for (const char *k : {keys...}) {
    if (!cur->is_object() || !cur->contains(k))
      return nullptr;
    cur = &(*cur)[k];
  }
  return *cur;
}

} // namespace

CharacterDB::CharacterDB(const std::string &path, bool read_only) {
  int flags = read_only ? SQLITE_OPEN_READONLY
                        : SQLITE_OPEN_READWRITE | SQLITE_OPEN_CREATE;
  if (sqlite3_open_v2(path.c_str(), &db_, flags, nullptr) != SQLITE_OK) {
    std::string err = sqlite3_errmsg(db_);
    sqlite3_close(db_);
    throw std::runtime_error("open " + path + ": " + err);
  }
  if (!read_only)
    create_schema();
}

CharacterDB::~CharacterDB() { sqlite3_close(db_); }

void CharacterDB::exec(const std::string &sql) {
  char *err = nullptr;
  if (sqlite3_exec(db_, sql.c_str(), nullptr, nullptr, &err) != SQLITE_OK) {
    std::string msg = err ? err : "unknown error";
    sqlite3_free(err);
    throw std::runtime_error("sql: " + msg);
  }
}

void CharacterDB::create_schema() { exec(SCHEMA); }
void CharacterDB::begin() { exec("BEGIN"); }
void CharacterDB::commit() { exec("COMMIT"); }
void CharacterDB::rollback() { exec("ROLLBACK"); }

void CharacterDB::save_guild_roster(const json &roster) {
  const json &g = roster.at("guild");
  Stmt(db_, R"(INSERT INTO guilds (id, slug, name, faction) VALUES (?,?,?,?)
               ON CONFLICT(id) DO UPDATE SET slug=excluded.slug, name=excluded.name,
               faction=excluded.faction, updated_at=datetime('now'))")
      .bind(1, g.at("id"))
      .bind(2, g.at("slug"))
      .bind(3, g.at("name"))
      .bind(4, get(g, "faction", "type"))
      .run();

  // Roster gives a lightweight character record; profile sync fills the rest.
  Stmt up(db_, R"(INSERT INTO characters
      (id, slug, name, surname, faction, race_id, class_id, level, guild_id, guild_rank)
      VALUES (?,?,?,?,?,?,?,?,?,?)
      ON CONFLICT(id) DO UPDATE SET slug=excluded.slug, name=excluded.name,
        surname=excluded.surname, faction=excluded.faction, race_id=excluded.race_id,
        class_id=excluded.class_id, level=excluded.level, guild_id=excluded.guild_id,
        guild_rank=excluded.guild_rank, updated_at=datetime('now'))");
  for (const auto &m : roster.at("members")) {
    const json &c = m.at("character");
    up.bind(1, c.at("id"))
        .bind(2, c.at("slug"))
        .bind(3, c.at("name"))
        .bind(4, get(c, "surname"))
        .bind(5, get(c, "faction", "type"))
        .bind(6, get(c, "playable_race", "id"))
        .bind(7, get(c, "playable_class", "id"))
        .bind(8, get(c, "level"))
        .bind(9, g.at("id"))
        .bind(10, get(m, "rank"))
        .run();
  }
}

void CharacterDB::save_profile(const std::string &slug, const json &p) {
  // The profile's guild may not have been synced via a roster yet.
  if (p.contains("guild")) {
    const json &g = p["guild"];
    Stmt(db_, R"(INSERT INTO guilds (id, slug, name, faction) VALUES (?,?,?,?)
                 ON CONFLICT(id) DO NOTHING)")
        .bind(1, g.at("id"))
        .bind(2, g.at("slug"))
        .bind(3, g.at("name"))
        .bind(4, get(g, "faction", "type"))
        .run();
  }

  Stmt(db_, R"(INSERT INTO characters
      (id, slug, name, surname, gender, faction, race_id, race, class_id, class,
       level, experience, achievement_points, ruleset, is_remix, last_login_timestamp,
       guild_id)
      VALUES (?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?)
      ON CONFLICT(id) DO UPDATE SET slug=excluded.slug, name=excluded.name,
        surname=excluded.surname, gender=excluded.gender, faction=excluded.faction,
        race_id=excluded.race_id, race=excluded.race, class_id=excluded.class_id,
        class=excluded.class, level=excluded.level, experience=excluded.experience,
        achievement_points=excluded.achievement_points, ruleset=excluded.ruleset,
        is_remix=excluded.is_remix, last_login_timestamp=excluded.last_login_timestamp,
        guild_id=excluded.guild_id, updated_at=datetime('now'))")
      .bind(1, p.at("id"))
      .bind(2, json(slug))
      .bind(3, p.at("name"))
      .bind(4, get(p, "surname"))
      .bind(5, get(p, "gender", "type"))
      .bind(6, get(p, "faction", "type"))
      .bind(7, get(p, "race", "id"))
      .bind(8, get(p, "race", "name"))
      .bind(9, get(p, "character_class", "id"))
      .bind(10, get(p, "character_class", "name"))
      .bind(11, get(p, "level"))
      .bind(12, get(p, "experience"))
      .bind(13, get(p, "achievement_points"))
      .bind(14, get(p, "ruleset", "name"))
      .bind(15, get(p, "is_remix"))
      .bind(16, get(p, "last_login_timestamp"))
      .bind(17, get(p, "guild", "id"))
      .run();
}

void CharacterDB::save_statistics(long long cid, const json &s) {
  Stmt(db_, R"(INSERT OR REPLACE INTO character_stats
      (character_id, health, power, power_type, strength, agility, stamina, intellect,
       spirit, armor, defense, attack_power, ranged_attack_power, spell_power,
       spell_healing, spell_penetration, melee_crit, ranged_crit, spell_crit, melee_hit,
       spell_hit, dodge, parry, block, mana_regen, mana_regen_combat, main_hand_dps,
       fire_resistance, frost_resistance, nature_resistance, shadow_resistance,
       arcane_resistance, raw_json)
      VALUES (?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?))")
      .bind(1, cid)
      .bind(2, get(s, "health"))
      .bind(3, get(s, "power"))
      .bind(4, get(s, "power_type", "name"))
      .bind(5, get(s, "strength", "effective"))
      .bind(6, get(s, "agility", "effective"))
      .bind(7, get(s, "stamina", "effective"))
      .bind(8, get(s, "intellect", "effective"))
      .bind(9, get(s, "spirit", "effective"))
      .bind(10, get(s, "armor", "effective"))
      .bind(11, get(s, "defense", "effective"))
      .bind(12, get(s, "attack_power"))
      .bind(13, get(s, "ranged_attack_power"))
      .bind(14, get(s, "spell_power"))
      .bind(15, get(s, "spell_healing"))
      .bind(16, get(s, "spell_penetration"))
      .bind(17, get(s, "melee_crit", "value"))
      .bind(18, get(s, "ranged_crit", "value"))
      .bind(19, get(s, "spell_crit", "value"))
      .bind(20, get(s, "melee_hit", "value"))
      .bind(21, get(s, "spell_hit", "value"))
      .bind(22, get(s, "dodge", "value"))
      .bind(23, get(s, "parry", "value"))
      .bind(24, get(s, "block", "value"))
      .bind(25, get(s, "mana_regen"))
      .bind(26, get(s, "mana_regen_combat"))
      .bind(27, get(s, "main_hand_dps"))
      .bind(28, get(s, "fire_resistance", "effective"))
      .bind(29, get(s, "frost_resistance", "effective"))
      .bind(30, get(s, "nature_resistance", "effective"))
      .bind(31, get(s, "shadow_resistance", "effective"))
      .bind(32, get(s, "arcane_resistance", "effective"))
      .bind(33, s.dump())
      .run();
}

void CharacterDB::save_equipment(long long cid, const json &e) {
  // Replace the whole set so unequipped slots disappear.
  Stmt(db_, "DELETE FROM character_equipment WHERE character_id = ?")
      .bind(1, cid)
      .run();
  if (!e.contains("equipped_items"))
    return;

  Stmt ins(db_, R"(INSERT INTO character_equipment
      (character_id, slot, item_id, name, quality, item_class, item_subclass, binding,
       armor, required_level, durability, sell_price, stats_json)
      VALUES (?,?,?,?,?,?,?,?,?,?,?,?,?))");
  for (const auto &it : e["equipped_items"]) {
    json stats = json::array();
    if (it.contains("stats"))
      for (const auto &st : it["stats"])
        stats.push_back(
            {{"type", get(st, "type", "type")}, {"value", get(st, "value")}});

    ins.bind(1, cid)
        .bind(2, get(it, "slot", "type"))
        .bind(3, get(it, "item", "id"))
        .bind(4, get(it, "name"))
        .bind(5, get(it, "quality", "type"))
        .bind(6, get(it, "item_class", "name"))
        .bind(7, get(it, "item_subclass", "name"))
        .bind(8, get(it, "binding", "type"))
        .bind(9, get(it, "armor", "value"))
        .bind(10, get(it, "requirements", "level", "value"))
        .bind(11, get(it, "durability", "display_string"))
        .bind(12, get(it, "sell_price", "value"))
        .bind(13, stats.empty() ? json(nullptr) : json(stats.dump()))
        .run();
  }
}

void CharacterDB::save_professions(long long cid, const json &p) {
  Stmt(db_, "DELETE FROM character_professions WHERE character_id = ?")
      .bind(1, cid)
      .run();
  Stmt(db_, "DELETE FROM character_recipes WHERE character_id = ?")
      .bind(1, cid)
      .run();

  Stmt prof(db_, R"(INSERT OR REPLACE INTO character_professions
      (character_id, tier_id, profession_id, profession, tier, is_primary,
       skill_points, max_skill_points) VALUES (?,?,?,?,?,?,?,?))");
  Stmt rec(db_, R"(INSERT OR IGNORE INTO character_recipes
      (character_id, tier_id, recipe_id, name) VALUES (?,?,?,?))");

  for (const char *group : {"primaries", "secondaries"}) {
    if (!p.contains(group))
      continue;
    bool primary = std::string(group) == "primaries";
    for (const auto &entry : p[group]) {
      const json &pr = entry.at("profession");
      // Tiered professions list tiers; flat ones (e.g. secondaries) carry
      // skill_points at the top level, so treat the entry as its own tier.
      json tiers =
          entry.contains("tiers") ? entry["tiers"] : json::array({entry});
      for (const auto &t : tiers) {
        json tier_id = get(t, "tier", "id");
        if (tier_id.is_null())
          tier_id = pr.at("id");
        prof.bind(1, cid)
            .bind(2, tier_id)
            .bind(3, pr.at("id"))
            .bind(4, get(pr, "name"))
            .bind(5, get(t, "tier", "name"))
            .bind(6, static_cast<long long>(primary))
            .bind(7, get(t, "skill_points"))
            .bind(8, get(t, "max_skill_points"))
            .run();
        if (t.contains("known_recipes"))
          for (const auto &r : t["known_recipes"])
            rec.bind(1, cid)
                .bind(2, tier_id)
                .bind(3, r.at("id"))
                .bind(4, get(r, "name"))
                .run();
      }
    }
  }
}

void CharacterDB::save_pvp_summary(long long cid, const json &pvp) {
  Stmt(db_, R"(UPDATE characters SET honorable_kills = ?, pvp_rank = ?,
               updated_at = datetime('now') WHERE id = ?)")
      .bind(1, get(pvp, "honorable_kills"))
      .bind(2, get(pvp, "pvp_rank"))
      .bind(3, cid)
      .run();
}

void CharacterDB::save_achievement_statistics(long long cid, const json &s) {
  // Replace the whole set so the table mirrors the latest response.
  Stmt(db_, "DELETE FROM character_achievement_stats WHERE character_id = ?")
      .bind(1, cid)
      .run();
  if (!s.contains("categories"))
    return;

  Stmt ins(db_, R"(INSERT OR REPLACE INTO character_achievement_stats
      (character_id, statistic_id, category, sub_category, name, quantity,
       description, last_updated_timestamp) VALUES (?,?,?,?,?,?,?,?))");
  auto save_list = [&](const json &list, const json &category,
                       const json &sub_category) {
    for (const auto &st : list)
      ins.bind(1, cid)
          .bind(2, st.at("id"))
          .bind(3, category)
          .bind(4, sub_category)
          .bind(5, st.at("name"))
          .bind(6, get(st, "quantity"))
          .bind(7, get(st, "description"))
          .bind(8, get(st, "last_updated_timestamp"))
          .run();
  };
  for (const auto &cat : s["categories"]) {
    json cat_name = cat.at("name");
    if (cat.contains("statistics"))
      save_list(cat["statistics"], cat_name, nullptr);
    if (cat.contains("sub_categories"))
      for (const auto &sub : cat["sub_categories"])
        if (sub.contains("statistics"))
          save_list(sub["statistics"], cat_name, sub.at("name"));
  }
}

std::vector<long long> CharacterDB::get_character_ids() const {
  std::vector<long long> ids;
  Stmt q(db_, "SELECT id FROM characters ORDER BY id");
  while (q.next())
    ids.push_back(q.col_int64(0));
  return ids;
}

json CharacterDB::get_character_stats(const std::string &slug) const {
  Stmt q(db_, R"(SELECT c.name, c.class, c.level, s.*
                 FROM characters c JOIN character_stats s ON s.character_id = c.id
                 WHERE c.slug = ?)");
  q.bind(1, slug);
  if (!q.next())
    return nullptr;
  json out = json::object();
  for (int i = 0; i < q.col_count(); ++i) {
    std::string col = q.col_name(i);
    if (col != "raw_json")
      out[col] = q.col_json(i);
  }
  return out;
}

std::vector<std::string> CharacterDB::get_available_stats() const {
  std::vector<std::string> stats;
  Stmt q(db_, R"(SELECT name FROM pragma_table_info('character_stats')
                 WHERE type IN ('INTEGER', 'REAL') AND name != 'character_id'
                 ORDER BY cid)");
  while (q.next())
    stats.push_back(q.col_json(0).get<std::string>());
  return stats;
}

json CharacterDB::get_character(const std::string &slug) const {
  Stmt q(db_, "SELECT id, name, class, level, guild_rank FROM characters WHERE "
              "slug = ?");
  q.bind(1, slug);
  if (!q.next())
    return nullptr;
  json out = json::object();
  for (int i = 0; i < q.col_count(); ++i)
    out[q.col_name(i)] = q.col_json(i);
  return out;
}

std::string CharacterDB::get_slug(long long character_id) const {
  Stmt q(db_, "SELECT slug FROM characters WHERE id = ?");
  q.bind(1, character_id);
  if (!q.next())
    throw std::out_of_range("no character with id " +
                            std::to_string(character_id));
  return q.col_json(0).get<std::string>();
}

std::string CharacterDB::get_name(long long character_id) const {
  Stmt q(db_, "SELECT name, surname FROM characters WHERE id = ?");
  q.bind(1, character_id);
  if (!q.next())
    throw std::out_of_range("no character with id " +
                            std::to_string(character_id));
  std::string name = q.col_json(0).get<std::string>();
  json surname = q.col_json(1);
  if (surname.is_string() && !surname.get_ref<const std::string &>().empty())
    name += " " + surname.get<std::string>();
  return name;
}
