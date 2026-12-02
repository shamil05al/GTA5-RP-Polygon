#pragma once
//
// Карта сетевых сущностей на локальные handle (§3.3, 2.6 клиентской спеки).
//
// Правила:
//   - одна сущность = максимум один handle;
//   - создаём только по снапшоту, модели грузим очередью;
//   - handle пропал — запись помечается BROKEN, дубль не создаём;
//   - чужие сущности двигаем скоростью/координатой, не даём им AI.
//
#include <cstdint>
#include <unordered_map>
#include <vector>

#include "codec.h"
#include "snapshot_ring.h"
#include "types.h"

namespace polygon {

enum class EntityState : uint8_t {
    Pending = 0,      ///< ждём загрузки модели
    Active = 1,
    Broken = 2,       ///< handle исчез, ждём пересоздания
};

struct LocalEntity {
    gmp::EntityNetId netId;
    EntityState state = EntityState::Pending;
    bool appearanceApplied = false;
    int appliedHealth = -1;
    bool wasInVehicle = false;  ///< наблюдатель знал, что пед в машине
    float seatSeconds = 0.f;   ///< когда попытались посадить в машину
    float appliedBodyHealth = -1.f;
    float appliedEngineHealth = -1.f;
    uint8_t motionFlags = 0;   ///< ANIMATION_STATE с сервера
    /// §3.3: кэш состояния — рендер идёт только из него
    std::unordered_map<uint16_t, gmp::StateValue> stateCache;

    gmp::Vec3 taskTarget;              ///< куда выдали задачу
    float taskSeconds = -100.f;        ///< когда выдали задачу
    float lastProgressSeconds = 0.f;  ///< когда пед последний раз приближался к цели
    float lastDistance = 1e9f;        ///< прошлое расстояние до цели   ///< CLOTHES_HASH уже применена

    int handle = 0;
    int type = 0;              ///< gmp::EntityType
    uint32_t modelHash = 0;

    gmp::SnapshotRing ring;
    float lastSeenSeconds = 0.f;
};

class EntityMap {
public:
    /// Применяет снапшот: создаёт новые, обновляет существующие, удаляет пропавшие.
    void ApplySnapshot(const gmp::Snapshot& snapshot, float nowSeconds);

    /// Двигает сущности по буферу (интерполяция), вызывается каждый кадр.
    void Tick(float nowSeconds);

    /// Удаляет все локальные сущности (при выходе из игры/реконнекте).
    void Clear();

    size_t Count() const { return entities_.size(); }
    size_t ActiveCount() const;

    /// Своя сущность: её не создаём, мы и есть этот игрок.
    void SetSelf(uint64_t netId) { selfId_ = netId; }

    /// Мировые координаты сущности (0, если нет handle).
    bool GetPosition(uint64_t netId, gmp::Vec3& out) const;

    /// Живые педы-игроки (кроме себя): id сущности и её handle.
    std::vector<std::pair<uint64_t, int>> PlayerHandles() const;

    /// CLOTHES_HASH от сервера (§3.2): переодевает педа сразу или при создании.
    void SetAppearance(uint64_t netId, std::vector<uint8_t> appearance);

    /// ТЗ §6: создание сущности приходит отдельным пакетом EntityCreate.
    void CreateFromServer(uint64_t entityId, int type, uint32_t modelHash,
                          const gmp::Vec3& position, float heading, float nowSeconds);

    /// Обратный поиск: локальный handle → сетевой id (для машин).
    uint64_t FindNetIdByHandle(int handle) const;

    /// §3.3: сохранить значение состояния из state bag.
    void StoreState(uint64_t netId, gmp::StateKey key, gmp::StateValue value);

    /// Отпечаток мира: одинаковый у всех клиентов, если мир совпадает.
    /// Считается по id, типу и позиции (шаг 0.25 м).
    uint32_t WorldFingerprint() const;

    /// Удаление по EntityDestroy.
    void DestroyFromServer(uint64_t entityId);

    /// ANIMATION_STATE (§3.2): прыжок, стрельба, ближний бой.
    void SetMotionFlags(uint64_t netId, uint8_t flags);

private:
    bool EnsureSpawned(LocalEntity& entity);
    bool ApplyAppearance(LocalEntity& entity);

    uint64_t selfId_ = 0;
    std::unordered_map<uint64_t, std::vector<uint8_t>> appearances_;
    std::unordered_map<uint64_t, LocalEntity> entities_;
    std::vector<uint64_t> order_;   ///< порядок для стабильного обхода
};

}  // namespace polygon
