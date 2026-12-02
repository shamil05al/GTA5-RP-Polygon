#include <catch2/catch_test_macros.hpp>
#include <cmath>

#include "quantize.h"

using namespace gmp;

TEST_CASE("ZT10: квантование позиции даёт ошибку не больше 1 мм", "[quantize]") {
    const float samples[] = {0.f, 0.001f, -0.001f, 12.3456f, -987.654f, 1000.f, -1000.f, 9999.9f};

    for (const float value : samples) {
        const float restored = DequantizePos(QuantizePos(value));
        const float error = std::fabs(restored - value);
        REQUIRE(error <= 0.001f);
    }
}

TEST_CASE("Квантование позиции переживает границы диапазона", "[quantize]") {
    const float huge = 1.0e6f;
    const float restored = DequantizePos(QuantizePos(huge));
    REQUIRE(std::isfinite(restored));
    REQUIRE(restored > 0.f);
}

TEST_CASE("Квантование угла: точность 0.01 градуса", "[quantize]") {
    for (float degrees = -180.f; degrees <= 180.f; degrees += 7.5f) {
        const float restored = DequantizeAngle(QuantizeAngle(degrees));
        REQUIRE(std::fabs(restored - degrees) <= 0.01f);
    }
}

TEST_CASE("Квантование скорости: точность 1 см/с", "[quantize]") {
    for (float speed = -30.f; speed <= 30.f; speed += 3.3f) {
        const float restored = DequantizeVelocity(QuantizeVelocity(speed));
        REQUIRE(std::fabs(restored - speed) <= 0.01f);
    }
}

TEST_CASE("QPos и QVel туда-обратно", "[quantize]") {
    const Vec3 position(123.456f, -789.012f, 30.5f);
    const Vec3 restored = QPos::From(position).ToVec3();

    REQUIRE(std::fabs(restored.x - position.x) <= 0.001f);
    REQUIRE(std::fabs(restored.y - position.y) <= 0.001f);
    REQUIRE(std::fabs(restored.z - position.z) <= 0.001f);

    const Vec3 velocity(1.5f, -2.25f, 0.f);
    const Vec3 restoredVelocity = QVel::From(velocity).ToVec3();

    REQUIRE(std::fabs(restoredVelocity.x - velocity.x) <= 0.01f);
    REQUIRE(std::fabs(restoredVelocity.y - velocity.y) <= 0.01f);
}
