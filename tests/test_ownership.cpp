#include <catch2/catch_test_macros.hpp>

#include "ownership_manager.h"
#include "entity_registry.h"

using namespace gmp;

namespace {
NetEntity MakeVehicle(uint64_t id, uint32_t owner, const Vec3& position = Vec3(0, 0, 0)) {
    NetEntity entity;
    entity.netId = EntityNetId{id, 1};
    entity.type = EntityType::Vehicle;
    entity.position = position;
    entity.ownerClientId = owner;
    entity.authority = owner == 0 ? AuthorityMode::ServerOwned : AuthorityMode::PlayerOwned;
    return entity;
}
}  // namespace

TEST_CASE("Игрок не может забрать владение у другого игрока", "[ownership]") {
    OwnershipManager manager;

    NetEntity entity = MakeVehicle(1001, 1, Vec3(0, 0, 0));
    std::vector<PlayerPresence> players = {
        PlayerPresence{1, Vec3(1, 0, 0), true},
        PlayerPresence{2, Vec3(2, 0, 0), true},
    };

    REQUIRE(manager.RequestOwnership(entity, 2, players));
    REQUIRE(entity.ownerClientId == 2);
    REQUIRE(entity.authority == AuthorityMode::PlayerOwned);
}

TEST_CASE("Нельзя забрать машину издалека", "[ownership]") {
    OwnershipManager manager;

    NetEntity entity = MakeVehicle(1001, 1, Vec3(0, 0, 0));
    std::vector<PlayerPresence> players = {
        PlayerPresence{2, Vec3(5000, 0, 0), true},
    };

    REQUIRE_FALSE(manager.RequestOwnership(entity, 2, players));
    REQUIRE(entity.ownerClientId == 1);
}

TEST_CASE("Игрок (PlayerPed) не отдаётся другому клиенту", "[ownership]") {
    OwnershipManager manager;

    NetEntity player;
    player.netId = EntityNetId{2001, 1};
    player.type = EntityType::PlayerPed;
    player.position = Vec3(0, 0, 0);
    player.ownerClientId = 1;

    std::vector<PlayerPresence> players = {PlayerPresence{2, Vec3(1, 0, 0), true}};

    REQUIRE_FALSE(manager.RequestOwnership(player, 2, players));
    REQUIRE(player.ownerClientId == 1);
}

TEST_CASE("После выхода из машины владение не меняется до истечения grace", "[ownership]") {
    OwnershipManager manager;

    NetEntity entity = MakeVehicle(1001, 1, Vec3(0, 0, 0));
    manager.ReleaseOwnership(entity, 100.0);

    std::vector<NetEntity*> entities = {&entity};
    std::vector<PlayerPresence> players = {
        PlayerPresence{1, Vec3(100, 0, 0), true},
        PlayerPresence{2, Vec3(1, 0, 0), true},
    };

    manager.UpdateStreamOwners(entities, players, 101.0);   // прошла 1 секунда, grace 2
    REQUIRE(entity.ownerClientId == 1);
}

TEST_CASE("После grace ближайший забирает владение", "[ownership]") {
    OwnershipManager manager;

    NetEntity entity = MakeVehicle(1001, 1, Vec3(0, 0, 0));
    manager.ReleaseOwnership(entity, 100.0);

    std::vector<NetEntity*> entities = {&entity};
    std::vector<PlayerPresence> players = {
        PlayerPresence{1, Vec3(100, 0, 0), true},
        PlayerPresence{2, Vec3(1, 0, 0), true},
    };

    manager.UpdateStreamOwners(entities, players, 103.0);   // grace истёк
    REQUIRE(entity.ownerClientId == 2);
}

TEST_CASE("Гистерезис не даёт дёргать владельца", "[ownership]") {
    OwnershipManager manager;

    NetEntity entity = MakeVehicle(1001, 1, Vec3(0, 0, 0));

    std::vector<NetEntity*> entities = {&entity};
    std::vector<PlayerPresence> players = {
        PlayerPresence{1, Vec3(10, 0, 0), true},    // владелец ближе
        PlayerPresence{2, Vec3(20, 0, 0), true},
    };

    manager.UpdateStreamOwners(entities, players, 200.0);
    REQUIRE(entity.ownerClientId == 1);
}
