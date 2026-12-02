#include <catch2/catch_test_macros.hpp>
#include <cmath>
#include <vector>

#include "codec.h"

using namespace gmp;

TEST_CASE("ZT1: снапшот кодируется и декодируется без потерь", "[codec]") {
    Snapshot source;
    source.serverTick = 4242;

    EntitySnapshot entity;
    entity.netId.id = 100001;
    entity.netId.generation = 3;
    entity.position = QPos::From(Vec3(100.25f, -200.5f, 30.75f));
    entity.rotation = {0, 0, QuantizeAngle(45.f)};
    entity.velocity = QVel::From(Vec3(1.5f, 0.f, -2.f));
    entity.stateFlags = 0b1011;
    entity.healthPct = 87;
    entity.deltaMask = 0xFF;

    source.entities.push_back(entity);

    std::vector<uint8_t> buffer;
    const size_t written = EncodeSnapshot(source, buffer);

    REQUIRE(written == buffer.size());
    REQUIRE(written > 10);

    Snapshot decoded;
    REQUIRE(DecodeSnapshot(buffer.data(), buffer.size(), decoded));

    REQUIRE(decoded.serverTick == source.serverTick);
    REQUIRE(decoded.entities.size() == 1);

    const auto& result = decoded.entities.front();
    REQUIRE(result.netId.id == entity.netId.id);
    REQUIRE(result.netId.generation == entity.netId.generation);
    REQUIRE(result.position.x == entity.position.x);
    REQUIRE(result.position.y == entity.position.y);
    REQUIRE(result.position.z == entity.position.z);
    REQUIRE(result.velocity.x == entity.velocity.x);
    REQUIRE(result.stateFlags == entity.stateFlags);
    REQUIRE(result.healthPct == entity.healthPct);
}

TEST_CASE("Битый пакет отвергается, а не роняет декодер", "[codec]") {
    const std::vector<uint8_t> garbage = {1, 2, 3, 4, 5, 6, 7, 8, 9, 10};

    Snapshot decoded;
    REQUIRE_FALSE(DecodeSnapshot(garbage.data(), garbage.size(), decoded));
    REQUIRE(decoded.entities.empty());
}

TEST_CASE("Пустой буфер не ломает декодер", "[codec]") {
    Snapshot decoded;
    REQUIRE_FALSE(DecodeSnapshot(nullptr, 0, decoded));
    REQUIRE(decoded.entities.empty());
}

TEST_CASE("Много сущностей в одном снапшоте", "[codec]") {
    Snapshot source;
    source.serverTick = 1;

    for (int i = 0; i < 100; ++i) {
        EntitySnapshot entity;
        entity.netId.id = 100000 + static_cast<uint64_t>(i);
        entity.netId.generation = 1;
        entity.position = QPos::From(Vec3(static_cast<float>(i), 0.f, 0.f));
        source.entities.push_back(entity);
    }

    std::vector<uint8_t> buffer;
    EncodeSnapshot(source, buffer);

    Snapshot decoded;
    REQUIRE(DecodeSnapshot(buffer.data(), buffer.size(), decoded));
    REQUIRE(decoded.entities.size() == 100);
    REQUIRE(decoded.entities[99].netId.id == 100099);
}
