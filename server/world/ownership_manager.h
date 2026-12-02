#pragma once
//
// Владение сущностями (§5 спеки).
// Правила:
//   - динамическую сущность симулирует ровно один клиент (BAN-7);
//   - сел за руль -> PLAYER_OWNED(водитель);
//   - вышел -> grace 2 сек -> STREAM_OWNER (ближайший) или STATIC_FROZEN;
//   - миграция по расстоянию только с гистерезисом, чтобы не дёргать владельца;
//   - игрок (PlayerPed) не мигрирует никогда.
//
#include <cstdint>
#include <unordered_map>
#include <vector>

#include "entity_types.h"
#include "math_types.h"

namespace gmp {

struct NetEntity;   // определён в entity_registry.h

struct PlayerPresence {
    uint32_t clientId = 0;
    Vec3 position;
    bool alive = true;
};

struct OwnershipConfig {
    float streamOwnerRadius = 250.f;   ///< ближе — можно передать владение
    float migrationHysteresis = 50.f;  ///< новый кандидат должен быть ближе на столько
    float vehicleExitGraceSeconds = 2.f;
    float ownerTimeoutSeconds = 10.f;  ///< владелец молчит — забираем серверу
};

class OwnershipManager {
public:
    explicit OwnershipManager(OwnershipConfig config = {}) : config_(config) {}

    /// Сел за руль: заявка на владение. Возвращает true, если владение передано.
    bool RequestOwnership(NetEntity& entity, uint32_t clientId, const std::vector<PlayerPresence>& players);

    /// Выход из машины: запускает grace-таймер.
    void ReleaseOwnership(NetEntity& entity, double nowSeconds);

    /// Пересчёт владельцев по расстоянию. Вызывать не чаще 1 раза в секунду.
    void UpdateStreamOwners(std::vector<NetEntity*>& entities, const std::vector<PlayerPresence>& players,
                            double nowSeconds);

    /// Владелец молчит дольше таймаута — сущность уходит серверу.
    void DropSilentOwners(std::vector<NetEntity*>& entities, double nowSeconds, uint32_t serverTick);

    const OwnershipConfig& Config() const { return config_; }

private:
    struct PendingRelease {
        double releaseAt = 0.0;
    };

    bool CanTakeOwner(const NetEntity& entity, uint32_t clientId,
                      const std::vector<PlayerPresence>& players) const;

    OwnershipConfig config_;
    std::unordered_map<uint64_t, PendingRelease> releasing_;
    std::unordered_map<uint64_t, double> lastOwnerUpdate_;
};

}  // namespace gmp
