#pragma once
//
// Типы сущностей и режимы авторитета. Соответствует §3.1–3.2 спеки.
//
#include <cstdint>

namespace gmp {

/// Сетевой идентификатор: id выдаёт только сервер, generation защищает
/// от переиспользования (BAN-9).
struct EntityNetId {
    uint64_t id = 0;
    uint32_t generation = 0;

    bool IsValid() const { return id != 0; }

    bool operator==(const EntityNetId& o) const {
        return id == o.id && generation == o.generation;
    }
};

/// Тип сущности. Значения фиксированы: они уходят в сеть.
enum class EntityType : uint8_t {
    PlayerPed = 0,
    Ped = 1,
    Vehicle = 2,
    Object = 3,
};

/// Кто симулирует сущность.
enum class AuthorityMode : uint8_t {
    ServerOwned = 0,    ///< сервер ведёт состояние, клиент не шлёт
    PlayerOwned = 1,    ///< симулирует клиент-владелец
    StreamOwner = 2,    ///< ближайший клиент, пересчёт <= 1/сек
    StaticFrozen = 3,   ///< статично: снапшоты не шлём
};

/// Ключи state bags (§3.2). Порядок менять нельзя — уходит в сеть.
enum class StateKey : uint16_t {
    Position = 0,
    Rotation = 1,
    Velocity = 2,
    Heading = 3,
    Health = 4,
    Armor = 5,
    MoveSpeed = 6,
    WeaponHash = 7,
    IsAiming = 8,
    IsRagdoll = 9,
    InCover = 10,
    AnimationState = 11,
    ClothesHash = 12,
    EngineOn = 13,
    SteeringAngle = 14,
    Throttle = 15,
    Brake = 16,
    DoorLock = 17,
    Livery = 18,
    ColorsPrimary = 19,
    ColorsSecondary = 20,
    ModsBitmap = 21,
    EngineHealth = 22,
    BodyDamage = 23,
    OwnerId = 24,
    BucketId = 25,
    Dimension = 26,
    NameTag = 27,
    BlipData = 28,
    VehicleId = 29,   ///< расширение: в какой машине сидит игрок
    SeatIndex = 30,   ///< расширение: какое место занято (-1 водитель)
};

/// Скорость перемещения — от неё зависит анимация у наблюдателя (§2).
enum class MoveSpeed : uint8_t {
    Still = 0,
    Walk = 1,
    Run = 2,
    Sprint = 3,
};

/// Причина удаления сущности.
enum class DestroyReason : uint8_t {
    Destroyed = 0,     ///< реально уничтожена
    StreamedOut = 1,   ///< ушла из зоны видимости, на сервере жива
    DimensionChange = 2,
};

/// Перевод скорости в режим движения. Порог в км/ч.
inline MoveSpeed MoveSpeedFromKmh(float kmh) {
    if (kmh <= 1.f) return MoveSpeed::Still;
    if (kmh <= 5.f) return MoveSpeed::Walk;
    if (kmh <= 15.f) return MoveSpeed::Run;
    return MoveSpeed::Sprint;
}

}  // namespace gmp
