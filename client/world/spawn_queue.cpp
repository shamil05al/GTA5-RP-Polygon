#include "spawn_queue.h"

#include "natives.h"

namespace polygon {

namespace {
constexpr float kSpawnWindowSeconds = 60.f;  // игра грузится долго — повторяем минуту
constexpr float kOnSpotSquared = 4.f;        // 2 метра — считаем, что уже на месте
}  // namespace

void SpawnQueue::SetSpawn(const gmp::Vec3& position, float heading, float nowSeconds) {
    position_ = position;
    heading_ = heading;
    applyUntil_ = nowSeconds + kSpawnWindowSeconds;
    hasSpawn_ = true;
}

void SpawnQueue::Tick(float nowSeconds) const {
    if (!hasSpawn_ || nowSeconds > applyUntil_) return;

    const Ped player = PLAYER::PLAYER_PED_ID();
    if (player == 0 || !ENTITY::DOES_ENTITY_EXIST(player)) return;

    const Vector3 current = ENTITY::GET_ENTITY_COORDS(player, true);
    const float dx = current.x - position_.x;
    const float dy = current.y - position_.y;
    const float dz = current.z - position_.z;

    if (dx * dx + dy * dy + dz * dz < kOnSpotSquared) return;

    if (PED::IS_PED_A_PLAYER(player)) {
        PED::SET_PED_COORDS_KEEP_VEHICLE(player, position_.x, position_.y, position_.z);
    } else {
        ENTITY::SET_ENTITY_COORDS(player, position_.x, position_.y, position_.z,
                                  false, false, false, true);
    }

    ENTITY::SET_ENTITY_HEADING(player, heading_);
}

}  // namespace polygon
