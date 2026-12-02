#include "server_config.h"

#include <fstream>

#include <nlohmann/json.hpp>

namespace gmp {

ServerConfig ServerConfig::Load(const std::string& path) {
    ServerConfig config;

    std::ifstream file(path);
    if (!file.is_open()) {
        // Сервер должен подниматься и без конфига: это удобно для тестов.
        return config;
    }

    nlohmann::json json;
    try {
        file >> json;
    } catch (const std::exception&) {
        return config;
    }

    if (json.contains("network")) {
        const auto& network = json["network"];
        config.network.port = network.value("port", config.network.port);
        config.network.maxClients = network.value("maxClients", config.network.maxClients);
        config.network.appId = network.value("appId", config.network.appId);
    }

    if (json.contains("sync")) {
        const auto& sync = json["sync"];
        config.sync.tickHz = sync.value("tickHz", config.sync.tickHz);
        config.sync.snapshotHz = sync.value("snapshotHz", config.sync.snapshotHz);
        config.sync.interestHz = sync.value("interestHz", config.sync.interestHz);
        config.sync.interpDelayMs = sync.value("interpDelayMs", config.sync.interpDelayMs);
    }

    if (json.contains("world")) {
        const auto& world = json["world"];
        config.world.spawnX = world.value("spawnX", config.world.spawnX);
        config.world.spawnY = world.value("spawnY", config.world.spawnY);
        config.world.spawnZ = world.value("spawnZ", config.world.spawnZ);
        config.world.spawnHeading = world.value("spawnHeading", config.world.spawnHeading);
        config.world.hour = world.value("hour", config.world.hour);
        config.world.minute = world.value("minute", config.world.minute);
    }

    if (json.contains("interest")) {
        const auto& interest = json["interest"];
        config.interest.enterRadius = interest.value("enterRadius", config.interest.enterRadius);
        config.interest.exitRadius = interest.value("exitRadius", config.interest.exitRadius);
        config.interest.maxKnownPerClient =
            interest.value("maxKnownPerClient", config.interest.maxKnownPerClient);
    }

    if (json.contains("ownership")) {
        const auto& ownership = json["ownership"];
        config.ownership.streamOwnerRadius =
            ownership.value("streamOwnerRadius", config.ownership.streamOwnerRadius);
        config.ownership.migrationHysteresis =
            ownership.value("migrationHysteresis", config.ownership.migrationHysteresis);
        config.ownership.vehicleExitGraceSeconds =
            ownership.value("vehicleExitGraceSeconds", config.ownership.vehicleExitGraceSeconds);
        config.ownership.ownerTimeoutSeconds =
            ownership.value("ownerTimeoutSeconds", config.ownership.ownerTimeoutSeconds);
    }

    if (json.contains("auth")) {
        const auto& auth = json["auth"];
        config.auth.ticketSecret = auth.value("ticketSecret", config.auth.ticketSecret);
        config.auth.allowDevMode = auth.value("allowDevMode", config.auth.allowDevMode);
    }

    if (json.contains("rateLimits")) {
        const auto& limits = json["rateLimits"];
        config.rateLimits.rpcPerSecond = limits.value("rpcPerSecond", config.rateLimits.rpcPerSecond);
        config.rateLimits.spawnPerSecond = limits.value("spawnPerSecond", config.rateLimits.spawnPerSecond);
        config.rateLimits.snapshotPacketsPerSecond =
            limits.value("snapshotPacketsPerSecond", config.rateLimits.snapshotPacketsPerSecond);
    }

    return config;
}

}  // namespace gmp
