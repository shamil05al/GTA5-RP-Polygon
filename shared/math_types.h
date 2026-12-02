#pragma once
//
// Базовые математические типы. Своя реализация, без glm и прочих
// зависимостей: по спеке разрешены только библиотеки из Части I.
//
#include <cmath>
#include <cstdint>

namespace gmp {

struct Vec3 {
    float x = 0.f;
    float y = 0.f;
    float z = 0.f;

    Vec3() = default;
    Vec3(float x_, float y_, float z_) : x(x_), y(y_), z(z_) {}

    Vec3 operator+(const Vec3& o) const { return {x + o.x, y + o.y, z + o.z}; }
    Vec3 operator-(const Vec3& o) const { return {x - o.x, y - o.y, z - o.z}; }
    Vec3 operator*(float s) const { return {x * s, y * s, z * s}; }

    Vec3& operator+=(const Vec3& o) { x += o.x; y += o.y; z += o.z; return *this; }

    float LengthSquared() const { return x * x + y * y + z * z; }
    float Length() const { return std::sqrt(LengthSquared()); }

    float DistanceSquared(const Vec3& o) const { return (*this - o).LengthSquared(); }
    float Distance(const Vec3& o) const { return std::sqrt(DistanceSquared(o)); }

    bool IsFinite() const {
        return std::isfinite(x) && std::isfinite(y) && std::isfinite(z);
    }
};

struct Quat {
    float x = 0.f;
    float y = 0.f;
    float z = 0.f;
    float w = 1.f;

    Quat() = default;
    Quat(float x_, float y_, float z_, float w_) : x(x_), y(y_), z(z_), w(w_) {}

    /// Нормализация: после интерполяции кватернион «уезжает».
    Quat Normalized() const {
        const float len = std::sqrt(x * x + y * y + z * z + w * w);
        if (len <= 1e-6f) return {};
        return {x / len, y / len, z / len, w / len};
    }

    /// Угол поворота вокруг вертикальной оси в градусах (heading GTA).
    float Heading() const {
        const float siny = 2.f * (w * z + x * y);
        const float cosy = 1.f - 2.f * (y * y + z * z);
        float degrees = std::atan2(siny, cosy) * 180.f / 3.14159265358979323846f;
        if (degrees < 0.f) degrees += 360.f;
        return degrees;
    }

    /// Кратчайшая дуга между углами — иначе поворот идёт «через 350°».
    static float ShortestAngleDelta(float from, float to) {
        float delta = std::fmod(to - from + 540.f, 360.f) - 180.f;
        return delta;
    }
};

}  // namespace gmp
