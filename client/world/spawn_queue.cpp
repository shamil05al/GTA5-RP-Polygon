#include "spawn_queue.h"

#include "natives.h"

namespace polygon {

namespace {
constexpr float kSpawnWindowSeconds = 60.f;  // сколько ждём, пока игра догрузится
constexpr float kOnSpotSquared = 9.f;        // 3 м — считаем, что уже на месте
constexpr float kResetDistanceSquared = 625.f;  // 25 м — значит игра отбросила назад
}  // namespace

void SpawnQueue::SetSpawn(const gmp::Vec3& position, float heading, float nowSeconds) {
    position_ = position;
    heading_ = heading;
    applyUntil_ = nowSeconds + kSpawnWindowSeconds;
    hasSpawn_ = true;
    confirmed_ = false;
}

void SpawnQueue::Tick(float nowSeconds) {
    if (!hasSpawn_ || confirmed_ || nowSeconds > applyUntil_) return;

    const Ped player = PLAYER::PLAYER_PED_ID();
    if (player == 0 || !ENTITY::DOES_ENTITY_EXIST(player)) return;

    const Vector3 current = ENTITY::GET_ENTITY_COORDS(player, true);
    const float dx = current.x - position_.x;
    const float dy = current.y - position_.y;
    const float dz = current.z - position_.z;
    const float distanceSquared = dx * dx + dy * dy + dz * dz;

    // игрок уже на точке — больше не трогаем его никогда
    if (distanceSquared < kOnSpotSquared) {
        confirmed_ = true;
        return;
    }

    // рядом с точкой (но не вплотную) — это игрок сам ходит, не мешаем
    if (distanceSquared < kResetDistanceSquared) return;

    // далеко — игру вернуло на сюжетную позицию, ставим обратно
    if (PED::IS_PED_A_PLAYER(player)) {
        PED::SET_PED_COORDS_KEEP_VEHICLE(player, position_.x, position_.y, position_.z);
    } else {
        ENTITY::SET_ENTITY_COORDS(player, position_.x, position_.y, position_.z,
                                  false, false, false, true);
    }

    ENTITY::SET_ENTITY_HEADING(player, heading_);
}

}  // namespace polygon
