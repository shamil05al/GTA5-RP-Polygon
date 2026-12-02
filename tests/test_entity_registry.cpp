#include <catch2/catch_test_macros.hpp>

#include "entity_registry.h"

using namespace gmp;

TEST_CASE("Реестр выдаёт уникальные id со сдвигом 100000", "[registry]") {
    EntityRegistry registry;

    const auto first = registry.Create(EntityType::Vehicle, 123, Vec3(0, 0, 0), 0.f, 1,
                                       AuthorityMode::PlayerOwned, 1);
    const auto second = registry.Create(EntityType::Ped, 456, Vec3(1, 0, 0), 0.f, 1,
                                        AuthorityMode::PlayerOwned, 1);

    REQUIRE(first.id >= 100000);
    REQUIRE(second.id == first.id + 1);
    REQUIRE(registry.Size() == 2);
}

TEST_CASE("Битая generation отвергается (BAN-9)", "[registry]") {
    EntityRegistry registry;

    const auto created = registry.Create(EntityType::Vehicle, 1, Vec3(0, 0, 0), 0.f, 1,
                                         AuthorityMode::PlayerOwned, 1);

    REQUIRE(registry.ValidateGeneration(created.id, created.generation));
    REQUIRE_FALSE(registry.ValidateGeneration(created.id, created.generation + 1));
    REQUIRE_FALSE(registry.ValidateGeneration(999999, created.generation));
}

TEST_CASE("Состояние применяется только владельцем-сущностью", "[registry]") {
    EntityRegistry registry;

    const auto created = registry.Create(EntityType::Vehicle, 1, Vec3(0, 0, 0), 0.f, 7,
                                         AuthorityMode::PlayerOwned, 1);

    REQUIRE(registry.ApplyState(created.id, created.generation, Vec3(10, 0, 0),
                                Quat(0, 0, 0, 1), Vec3(1, 0, 0), 5));

    const NetEntity* entity = registry.Find(created.id);
    REQUIRE(entity != nullptr);
    REQUIRE(entity->position.x == 10.f);
    REQUIRE(entity->lastStateTick == 5);
}

TEST_CASE("Нечисловая позиция не применяется", "[registry]") {
    EntityRegistry registry;

    const auto created = registry.Create(EntityType::Vehicle, 1, Vec3(0, 0, 0), 0.f, 1,
                                         AuthorityMode::PlayerOwned, 1);

    const float nan = std::numeric_limits<float>::quiet_NaN();
    REQUIRE_FALSE(registry.ApplyState(created.id, created.generation, Vec3(nan, 0, 0),
                                      Quat(0, 0, 0, 1), Vec3(0, 0, 0), 2));

    const NetEntity* entity = registry.Find(created.id);
    REQUIRE(entity->position.x == 0.f);
}

TEST_CASE("Удаление убирает сущность из реестра", "[registry]") {
    EntityRegistry registry;

    const auto created = registry.Create(EntityType::Ped, 1, Vec3(0, 0, 0), 0.f, 1,
                                         AuthorityMode::PlayerOwned, 1);

    REQUIRE(registry.Destroy(created.id));
    REQUIRE(registry.Find(created.id) == nullptr);
    REQUIRE_FALSE(registry.Destroy(created.id));
}

TEST_CASE("Сущности без владельца собираются отдельно", "[registry]") {
    EntityRegistry registry;

    registry.Create(EntityType::Vehicle, 1, Vec3(0, 0, 0), 0.f, 0, AuthorityMode::ServerOwned, 1);
    registry.Create(EntityType::Vehicle, 1, Vec3(0, 0, 0), 0.f, 5, AuthorityMode::PlayerOwned, 1);

    REQUIRE(registry.WithoutOwner().size() == 1);
}
