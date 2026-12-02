#include "entity_map.h"

#include <algorithm>

#include "main.h"
#include "natives.h"

namespace polygon {

namespace {
constexpr float kMaxExtrapolationMs = 200.f;
constexpr float kInterpDelayMs = 120.f;
constexpr float kDespawnSeconds = 6.f;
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
    } else {
        // pedType 26 и оба флага false — требование SM-1
        entity.handle = PED::CREATE_PED(26, model, x, y, z, last.heading, false, false);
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

        if (it == entities_.end()) {
            LocalEntity entity;
            entity.netId = incoming.netId;
            entity.modelHash = incoming.modelHash;
            entity.type = incoming.type;
            entity.state = EntityState::Pending;
            entity.lastSeenSeconds = nowSeconds;

            gmp::SnapshotSample sample;
            sample.timeMs = nowSeconds * 1000.f;
            sample.position = incoming.position.ToVec3();
            sample.heading = gmp::DequantizeAngle(incoming.rotation.yaw);
            sample.valid = true;
            entity.ring.Push(sample);

            order_.push_back(incoming.netId.id);
            entities_.emplace(incoming.netId.id, std::move(entity));
            continue;
        }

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

        const gmp::InterpolatedState state =
            entity.ring.Sample(currentMs - kInterpDelayMs, kMaxExtrapolationMs);

        // Коррекция скоростью: физика остаётся живой (раздел 6 поведенческой спеки)
        ENTITY::SET_ENTITY_VELOCITY(entity.handle, 0.f, 0.f, 0.f);
        ENTITY::SET_ENTITY_COORDS_NO_OFFSET(entity.handle, state.position.x, state.position.y,
                                            state.position.z, false, false, false);
        ENTITY::SET_ENTITY_HEADING(entity.handle, state.heading);

        ++it;
    }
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
