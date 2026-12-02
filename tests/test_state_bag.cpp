#include <catch2/catch_test_macros.hpp>

#include "state_bag.h"

using namespace gmp;

TEST_CASE("State bag хранит и отдаёт значения", "[statebag]") {
    StateBag bag;

    bag.Set(StateKey::Health, 100);
    bag.Set(StateKey::EngineOn, true);
    bag.Set(StateKey::SteeringAngle, 12.5f);

    REQUIRE(bag.Has(StateKey::Health));
    REQUIRE(bag.GetOr<int32_t>(StateKey::Health, 0) == 100);
    REQUIRE(bag.GetOr<bool>(StateKey::EngineOn, false));
    REQUIRE(bag.GetOr<float>(StateKey::SteeringAngle, 0.f) == 12.5f);
}

TEST_CASE("Отсутствующий ключ даёт значение по умолчанию", "[statebag]") {
    StateBag bag;

    REQUIRE_FALSE(bag.Has(StateKey::Health));
    REQUIRE(bag.GetOr<int32_t>(StateKey::Health, 42) == 42);
}

TEST_CASE("Неверный тип не роняет приложение", "[statebag]") {
    StateBag bag;
    bag.Set(StateKey::Health, 100);

    // просим float там, где int32_t — должен вернуться fallback
    REQUIRE(bag.GetOr<float>(StateKey::Health, -1.f) == -1.f);
}

TEST_CASE("Удаление ключа работает", "[statebag]") {
    StateBag bag;
    bag.Set(StateKey::Health, 100);
    bag.Remove(StateKey::Health);

    REQUIRE_FALSE(bag.Has(StateKey::Health));
    REQUIRE(bag.Size() == 0);
}

TEST_CASE("Векторные значения сохраняются целиком", "[statebag]") {
    StateBag bag;
    bag.Set(StateKey::Position, Vec3(1.f, 2.f, 3.f));

    const StateValue* value = bag.Get(StateKey::Position);
    REQUIRE(value != nullptr);

    const Vec3* position = std::get_if<Vec3>(value);
    REQUIRE(position != nullptr);
    REQUIRE(position->y == 2.f);
}
