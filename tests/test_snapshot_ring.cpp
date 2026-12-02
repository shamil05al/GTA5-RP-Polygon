#include <catch2/catch_test_macros.hpp>
#include <cmath>

#include "snapshot_ring.h"

using namespace gmp;

namespace {
SnapshotSample MakeSample(uint32_t tick, float x, float vx = 0.f) {
    SnapshotSample sample;
    sample.serverTick = tick;
    sample.position = Vec3(x, 0.f, 0.f);
    sample.velocity = Vec3(vx, 0.f, 0.f);
    sample.rotation = Quat(0.f, 0.f, 0.f, 1.f);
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
    ring.Push(MakeSample(100, 5.f));

    const auto state = ring.Sample(100.f);
    REQUIRE(state.position.x == 5.f);
    REQUIRE_FALSE(state.extrapolated);
}

TEST_CASE("Между сэмплами — линейная интерполяция", "[ring]") {
    SnapshotRing ring;
    ring.Push(MakeSample(100, 0.f));
    ring.Push(MakeSample(200, 10.f));

    const auto middle = ring.Sample(150.f);
    REQUIRE(std::fabs(middle.position.x - 5.f) < 0.001f);
}

TEST_CASE("После последнего сэмпла — экстраполяция по скорости", "[ring]") {
    SnapshotRing ring;
    ring.Push(MakeSample(100, 0.f, 1.f));    // 1 м/тик
    ring.Push(MakeSample(200, 10.f, 1.f));

    const auto ahead = ring.Sample(250.f);
    REQUIRE(ahead.extrapolated);
    REQUIRE(ahead.position.x > 10.f);
}

TEST_CASE("Экстраполяция ограничена по времени", "[ring]") {
    SnapshotRing ring;
    ring.Push(MakeSample(100, 0.f, 1.f));
    ring.Push(MakeSample(200, 10.f, 1.f));

    const auto far = ring.Sample(5000.f, 4.f);
    REQUIRE(std::fabs(far.position.x - 10.f) < 0.001f);   // не улетаем
}

TEST_CASE("Кольцо вытесняет старые сэмплы", "[ring]") {
    SnapshotRing ring;
    for (uint32_t i = 0; i < SnapshotRing::kCapacity + 10; ++i) {
        ring.Push(MakeSample(i, static_cast<float>(i)));
    }

    REQUIRE(ring.Count() == SnapshotRing::kCapacity);
    REQUIRE(ring.Newest().serverTick == SnapshotRing::kCapacity + 9);
}

TEST_CASE("Очистка сбрасывает состояние", "[ring]") {
    SnapshotRing ring;
    ring.Push(MakeSample(1, 1.f));
    ring.Clear();

    REQUIRE(ring.Count() == 0);
    REQUIRE(ring.Sample(1.f).position.x == 0.f);
}
