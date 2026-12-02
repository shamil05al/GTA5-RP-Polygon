#include "sqlite_persistence_provider.h"

#include <cstdio>
#include <vector>

#include <sqlite3.h>

#include "logging.h"

namespace gmp {

namespace {

constexpr const char* kSchema = R"SQL(
CREATE TABLE IF NOT EXISTS characters (
    id          INTEGER PRIMARY KEY AUTOINCREMENT,
    user_id     INTEGER NOT NULL DEFAULT 0,
    name        TEXT    NOT NULL UNIQUE,
    model_hash  INTEGER NOT NULL DEFAULT 1885233650,
    pos_x       REAL    NOT NULL DEFAULT 0,
    pos_y       REAL    NOT NULL DEFAULT 0,
    pos_z       REAL    NOT NULL DEFAULT 0,
    heading     REAL    NOT NULL DEFAULT 0,
    health      INTEGER NOT NULL DEFAULT 100,
    armor       INTEGER NOT NULL DEFAULT 0,
    cash        INTEGER NOT NULL DEFAULT 0,
    bank        INTEGER NOT NULL DEFAULT 0,
    clothes     BLOB,
    updated_at  INTEGER NOT NULL DEFAULT 0
);
)SQL";

void BindText(sqlite3_stmt* statement, int index, const std::string& value) {
    sqlite3_bind_text(statement, index, value.c_str(), -1, SQLITE_TRANSIENT);
}

std::string ColumnText(sqlite3_stmt* statement, int index) {
    const unsigned char* text = sqlite3_column_text(statement, index);
    return text == nullptr ? std::string{} : reinterpret_cast<const char*>(text);
}

}  // namespace

SqlitePersistenceProvider::~SqlitePersistenceProvider() { Close(); }

bool SqlitePersistenceProvider::Open(const std::string& path) {
    Close();

    if (sqlite3_open(path.c_str(), &db_) != SQLITE_OK) {
        Log("[db] не удалось открыть %s: %s", path.c_str(),
            db_ != nullptr ? sqlite3_errmsg(db_) : "нет соединения");

        if (db_ != nullptr) {
            sqlite3_close(db_);
            db_ = nullptr;
        }

        return false;
    }

    path_ = path;

    if (!EnsureSchema()) {
        Close();
        return false;
    }

    Log("[db] персонажи: %s", path.c_str());
    return true;
}

void SqlitePersistenceProvider::Close() {
    if (db_ == nullptr) return;

    sqlite3_close(db_);
    db_ = nullptr;
}

bool SqlitePersistenceProvider::EnsureSchema() {
    char* error = nullptr;

    if (sqlite3_exec(db_, kSchema, nullptr, nullptr, &error) != SQLITE_OK) {
        Log("[db] схема не создана: %s", error == nullptr ? "?" : error);
        if (error != nullptr) sqlite3_free(error);
        return false;
    }

    return true;
}

std::optional<PlayerSession> SqlitePersistenceProvider::LoadByName(const std::string& name) {
    if (db_ == nullptr) return std::nullopt;

    constexpr const char* kQuery =
        "SELECT id, user_id, name, pos_x, pos_y, pos_z, heading, health, armor, cash, bank"
        " FROM characters WHERE name = ?1";

    sqlite3_stmt* statement = nullptr;

    if (sqlite3_prepare_v2(db_, kQuery, -1, &statement, nullptr) != SQLITE_OK) {
        Log("[db] ошибка запроса: %s", sqlite3_errmsg(db_));
        return std::nullopt;
    }

    BindText(statement, 1, name);

    std::optional<PlayerSession> result;

    if (sqlite3_step(statement) == SQLITE_ROW) {
        PlayerSession session;
        session.characterId = static_cast<uint32_t>(sqlite3_column_int64(statement, 0));
        session.userId = static_cast<uint64_t>(sqlite3_column_int64(statement, 1));
        session.displayName = ColumnText(statement, 2);
        session.position = Vec3(static_cast<float>(sqlite3_column_double(statement, 3)),
                                static_cast<float>(sqlite3_column_double(statement, 4)),
                                static_cast<float>(sqlite3_column_double(statement, 5)));
        session.heading = static_cast<float>(sqlite3_column_double(statement, 6));
        session.health = sqlite3_column_int(statement, 7);
        session.armour = sqlite3_column_int(statement, 8);
        session.cash = sqlite3_column_int64(statement, 9);
        session.bank = sqlite3_column_int64(statement, 10);
        session.valid = true;

        result = session;
    }

    sqlite3_finalize(statement);
    return result;
}

std::optional<PlayerSession> SqlitePersistenceProvider::LoadPlayerSession(uint64_t userId) {
    if (db_ == nullptr) return std::nullopt;

    constexpr const char* kQuery =
        "SELECT id, user_id, name, pos_x, pos_y, pos_z, heading, health, armor, cash, bank"
        " FROM characters WHERE user_id = ?1 LIMIT 1";

    sqlite3_stmt* statement = nullptr;
    if (sqlite3_prepare_v2(db_, kQuery, -1, &statement, nullptr) != SQLITE_OK) return std::nullopt;

    sqlite3_bind_int64(statement, 1, static_cast<sqlite3_int64>(userId));

    std::optional<PlayerSession> result;

    if (sqlite3_step(statement) == SQLITE_ROW) {
        PlayerSession session;
        session.characterId = static_cast<uint32_t>(sqlite3_column_int64(statement, 0));
        session.userId = static_cast<uint64_t>(sqlite3_column_int64(statement, 1));
        session.displayName = ColumnText(statement, 2);
        session.position = Vec3(static_cast<float>(sqlite3_column_double(statement, 3)),
                                static_cast<float>(sqlite3_column_double(statement, 4)),
                                static_cast<float>(sqlite3_column_double(statement, 5)));
        session.heading = static_cast<float>(sqlite3_column_double(statement, 6));
        session.health = sqlite3_column_int(statement, 7);
        session.armour = sqlite3_column_int(statement, 8);
        session.cash = sqlite3_column_int64(statement, 9);
        session.bank = sqlite3_column_int64(statement, 10);
        session.valid = true;

        result = session;
    }

    sqlite3_finalize(statement);
    return result;
}

void SqlitePersistenceProvider::SavePlayerSession(uint64_t userId, const PlayerSession& session) {
    if (db_ == nullptr || !session.valid) return;

    // ТЗ §3.5: персонаж определяется по нику; userId уточняет владельца
    constexpr const char* kQuery =
        "INSERT INTO characters (user_id, name, pos_x, pos_y, pos_z, heading, health, armor,"
        " cash, bank, clothes, updated_at)"
        " VALUES (?1, ?2, ?3, ?4, ?5, ?6, ?7, ?8, ?9, ?10, ?11, strftime('%s','now'))"
        " ON CONFLICT(name) DO UPDATE SET"
        "   user_id = excluded.user_id,"
        "   pos_x = excluded.pos_x, pos_y = excluded.pos_y, pos_z = excluded.pos_z,"
        "   heading = excluded.heading, health = excluded.health, armor = excluded.armor,"
        "   cash = excluded.cash, bank = excluded.bank, clothes = excluded.clothes,"
        "   updated_at = excluded.updated_at";

    sqlite3_stmt* statement = nullptr;

    if (sqlite3_prepare_v2(db_, kQuery, -1, &statement, nullptr) != SQLITE_OK) {
        Log("[db] ошибка сохранения: %s", sqlite3_errmsg(db_));
        return;
    }

    sqlite3_bind_int64(statement, 1, static_cast<sqlite3_int64>(userId == 0 ? session.userId : userId));
    BindText(statement, 2, session.displayName);
    sqlite3_bind_double(statement, 3, session.position.x);
    sqlite3_bind_double(statement, 4, session.position.y);
    sqlite3_bind_double(statement, 5, session.position.z);
    sqlite3_bind_double(statement, 6, session.heading);
    sqlite3_bind_int(statement, 7, session.health);
    sqlite3_bind_int(statement, 8, session.armour);
    sqlite3_bind_int64(statement, 9, session.cash);
    sqlite3_bind_int64(statement, 10, session.bank);

    // §3.5: одежда — BLOB (4 байта на компонент), иначе при входе нечего показать
    if (session.clothes.empty()) {
        sqlite3_bind_null(statement, 11);
    } else {
        sqlite3_bind_blob(statement, 11, session.clothes.data(),
                          static_cast<int>(session.clothes.size()), SQLITE_TRANSIENT);
    }

    if (sqlite3_step(statement) != SQLITE_DONE) {
        Log("[db] персонаж %s не сохранён: %s", session.displayName.c_str(), sqlite3_errmsg(db_));
    }

    sqlite3_finalize(statement);
}

}  // namespace gmp
