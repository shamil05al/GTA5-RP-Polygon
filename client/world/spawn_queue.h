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

    /// Вызывать каждый кадр: ставит игрока на точку, пока игра его не «вернёт».
    void Tick(float nowSeconds) const;

    bool HasSpawn() const { return hasSpawn_; }

private:
    gmp::Vec3 position_{};
    float heading_ = 0.f;
    float applyUntil_ = 0.f;
    bool hasSpawn_ = false;
};

}  // namespace polygon
