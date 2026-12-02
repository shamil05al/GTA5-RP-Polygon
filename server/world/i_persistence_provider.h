#pragma once
//
// Интерфейс персистентности (ответ на вопрос 2, версия 2.0).
//
// В фазах 0–3 используется NullPersistenceProvider: состояние живёт только
// в памяти. Ядро пишет через этот интерфейс, а не напрямую в SQL, поэтому
// переход на PostgreSQL в фазе 3.5 — замена реализации, а не рефакторинг.
//
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "math_types.h"

namespace gmp {

/// Данные сессии игрока, которые имеет смысл сохранять.
struct PlayerSession {
    uint64_t userId = 0;
    std::string displayName;
    uint32_t characterId = 0;

    Vec3 position;
    float heading = 0.f;
    int32_t health = 100;
    int32_t armour = 0;

    /// CLOTHES_HASH (§3.2): 4 байта на компонент (id, drawable, texture, palette).
    std::vector<uint8_t> clothes;

    int64_t cash = 0;
    int64_t bank = 0;

    bool valid = false;
};

class IPersistenceProvider {
public:
    virtual ~IPersistenceProvider() = default;

    /// Сохраняет сессию. Для Null-реализации — no-op.
    virtual void SavePlayerSession(uint64_t userId, const PlayerSession& session) = 0;

    /// Загружает сессию. Для Null-реализации — пусто.
    virtual std::optional<PlayerSession> LoadPlayerSession(uint64_t userId) = 0;

    /// Есть ли реальное хранилище (для логов и метрик).
    virtual bool IsPersistent() const = 0;
};

using PersistencePtr = std::shared_ptr<IPersistenceProvider>;

/// Заглушка для фаз 0–3: ничего не сохраняет и не загружает.
class NullPersistenceProvider : public IPersistenceProvider {
public:
    void SavePlayerSession(uint64_t, const PlayerSession&) override {}

    std::optional<PlayerSession> LoadPlayerSession(uint64_t) override {
        return std::nullopt;
    }

    bool IsPersistent() const override { return false; }
};

}  // namespace gmp
