#pragma once
//
// Реестр сущностей — мастер-состояние сервера (§3.1).
// Единственное место, где рождаются сетевые id: id выдаёт только сервер (BAN-1),
// generation защищает от переиспользования (BAN-9).
//
#include <cstdint>
#include <unordered_map>
#include <vector>

#include "entity_types.h"
#include "math_types.h"
#include "state_bag.h"

namespace gmp {

/// Сущность в мастер-состоянии сервера.
struct NetEntity {
    EntityNetId netId;
    EntityType type = EntityType::Ped;
    uint32_t modelHash = 0;

    Vec3 position;
    Quat rotation;
    Vec3 velocity;
    float heading = 0.f;

    /// Владелец-клиент. 0 — сервер.
    uint32_t ownerClientId = 0;
    uint32_t lastOwnerUpdateTick = 0;   ///< §3.1
    AuthorityMode authority = AuthorityMode::ServerOwned;

    uint32_t dimension = 0;
    uint32_t bucketId = 0;

    uint32_t createdAtTick = 0;
    uint32_t lastStateTick = 0;

    /// Трафик/ambient — такие сущности не считаются «машинами игроков».
    bool isTraffic = false;
    bool isPersistent = false;

    /// Произвольное состояние (здоровье, двери, мотор и т.д.).
    StateBag state;

    float DistanceTo(const Vec3& point) const { return position.Distance(point); }
};

class EntityRegistry {
public:
    /// Создаёт сущность. id выдаётся только здесь.
    EntityNetId Create(EntityType type, uint32_t modelHash, const Vec3& position, float heading,
                       uint32_t ownerClientId, AuthorityMode authority, uint32_t tick);

    /// Уничтожает сущность. Возвращает false, если её не было.
    bool Destroy(uint64_t id);

    NetEntity* Find(uint64_t id);
    const NetEntity* Find(uint64_t id) const;

    /// Проверка пары (id, generation): пакет со старой генерацией отбрасывается.
    bool ValidateGeneration(uint64_t id, uint32_t generation) const;

    /// Текущая генерация id (нужна клиенту при создании).
    uint32_t GenerationOf(uint64_t id) const;

    /// Обновление состояния из снапшота владельца.
    bool ApplyState(uint64_t id, uint32_t generation, const Vec3& position, const Quat& rotation,
                    const Vec3& velocity, uint32_t tick);

    std::vector<NetEntity*> All();
    const std::unordered_map<uint64_t, NetEntity>& Map() const { return entities_; }
    size_t Size() const { return entities_.size(); }
    uint32_t NextId() const { return static_cast<uint32_t>(nextId_); }

    /// Помечает сущности без владельца как «осиротевшие» (для владельца по стриму).
    std::vector<NetEntity*> WithoutOwner();

private:
    std::unordered_map<uint64_t, NetEntity> entities_;
    std::unordered_map<uint64_t, uint32_t> generations_;

    uint64_t nextId_ = 100000;   ///< по спеке id начинаются с 100000
    uint32_t nextGeneration_ = 1;
};

}  // namespace gmp
