#pragma once
//
// Квантование координат и углов (§3.1, тест ZT10: ошибка ≤ 1 мм).
//
// Мировые координаты GTA лежат в диапазоне примерно ±10000 м.
// Квантуем в int32 с шагом 0.5 мм: покрытие ±1 073 741 м, точность 0.5 мм.
//
#include <cstdint>

#include "math_types.h"

namespace gmp {

/// Масштаб позиции: 2000 единиц на метр (0.5 мм).
constexpr double kPosScale = 2000.0;

/// Масштаб угла: 100 единиц на градус (0.01°).
constexpr double kAngleScale = 100.0;

/// Масштаб скорости: 100 единиц на м/с (1 см/с).
constexpr double kVelScale = 100.0;

inline int32_t QuantizePos(float value) {
    const double scaled = static_cast<double>(value) * kPosScale;
    if (scaled >= 2147483647.0) return 2147483647;
    if (scaled <= -2147483648.0) return -2147483647 - 1;
    return static_cast<int32_t>(scaled < 0 ? scaled - 0.5 : scaled + 0.5);
}

inline float DequantizePos(int32_t value) {
    return static_cast<float>(static_cast<double>(value) / kPosScale);
}

inline int16_t QuantizeAngle(float degrees) {
    const double scaled = static_cast<double>(degrees) * kAngleScale;
    if (scaled >= 32767.0) return 32767;
    if (scaled <= -32768.0) return -32768;
    return static_cast<int16_t>(scaled < 0 ? scaled - 0.5 : scaled + 0.5);
}

inline float DequantizeAngle(int16_t value) {
    return static_cast<float>(static_cast<double>(value) / kAngleScale);
}

inline int16_t QuantizeVelocity(float value) {
    const double scaled = static_cast<double>(value) * kVelScale;
    if (scaled >= 32767.0) return 32767;
    if (scaled <= -32768.0) return -32768;
    return static_cast<int16_t>(scaled < 0 ? scaled - 0.5 : scaled + 0.5);
}

inline float DequantizeVelocity(int16_t value) {
    return static_cast<float>(static_cast<double>(value) / kVelScale);
}

/// Квантованная позиция — 12 байт вместо 12 float (32 бит на ось).
struct QPos {
    int32_t x = 0;
    int32_t y = 0;
    int32_t z = 0;

    static QPos From(const Vec3& v) { return {QuantizePos(v.x), QuantizePos(v.y), QuantizePos(v.z)}; }
    Vec3 ToVec3() const { return {DequantizePos(x), DequantizePos(y), DequantizePos(z)}; }
};

struct QVel {
    int16_t x = 0;
    int16_t y = 0;
    int16_t z = 0;

    static QVel From(const Vec3& v) {
        return {QuantizeVelocity(v.x), QuantizeVelocity(v.y), QuantizeVelocity(v.z)};
    }
    Vec3 ToVec3() const { return {DequantizeVelocity(x), DequantizeVelocity(y), DequantizeVelocity(z)}; }
};

struct QAngle {
    int16_t pitch = 0;
    int16_t roll = 0;
    int16_t yaw = 0;

    static QAngle From(const Quat& q) {
        return {0, 0, QuantizeAngle(q.Heading())};
    }
};

}  // namespace gmp
