#include <catch2/catch_test_macros.hpp>

#include "entity_registry.h"
#include "interest_manager.h"

using namespace gmp;

TEST_CASE("Сущность в радиусе появляется у клиента один раз", "[interest]") {
    EntityRegistry registry;
    registry.Create(EntityType::Vehicle, 1, Vec3(100, 0, 0), 0.f, 1, AuthorityMode::PlayerOwned, 1);

    InterestManager interest;
    interest.SetPosition(1, Vec3(0, 0, 0));

    const auto deltas = interest.Update(registry.Map());
    REQUIRE(deltas.size() == 1);
    REQUIRE(deltas.front().toCreate.size() == 1);

    // второй пересчёт: ничего нового, дельт нет
    const auto second = interest.Update(registry.Map());
    REQUIRE(second.empty());
}

TEST_CASE("Вне enterRadius сущность не появляется", "[interest]") {
    EntityRegistry registry;
    // enter 400: точка на 420 не должна попасть в известные
    registry.Create(EntityType::Vehicle, 1, Vec3(420, 0, 0), 0.f, 1, AuthorityMode::PlayerOwned, 1);

    InterestManager interest;
    interest.SetPosition(1, Vec3(0, 0, 0));

    REQUIRE(interest.Update(registry.Map()).empty());
    REQUIRE(interest.KnownCount(1) == 0);
}

TEST_CASE("Вышедшая за exitRadius сущность исчезает", "[interest]") {
    EntityRegistry registry;
    registry.Create(EntityType::Vehicle, 1, Vec3(100, 0, 0), 0.f, 1, AuthorityMode::PlayerOwned, 1);

    InterestManager interest;
    interest.SetPosition(1, Vec3(0, 0, 0));
    REQUIRE(interest.Update(registry.Map()).size() == 1);

    // отъехали далеко
    interest.SetPosition(1, Vec3(600, 0, 0));
    const auto deltas = interest.Update(registry.Map());

    REQUIRE(deltas.size() == 1);
    REQUIRE(deltas.front().toDestroy.size() == 1);
    REQUIRE(interest.KnownCount(1) == 0);
}

TEST_CASE("Гистерезис: известная сущность не исчезает на enterRadius", "[interest]") {
    EntityRegistry registry;
    registry.Create(EntityType::Vehicle, 1, Vec3(0, 0, 0), 0.f, 1, AuthorityMode::PlayerOwned, 1);

    InterestManager interest;
    interest.SetPosition(1, Vec3(0, 0, 0));
    REQUIRE(interest.Update(registry.Map()).size() == 1);

    // отошли на 420 — больше enter (400), но меньше exit (450): сущность остаётся
    interest.SetPosition(1, Vec3(420, 0, 0));
    REQUIRE(interest.Update(registry.Map()).empty());
    REQUIRE(interest.KnownCount(1) == 1);
}

TEST_CASE("Разные измерения не видят друг друга", "[interest]") {
    EntityRegistry registry;
    const auto created = registry.Create(EntityType::Vehicle, 1, Vec3(10, 0, 0), 0.f, 1,
                                         AuthorityMode::PlayerOwned, 1);

    // переносим сущность в другое измерение
    auto& entities = const_cast<std::unordered_map<uint64_t, NetEntity>&>(registry.Map());
    entities.at(created.id).dimension = 2;

    InterestManager interest;
    interest.SetPosition(1, Vec3(0, 0, 0), 0);

    REQUIRE(interest.Update(registry.Map()).empty());
    REQUIRE(interest.KnownCount(1) == 0);
}
