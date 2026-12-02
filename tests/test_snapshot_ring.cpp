#include <catch2/catch_test_macros.hpp>
#include <cmath>

#include "snapshot_ring.h"

using namespace gmp;

namespace {
SnapshotSample MakeSample(float timeMs, float x, float vx = 0.f) {
    SnapshotSample sample;
    sample.timeMs = timeMs;
    sample.position = Vec3(x, 0.f, 0.f);
    sample.velocity = Vec3(vx, 0.f, 0.f);
    sample.heading = 0.f;
    sample.valid = true;
    return sample;
}
}  // namespace

TEST_CASE("ZT4: пустой буфер даёт нулевое состояние без падений", "[ring]") {
    SnapshotRing ring;
    const auto state = ring.Sample(0.f);

    REQUIRE(ring.Count() == 0);
    REQUIRE(state.position.x == 0.f);
    REQUIRE_FALSE(state.extrapolated);
}

TEST_CASE("Один сэмпл возвращается как есть", "[ring]") {
    SnapshotRing ring;
    ring.Push(MakeSample(100.f, 5.f));

    const auto state = ring.Sample(100.f);
    REQUIRE(state.position.x == 5.f);
    REQUIRE_FALSE(state.extrapolated);
}

TEST_CASE("Между сэмплами — линейная интерполяция", "[ring]") {
    SnapshotRing ring;
    ring.Push(MakeSample(1000.f, 0.f));
    ring.Push(MakeSample(1100.f, 10.f));

    const auto middle = ring.Sample(1050.f);
    REQUIRE(std::fabs(middle.position.x - 5.f) < 0.001f);
    REQUIRE_FALSE(middle.extrapolated);
}

TEST_CASE("После последнего сэмпла — экстраполяция по скорости", "[ring]") {
    SnapshotRing ring;
    ring.Push(MakeSample(1000.f, 0.f, 10.f));    // 10 м/с
    ring.Push(MakeSample(1100.f, 1.f, 10.f));

    const auto ahead = ring.Sample(1150.f);      // +50 мс
    REQUIRE(ahead.extrapolated);
    REQUIRE(ahead.position.x > 1.f);
}

TEST_CASE("Экстраполяция ограничена по времени", "[ring]") {
    SnapshotRing ring;
    ring.Push(MakeSample(1000.f, 0.f, 10.f));
    ring.Push(MakeSample(1100.f, 1.f, 10.f));

    // 5 секунд вперёд — за пределом 200 мс, держим последнее состояние
    const auto far = ring.Sample(6000.f);
    REQUIRE_FALSE(far.extrapolated);
    REQUIRE(std::fabs(far.position.x - 1.f) < 0.001f);
}

TEST_CASE("Кольцо вытесняет старые сэмплы", "[ring]") {
    SnapshotRing ring;
    for (size_t i = 0; i < SnapshotRing::kCapacity + 10; ++i) {
        ring.Push(MakeSample(static_cast<float>(i * 50), static_cast<float>(i)));
    }

    REQUIRE(ring.Count() == SnapshotRing::kCapacity);
    REQUIRE(ring.Newest().timeMs == static_cast<float>((SnapshotRing::kCapacity + 9) * 50));
}

TEST_CASE("Очистка сбрасывает состояние", "[ring]") {
    SnapshotRing ring;
    ring.Push(MakeSample(1000.f, 1.f));
    ring.Clear();

    REQUIRE(ring.Count() == 0);
    REQUIRE(ring.Sample(1000.f).position.x == 0.f);
}

TEST_CASE("Поворот интерполируется по кратчайшей дуге", "[ring]") {
    SnapshotRing ring;

    SnapshotSample a;
    a.timeMs = 0.f;
    a.heading = 350.f;

    SnapshotSample b;
    b.timeMs = 100.f;
    b.heading = 10.f;

    ring.Push(a);
    ring.Push(b);

    const auto middle = ring.Sample(50.f);

    // через 0°, а не через 180°
    REQUIRE(std::fabs(middle.heading - 360.f) < 1.f);
}
