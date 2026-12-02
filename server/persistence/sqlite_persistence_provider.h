#pragma once
//
// SQLite-хранилище персонажей (ТЗ §3.5, БД dev — SQLite).
//
// Таблица characters повторяет схему ТЗ и дополнена одеждой:
//   id, user_id, name, model_hash, pos(x,y,z), heading, health, armor,
//   cash, bank, clothes (blob), updated_at
//
#include <memory>
#include <string>

#include "world/i_persistence_provider.h"

struct sqlite3;

namespace gmp {

class SqlitePersistenceProvider : public IPersistenceProvider {
public:
    ~SqlitePersistenceProvider() override;

    /// Открывает файл БД и создаёт схему, если её нет.
    bool Open(const std::string& path);

    void Close();

    void SavePlayerSession(uint64_t userId, const PlayerSession& session) override;

    std::optional<PlayerSession> LoadPlayerSession(uint64_t userId) override;

    /// ТЗ §3.5: персонаж ищется по нику, если id ещё неизвестен.
    std::optional<PlayerSession> LoadByName(const std::string& name);

    bool IsPersistent() const override { return db_ != nullptr; }

    /// Путь к файлу БД (для логов).
    const std::string& Path() const { return path_; }

private:
    bool EnsureSchema();

    sqlite3* db_ = nullptr;
    std::string path_;
};

using SqlitePersistencePtr = std::shared_ptr<SqlitePersistenceProvider>;

}  // namespace gmp
