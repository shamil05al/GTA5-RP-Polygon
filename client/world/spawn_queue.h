#pragma once
//
// Очередь появления игрока (ТЗ §2.6 spawn_queue).
// Точку появления присылает сервер, чтобы все заходили в одно место,
// а не туда, где сохранился сюжетный режим.
//
#include "math_types.h"

namespace polygon {

class SpawnQueue {
public:
    /// Сохранить точку от сервера и запустить окно применения.
    void SetSpawn(const gmp::Vec3& position, float heading, float nowSeconds);

    /// Вызывать каждый кадр. Ставит игрока на точку только если игра его
    /// отбросила далеко (загрузка сюжета), но не мешает ходить рядом.
    void Tick(float nowSeconds);

    bool HasSpawn() const { return hasSpawn_; }
    bool Confirmed() const { return confirmed_; }

private:
    gmp::Vec3 position_{};
    float heading_ = 0.f;
    float applyUntil_ = 0.f;
    bool hasSpawn_ = false;
    bool confirmed_ = false;
};

}  // namespace polygon
