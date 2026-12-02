#include "entity_map.h"

#include <algorithm>
#include <cmath>

#include "main.h"
#include "natives.h"


namespace polygon {

namespace {
constexpr float kMaxExtrapolationMs = 200.f;
// 70 мс вместо 120: меньше задержка у наблюдателя,
// при 20 Гц снапшотах и keepalive 60 мс буфера хватает
constexpr float kInterpDelayMs = 70.f;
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

            // Чужую машину обновляем ВСЕГДА, даже если в ней сидит пед:
            // иначе у наблюдателя она стоит, пока водитель уезжает

            // Чужие машины: мягкая коррекция, только если ушли далеко.
            // Скорость не обнуляем — иначе машина висит в воздухе.
            const Vector3 currentVehicle = ENTITY::GET_ENTITY_COORDS(entity.handle, true);
            const float vdx = state.position.x - currentVehicle.x;
            const float vdy = state.position.y - currentVehicle.y;
            const float vdz = state.position.z - currentVehicle.z;

            // Повреждения из state bag (§3.2 BODY_DAMAGE / ENGINE_HEALTH)
            {
                const auto bodyIt = entity.stateCache.find(
                    static_cast<uint16_t>(gmp::StateKey::BodyDamage));
                if (bodyIt != entity.stateCache.end()) {
                    if (const float* body = std::get_if<float>(&bodyIt->second)) {
                        if (*body > 0.f && *body < 1000.f && *body != entity.appliedBodyHealth) {
                            entity.appliedBodyHealth = *body;
                            VEHICLE::SET_VEHICLE_BODY_HEALTH(entity.handle, *body);
                        }
                    }
                }

                const auto engineIt = entity.stateCache.find(
                    static_cast<uint16_t>(gmp::StateKey::EngineHealth));
                if (engineIt != entity.stateCache.end()) {
                    if (const float* engine = std::get_if<float>(&engineIt->second)) {
                        if (*engine > 0.f && *engine < 1000.f && *engine != entity.appliedEngineHealth) {
                            entity.appliedEngineHealth = *engine;
                            VEHICLE::SET_VEHICLE_ENGINE_HEALTH(entity.handle, *engine);
                        }
                    }
                }
            }
            // Данные могли устареть (владелец вышел, состояние не идёт):
            // тогда НЕ тянем машину к старой точке, иначе она телепортится
            // туда, где сидел прежний водитель
            const bool dataFresh = (currentMs / 1000.f - entity.lastSeenSeconds) < 1.2f;

            if (!dataFresh) {
                ++it;
                continue;
            }

            const float carDistance = std::sqrt(vdx * vdx + vdy * vdy + vdz * vdz);

            if (carDistance > 15.f) {
                // далеко — телепорт (машина потерялась/респавн)
                ENTITY::SET_ENTITY_COORDS(entity.handle, state.position.x, state.position.y,
                                          state.position.z, false, false, false, true);
                ENTITY::SET_ENTITY_HEADING(entity.handle, state.heading);
            } else if (carDistance > 0.2f) {
                // Velocity-based correction: машина докатывается сама,
                // подвеска отрабатывает — без дрожи
                const float gain = 4.0f;
                const float maxSpeed = 25.0f;

                float vx = vdx * gain;
                float vy = vdy * gain;
                float vz = vdz * gain;

                const float speed = std::sqrt(vx * vx + vy * vy + vz * vz);
                if (speed > maxSpeed) {
                    const float scale = maxSpeed / speed;
                    vx *= scale;
                    vy *= scale;
                    vz *= scale;
                }

                ENTITY::SET_ENTITY_VELOCITY(entity.handle, vx, vy, vz);

                // Поворот через кватернионы: берём текущий поворот машины и
                // доворачиваем к целевому на часть разницы (nlerp).
                // Углы Эйлера дают скачок на границе 360/0 — отсюда «топорность».
                float curX = 0.f, curY = 0.f, curZ = 0.f, curW = 1.f;
                ENTITY::GET_ENTITY_QUATERNION(entity.handle, &curX, &curY, &curZ, &curW);

                // целевой поворот из угла heading (ring отдаёт градусы)
                const float half = state.heading * 3.14159265f / 360.f;
                float targetX = 0.f;
                float targetY = 0.f;
                float targetZ = std::sin(half);
                float targetW = std::cos(half);

                // если кватернионы «разной стороны», инвертируем целевой
                if (curX * targetX + curY * targetY + curZ * targetZ + curW * targetW < 0.f) {
                    targetX = -targetX;
                    targetY = -targetY;
                    targetZ = -targetZ;
                    targetW = -targetW;
                }

                const float blend = 0.15f;   // 15% разницы за кадр

                float newX = curX + (targetX - curX) * blend;
                float newY = curY + (targetY - curY) * blend;
                float newZ = curZ + (targetZ - curZ) * blend;
                float newW = curW + (targetW - curW) * blend;

                const float length = std::sqrt(newX * newX + newY * newY + newZ * newZ + newW * newW);
                if (length > 0.0001f) {
                    newX /= length;
                    newY /= length;
                    newZ /= length;
                    newW /= length;
                    ENTITY::SET_ENTITY_QUATERNION(entity.handle, newX, newY, newZ, newW);
                }
            }
        } else {
            // ANIMATION_STATE бит 4: игрок в машине. Сажаем педа внутрь,
            // иначе он «вылетает» из неё и бьёт её каждую секунду
            // §3.2: сервер говорит, в какой машине сидит игрок (VehicleId)
            if ((entity.motionFlags & 4) != 0) {
                int vehicleId = 0;

                const auto vehicleIt = entity.stateCache.find(
                    static_cast<uint16_t>(gmp::StateKey::VehicleId));

                if (vehicleIt != entity.stateCache.end()) {
                    if (const int32_t* value = std::get_if<int32_t>(&vehicleIt->second)) {
                        vehicleId = *value;
                    }
                }

                int targetVehicle = 0;

                if (vehicleId > 0) {
                    const auto carIt = entities_.find(static_cast<uint64_t>(vehicleId));
                    if (carIt != entities_.end() && carIt->second.handle != 0 &&
                        ENTITY::DOES_ENTITY_EXIST(carIt->second.handle)) {
                        targetVehicle = carIt->second.handle;
                    }
                }

                // сервер не сказал — ищем ближайшую машину (запасной путь)
                if (targetVehicle == 0) {
                    const Vector3 pedPos = ENTITY::GET_ENTITY_COORDS(entity.handle, true);
                    float bestDistance = 36.f;   // 6 м

                    for (const auto& other : entities_) {
                        if (other.second.type != static_cast<int>(gmp::EntityType::Vehicle)) continue;
                        if (other.second.handle == 0) continue;
                        if (!ENTITY::DOES_ENTITY_EXIST(other.second.handle)) continue;

                        const Vector3 carPos = ENTITY::GET_ENTITY_COORDS(other.second.handle, true);
                        const float dx = pedPos.x - carPos.x;
                        const float dy = pedPos.y - carPos.y;
                        const float dz = pedPos.z - carPos.z;
                        const float distance = dx * dx + dy * dy + dz * dz;

                        if (distance < bestDistance) {
                            bestDistance = distance;
                            targetVehicle = other.second.handle;
                        }
                    }
                }

                entity.wasInVehicle = true;

                // Место назначил сервер: -1 водитель, 0..3 пассажир
                int seatIndex = -1;
                {
                    const auto seatIt = entity.stateCache.find(
                        static_cast<uint16_t>(gmp::StateKey::SeatIndex));

                    if (seatIt != entity.stateCache.end()) {
                        if (const int32_t* seat = std::get_if<int32_t>(&seatIt->second)) {
                            seatIndex = *seat;
                        }
                    }
                }

                if (targetVehicle != 0) {
                    // Шаг 1: если пед не в машине — сбрасываем задачи и сажаем
                    if (PED::GET_VEHICLE_PED_IS_IN(entity.handle, false) != targetVehicle) {
                        TASK::CLEAR_PED_TASKS_IMMEDIATELY(entity.handle);
                        TASK::TASK_WARP_PED_INTO_VEHICLE(entity.handle, targetVehicle, seatIndex);
                    }

                    // Шаг 2: главное — жёсткая привязка к машине.
                    // Без неё физика GTA выталкивает педа из кузова, и мы
                    // получаем бесконечный цикл «посадка → вылет».
                    if (ENTITY::IS_ENTITY_ATTACHED_TO_ENTITY(entity.handle, targetVehicle) == FALSE) {
                        ENTITY::ATTACH_ENTITY_TO_ENTITY(entity.handle, targetVehicle, -1,
                                                        0.0f, 0.0f, 0.0f,
                                                        0.0f, 0.0f, 0.0f,
                                                        false, false, false, true, 0, true);
                    }

                    ENTITY::SET_ENTITY_COLLISION(entity.handle, false, false);
                }

                ++it;
                continue;
            }

            // Флаг «в машине» снят, но пед ещё сидит — выпускаем его
            if (entity.wasInVehicle) {
                entity.wasInVehicle = false;

                // Отвязываем, иначе пед останется «приклеенным» к машине
                if (ENTITY::IS_ENTITY_ATTACHED(entity.handle) != FALSE) {
                    ENTITY::DETACH_ENTITY(entity.handle, true, true);
                }

                const Vehicle currentVehicle = PED::GET_VEHICLE_PED_IS_IN(entity.handle, false);
                if (currentVehicle != 0) {
                    TASK::CLEAR_PED_TASKS_IMMEDIATELY(entity.handle);
                    TASK::TASK_LEAVE_VEHICLE(entity.handle, currentVehicle, 0);
                }

                ENTITY::SET_ENTITY_COLLISION(entity.handle, true, true);
            }

            // §2.9 behavior_ped: превращаем намерение в задачу.
            // MoveSpeed из state bag: 0 стоит, 1 шаг, 2 бег, 3 спринт.
            // Безопасно: std::get бросает исключение при другом типе,
            // а исключение в скрипте = зависание игры
            float intentSpeed = 1.4f;
            {
                const auto speedIt = entity.stateCache.find(
                    static_cast<uint16_t>(gmp::StateKey::MoveSpeed));

                if (speedIt != entity.stateCache.end()) {
                    if (const float* speed = std::get_if<float>(&speedIt->second)) {
                        intentSpeed = std::max(1.0f, *speed);
                    } else if (const int32_t* speedInt = std::get_if<int32_t>(&speedIt->second)) {
                        intentSpeed = std::max(1.0f, static_cast<float>(*speedInt));
                    }
                }
            }

            const Vector3 currentPed = ENTITY::GET_ENTITY_COORDS(entity.handle, true);

            const float pdx = state.position.x - currentPed.x;
            const float pdy = state.position.y - currentPed.y;
            const float pdz = state.position.z - currentPed.z;
            const float pedDistance = std::sqrt(pdx * pdx + pdy * pdy + pdz * pdz);

            if (pedDistance > 12.f) {
                // респавн владельца — иначе пед будет идти полчаса
                ENTITY::SET_ENTITY_COORDS(entity.handle, state.position.x, state.position.y,
                                          state.position.z, false, false, false, true);
            } else if (pedDistance > 1.2f) {
                // Пед отстал от серверной позиции: подтягиваем,
                // иначе задержка накапливается и «другой игрок в прошлом»
                ENTITY::SET_ENTITY_COORDS(entity.handle, state.position.x, state.position.y,
                                          state.position.z, false, false, false, true);
            } else if (pedDistance > 0.8f) {
                // задача движения: анимацию проигрывает сам движок
                const float nowPed = currentMs / 1000.f;
                const float dxTask = state.position.x - entity.taskTarget.x;
                const float dyTask = state.position.y - entity.taskTarget.y;
                const float dzTask = state.position.z - entity.taskTarget.z;

                if (dxTask * dxTask + dyTask * dyTask + dzTask * dzTask > 0.25f ||
                    nowPed - entity.taskSeconds > 0.4f) {
                    entity.taskTarget = state.position;
                    entity.taskSeconds = nowPed;

                    const float runSpeed = std::min(std::max(intentSpeed, 1.0f), 8.0f);

                    TASK::TASK_GO_STRAIGHT_TO_COORD(entity.handle, state.position.x,
                                                    state.position.y, state.position.z,
                                                    runSpeed, 1200, state.heading, 0.5f);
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

    // Ждём загрузки модели педа: пока она не загружена, GTA игнорирует
    // SET_PED_COMPONENT_VARIATION и оставляет дефолтную одежду.
    const Hash model = ENTITY::GET_ENTITY_MODEL(entity.handle);

    if (model != 0 && STREAMING::HAS_MODEL_LOADED(model) == FALSE) {
        STREAMING::REQUEST_MODEL(model);
        return false;   // повторим на следующем тике
    }

    const std::vector<uint8_t>& data = it->second;
    const size_t count = data.size() / 4;

    // Сбрасываем дефолтные компоненты педа, иначе наша одежда
    // «накладывается» поверх той, что выдала игра при создании
    PED::SET_PED_DEFAULT_COMPONENT_VARIATION(entity.handle);

    for (size_t i = 0; i < count && i < 12; ++i) {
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

    // Внешность пришла позже создания — применяем заново, иначе пед\n    // останется в дефолтной модели (лысый в синей футболке)
    {
        const auto entityIt = entities_.find(netId);
        if (entityIt != entities_.end()) entityIt->second.appearanceApplied = false;
    }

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
