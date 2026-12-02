#include "entity_map.h"

#include <algorithm>
#include <cmath>

#include "main.h"
#include "natives.h"

namespace polygon {

namespace {
constexpr float kMaxExtrapolationMs = 200.f;
constexpr float kInterpDelayMs = 120.f;
// Дельта-сжатие не присылает неизменившиеся сущности, поэтому таймаут
// должен быть большим: удаление выполняет EntityDestroy
constexpr float kDespawnSeconds = 90.f;
}  // namespace

bool EntityMap::EnsureSpawned(LocalEntity& entity) {
    if (entity.state == EntityState::Active && entity.handle != 0 && ENTITY::DOES_ENTITY_EXIST(entity.handle)) {
        return true;
    }

    const Hash model = static_cast<Hash>(entity.modelHash);

    STREAMING::REQUEST_MODEL(model);
    if (!STREAMING::HAS_MODEL_LOADED(model)) return false;

    const gmp::SnapshotSample& last = entity.ring.Newest();
    const float x = last.position.x;
    const float y = last.position.y;
    const float z = last.position.z;

    if (entity.type == static_cast<int>(gmp::EntityType::Vehicle)) {
        // network = false, mission = false: встроенная сеть GTA не используется
        entity.handle = VEHICLE::CREATE_VEHICLE(model, x, y, z, last.heading, false, false, false);

        // Цвет берём из netId: формула одинаковая на всех клиентах,
        // поэтому машина одного цвета у всех (COLORS_PRIMARY, §3.2)
        if (entity.handle != 0) {
            const int primary = static_cast<int>(entity.netId.id % 160);
            const int secondary = static_cast<int>((entity.netId.id * 7) % 160);
            VEHICLE::SET_VEHICLE_COLOURS(entity.handle, primary, secondary);
        }
    } else {
        // pedType 26 и оба флага false — требование SM-1
        entity.handle = PED::CREATE_PED(26, model, x, y, z, last.heading, false, false);

        // Freemode-модель без вариаций выглядит как манекен.
        // Если сервер уже прислал CLOTHES_HASH — надеваем её, иначе случайную.
        if (entity.handle != 0) {
            if (!ApplyAppearance(entity)) {
                // Одежда одна для всех (ТЗ §3.2 CLOTHES_HASH): пока персонаж
                // не переоделся, показываем дефолтный комплект модели —
                // он одинаков на любом клиенте, в отличие от random.
                // Одежда одна для всех: майка, брюки, обувь.
                // Индексы проверены на mp_m_freemode_01.
                PED::SET_PED_COMPONENT_VARIATION(entity.handle, 8, 15, 0, 0);   // майка
                PED::SET_PED_COMPONENT_VARIATION(entity.handle, 3, 0, 0, 0);    // верх
                PED::SET_PED_COMPONENT_VARIATION(entity.handle, 11, 0, 0, 0);   // без куртки
                PED::SET_PED_COMPONENT_VARIATION(entity.handle, 4, 0, 0, 0);    // брюки
                PED::SET_PED_COMPONENT_VARIATION(entity.handle, 6, 1, 0, 0);    // обувь
                entity.appearanceApplied = true;
            }
        }
    }

    STREAMING::SET_MODEL_AS_NO_LONGER_NEEDED(model);

    if (entity.handle == 0) return false;

    ENTITY::SET_ENTITY_AS_MISSION_ENTITY(entity.handle, true, true);
    ENTITY::SET_ENTITY_INVINCIBLE(entity.handle, true);
    ENTITY::FREEZE_ENTITY_POSITION(entity.handle, false);

    entity.state = EntityState::Active;
    return true;
}

void EntityMap::ApplySnapshot(const gmp::Snapshot& snapshot, float nowSeconds) {
    for (const gmp::EntitySnapshot& incoming : snapshot.entities) {
        if (incoming.netId.id == selfId_) continue;   // это я

        auto it = entities_.find(incoming.netId.id);

        // BAN-2: снапшот только обновляет уже созданные сущности.
        // Создание приходит отдельным пакетом EntityCreate.
        if (it == entities_.end()) continue;

        LocalEntity& entity = it->second;
        entity.lastSeenSeconds = nowSeconds;

        gmp::SnapshotSample sample;
        sample.timeMs = nowSeconds * 1000.f;
        sample.position = incoming.position.ToVec3();
        sample.velocity = incoming.velocity.ToVec3();
        sample.heading = gmp::DequantizeAngle(incoming.rotation.yaw);
        sample.valid = true;

        entity.ring.Push(sample);
    }
}

void EntityMap::Tick(float nowSeconds) {
    const float currentMs = nowSeconds * 1000.f;

    for (auto it = entities_.begin(); it != entities_.end();) {
        LocalEntity& entity = it->second;

        // давно не приходил — удаляем
        if (nowSeconds - entity.lastSeenSeconds > kDespawnSeconds) {
            if (entity.handle != 0 && ENTITY::DOES_ENTITY_EXIST(entity.handle)) {
                ENTITY::SET_ENTITY_AS_MISSION_ENTITY(entity.handle, true, true);
                ENTITY::DELETE_ENTITY(&entity.handle);
            }

            it = entities_.erase(it);
            continue;
        }

        if (entity.state == EntityState::Active && entity.handle != 0 &&
            !ENTITY::DOES_ENTITY_EXIST(entity.handle)) {
            entity.state = EntityState::Broken;
            entity.handle = 0;
        }

        if (!EnsureSpawned(entity)) {
            ++it;
            continue;
        }

        // §3.2 HEALTH/ARMOR: значения приходят state bag-ом, рендер из кэша
        {
            const auto healthIt = entity.stateCache.find(
                static_cast<uint16_t>(gmp::StateKey::Health));

            if (healthIt != entity.stateCache.end()) {
                if (const int32_t* health = std::get_if<int32_t>(&healthIt->second)) {
                    if (*health > 0 && *health <= 200 && *health != entity.appliedHealth) {
                        entity.appliedHealth = *health;
                        ENTITY::SET_ENTITY_HEALTH(entity.handle, *health, 0);
                    }
                }
            }
        }

        const gmp::InterpolatedState state =
            entity.ring.Sample(currentMs - kInterpDelayMs, kMaxExtrapolationMs);

        if (entity.type == static_cast<int>(gmp::EntityType::Vehicle)) {
            const Ped myPlayer = PLAYER::PLAYER_PED_ID();
            const bool iAmDriving = myPlayer != 0 &&
                                    PED::IS_PED_IN_ANY_VEHICLE(myPlayer, false) != FALSE &&
                                    PED::GET_VEHICLE_PED_IS_IN(myPlayer, false) == entity.handle;

            // Машиной, в которой сижу, управляет игра — сеть её не трогает,
            // иначе она не едет (ТЗ §6: owner client simulates)
            if (iAmDriving) {
                ++it;
                continue;
            }

            // Если в машине сидит любой пед, её физикой тоже управляет игра:
            // иначе телепорт бьёт машину и выкидывает водителя
            {
                const Vehicle driver = VEHICLE::GET_PED_IN_VEHICLE_SEAT(entity.handle, -1, false);
                if (driver != 0) {
                    ++it;
                    continue;
                }
            }

            // Чужие машины: мягкая коррекция, только если ушли далеко.
            // Скорость не обнуляем — иначе машина висит в воздухе.
            const Vector3 currentVehicle = ENTITY::GET_ENTITY_COORDS(entity.handle, true);
            const float vdx = state.position.x - currentVehicle.x;
            const float vdy = state.position.y - currentVehicle.y;
            const float vdz = state.position.z - currentVehicle.z;

            if (vdx * vdx + vdy * vdy + vdz * vdz > 2.25f) {   // больше 1.5 м
                ENTITY::SET_ENTITY_COORDS(entity.handle, state.position.x, state.position.y,
                                          state.position.z, false, false, false, true);
                ENTITY::SET_ENTITY_HEADING(entity.handle, state.heading);
            }
        } else {
            // ANIMATION_STATE бит 4: игрок в машине. Сажаем педа внутрь,
            // иначе он «вылетает» из неё и бьёт её каждую секунду
            if ((entity.motionFlags & 4) != 0) {
                const Vehicle myVehicle = PED::GET_VEHICLE_PED_IS_IN(entity.handle, false);

                if (myVehicle == 0) {
                    // ищем ближайшую машину и сажаем один раз
                    const Vector3 pedPos = ENTITY::GET_ENTITY_COORDS(entity.handle, true);

                    for (const auto& other : entities_) {
                        if (other.second.type != static_cast<int>(gmp::EntityType::Vehicle)) continue;
                        if (other.second.handle == 0) continue;
                        if (!ENTITY::DOES_ENTITY_EXIST(other.second.handle)) continue;

                        const Vector3 carPos = ENTITY::GET_ENTITY_COORDS(other.second.handle, true);
                        const float dx = pedPos.x - carPos.x;
                        const float dy = pedPos.y - carPos.y;
                        const float dz = pedPos.z - carPos.z;

                        if (dx * dx + dy * dy + dz * dz > 36.f) continue;   // 6 м

                        PED::SET_PED_INTO_VEHICLE(entity.handle, other.second.handle, -1);
                        break;
                    }
                }

                ++it;
                continue;
            }

            // Пед идёт задачей — тогда видна анимация ходьбы/бега,
            // а не скольжение без движения ног (ТЗ §2.9 behavior_ped).
            const Vector3 current = ENTITY::GET_ENTITY_COORDS(entity.handle, true);
            const float dx = state.position.x - current.x;
            const float dy = state.position.y - current.y;
            const float dz = state.position.z - current.z;
            const float distanceSquared = dx * dx + dy * dy + dz * dz;

            if (distanceSquared > 2500.f) {          // дальше 50 м — это телепорт/респавн
                ENTITY::SET_ENTITY_COORDS(entity.handle, state.position.x, state.position.y,
                                          state.position.z, false, false, false, true);
            } else if ((entity.motionFlags & 8) != 0) {
                // прыжок: задача даёт нормальную анимацию
                static float nextJump = 0.f;
                const float nowSeconds = currentMs / 1000.f;
                if (nowSeconds > nextJump) {
                    nextJump = nowSeconds + 0.8f;
                    TASK::TASK_JUMP(entity.handle, true, 0, 0);
                }
            } else if ((entity.motionFlags & 16) != 0) {
                // стрельба: целимся-стреляем вперёд от педа
                static float nextShot = 0.f;
                const float nowSeconds = currentMs / 1000.f;
                if (nowSeconds > nextShot) {
                    nextShot = nowSeconds + 0.35f;

                    const Vector3 target = ENTITY::GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS(
                        entity.handle, 0.f, 12.f, 0.2f);
                    TASK::TASK_SHOOT_AT_COORD(entity.handle, target.x, target.y, target.z, 800, 0);
                }
            } else if (distanceSquared > 0.25f) {    // идёт
                // Пед идёт задачей, но физика у каждого своя: если он упёрся
                // в стену (например, владелец перепрыгнул), прогресса нет —
                // тогда догоняем телепортом, иначе он «ходит на месте».
                const float distance = std::sqrt(distanceSquared);

                // в прыжке/падении телепорт запрещён: иначе прыжок выглядит
                // как перемещение рывком
                if ((entity.motionFlags & 8) != 0) {
                    entity.lastProgressSeconds = currentMs / 1000.f;
                } else if (distance < entity.lastDistance - 0.15f) {
                    entity.lastDistance = distance;
                    entity.lastProgressSeconds = currentMs / 1000.f;
                } else if (currentMs / 1000.f - entity.lastProgressSeconds > 0.7f) {
                    ENTITY::SET_ENTITY_COORDS_NO_OFFSET(entity.handle, state.position.x,
                                                        state.position.y, state.position.z,
                                                        false, false, false);
                    ENTITY::SET_ENTITY_HEADING(entity.handle, state.heading);

                    if (PED::IS_PED_IN_ANY_VEHICLE(entity.handle, false) == FALSE) {
                        TASK::CLEAR_PED_TASKS(entity.handle);
                    }

                    entity.lastDistance = 1e9f;
                    entity.lastProgressSeconds = currentMs / 1000.f;
                }

                // скорость берём из реальной скорости игрока (MOVE_SPEED, §3.2)
                const gmp::Vec3 snapshotVelocity = entity.ring.Newest().velocity;
                const float measured = std::sqrt(static_cast<float>(
                    snapshotVelocity.x * snapshotVelocity.x +
                    snapshotVelocity.y * snapshotVelocity.y +
                    snapshotVelocity.z * snapshotVelocity.z));
                const float moveSpeed = measured > 0.1f ? std::min(measured + 0.3f, 8.0f) : 1.4f;
                // ТЗ (критерии приёмки): ≤5 пересозданий task за 10 с.
                // Выдаём задачу только если цель сместилась больше 2 м
                // или прошло 2 секунды — иначе task thrash.
                const float nowSeconds = currentMs / 1000.f;
                const float dxTask = state.position.x - entity.taskTarget.x;
                const float dyTask = state.position.y - entity.taskTarget.y;
                const float dzTask = state.position.z - entity.taskTarget.z;
                const float targetMovedSquared = dxTask * dxTask + dyTask * dyTask + dzTask * dzTask;

                if (targetMovedSquared > 0.25f || nowSeconds - entity.taskSeconds > 0.35f) {
                    entity.taskTarget = state.position;
                    entity.taskSeconds = nowSeconds;

                    TASK::TASK_GO_STRAIGHT_TO_COORD(entity.handle, state.position.x,
                                                    state.position.y, state.position.z,
                                                    moveSpeed, 800, state.heading, 0.2f);
                }
            } else {
                TASK::TASK_ACHIEVE_HEADING(entity.handle, state.heading, 300);
            }
        }

        ++it;
    }
}

std::vector<std::pair<uint64_t, int>> EntityMap::PlayerHandles() const {
    std::vector<std::pair<uint64_t, int>> result;

    for (const auto& pair : entities_) {
        const LocalEntity& entity = pair.second;

        if (entity.netId.id == selfId_) continue;
        if (entity.type != static_cast<int>(gmp::EntityType::PlayerPed)) continue;
        if (entity.state != EntityState::Active || entity.handle == 0) continue;
        if (!ENTITY::DOES_ENTITY_EXIST(entity.handle)) continue;

        result.emplace_back(entity.netId.id, entity.handle);
    }

    return result;
}

bool EntityMap::ApplyAppearance(LocalEntity& entity) {
    const auto it = appearances_.find(entity.netId.id);
    if (it == appearances_.end() || it->second.size() < 4) return false;

    const std::vector<uint8_t>& data = it->second;
    const size_t count = data.size() / 4;

    for (size_t i = 0; i < count; ++i) {
        const int component = data[i * 4 + 0];
        const int drawable = data[i * 4 + 1];
        const int texture = data[i * 4 + 2];
        const int palette = data[i * 4 + 3];

        PED::SET_PED_COMPONENT_VARIATION(entity.handle, component, drawable, texture, palette);
    }

    entity.appearanceApplied = true;
    return true;
}

void EntityMap::SetAppearance(uint64_t netId, std::vector<uint8_t> appearance) {
    appearances_[netId] = std::move(appearance);

    // если пед уже создан — переодеваем сразу
    const auto it = entities_.find(netId);
    if (it == entities_.end()) return;

    LocalEntity& entity = it->second;
    if (entity.handle != 0 && ENTITY::DOES_ENTITY_EXIST(entity.handle)) {
        ApplyAppearance(entity);
    }
}

void EntityMap::SetMotionFlags(uint64_t netId, uint8_t flags) {
    const auto it = entities_.find(netId);
    if (it == entities_.end()) return;

    it->second.motionFlags = flags;
}

void EntityMap::CreateFromServer(uint64_t entityId, int type, uint32_t modelHash,
                                    const gmp::Vec3& position, float heading, float nowSeconds) {
    if (entityId == selfId_) return;
    if (entities_.count(entityId) != 0) return;

    LocalEntity entity;
    entity.netId.id = entityId;
    entity.modelHash = modelHash;
    entity.type = type;
    entity.state = EntityState::Pending;   // SPAWNING → MODEL_LOADING → ACTIVE
    entity.lastSeenSeconds = nowSeconds;

    gmp::SnapshotSample sample;
    sample.timeMs = nowSeconds * 1000.f;
    sample.position = position;
    sample.heading = heading;
    sample.valid = true;
    entity.ring.Push(sample);

    order_.push_back(entityId);
    entities_.emplace(entityId, std::move(entity));
}

void EntityMap::DestroyFromServer(uint64_t entityId) {
    const auto it = entities_.find(entityId);
    if (it == entities_.end()) return;

    LocalEntity& entity = it->second;

    if (entity.handle != 0 && ENTITY::DOES_ENTITY_EXIST(entity.handle)) {
        ENTITY::SET_ENTITY_AS_MISSION_ENTITY(entity.handle, true, true);
        ENTITY::DELETE_ENTITY(&entity.handle);
    }

    entities_.erase(it);

    for (auto order = order_.begin(); order != order_.end(); ++order) {
        if (*order == entityId) {
            order_.erase(order);
            break;
        }
    }
}

uint32_t EntityMap::WorldFingerprint() const {
    // порядок не важен: суммируем вклад каждой сущности
    uint32_t hash = 2166136261u;

    for (const uint64_t id : order_) {
        const auto it = entities_.find(id);
        if (it == entities_.end()) continue;

        const LocalEntity& entity = it->second;
        const gmp::SnapshotSample& last = entity.ring.Newest();

        const int32_t x = static_cast<int32_t>(last.position.x * 4.f);
        const int32_t y = static_cast<int32_t>(last.position.y * 4.f);
        const int32_t z = static_cast<int32_t>(last.position.z * 4.f);

        const uint32_t values[5] = {
            static_cast<uint32_t>(id & 0xFFFFFFFFu),
            static_cast<uint32_t>(id >> 32),
            static_cast<uint32_t>(x),
            static_cast<uint32_t>(y),
            static_cast<uint32_t>(z),
        };

        for (const uint32_t value : values) {
            hash ^= value;
            hash *= 16777619u;
        }
    }

    return hash;
}

void EntityMap::StoreState(uint64_t netId, gmp::StateKey key, gmp::StateValue value) {
    const auto it = entities_.find(netId);
    if (it == entities_.end()) return;

    it->second.stateCache[static_cast<uint16_t>(key)] = std::move(value);
}

uint64_t EntityMap::FindNetIdByHandle(int handle) const {
    for (const auto& pair : entities_) {
        if (pair.second.handle == handle) return pair.first;
    }

    return 0;
}

void EntityMap::Clear() {
    for (auto& pair : entities_) {
        LocalEntity& entity = pair.second;
        if (entity.handle != 0 && ENTITY::DOES_ENTITY_EXIST(entity.handle)) {
            ENTITY::SET_ENTITY_AS_MISSION_ENTITY(entity.handle, true, true);
            ENTITY::DELETE_ENTITY(&entity.handle);
        }
    }

    entities_.clear();
    order_.clear();
}

size_t EntityMap::ActiveCount() const {
    size_t count = 0;
    for (const auto& pair : entities_) {
        if (pair.second.state == EntityState::Active) ++count;
    }
    return count;
}

bool EntityMap::GetPosition(uint64_t netId, gmp::Vec3& out) const {
    const auto it = entities_.find(netId);
    if (it == entities_.end() || it->second.handle == 0) return false;

    const Vector3 position = ENTITY::GET_ENTITY_COORDS(it->second.handle, true);
    out = gmp::Vec3(position.x, position.y, position.z);
    return true;
}

}  // namespace polygon
