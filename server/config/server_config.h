#pragma once
//
// Конфигурация сервера (§3.6). Загружается из JSON, значения по умолчанию —
// в коде, чтобы сервер поднимался без файла.
//
#include <cstdint>
#include <string>

#include "ownership_manager.h"

namespace gmp {

struct NetworkConfig {
    uint16_t port = 4499;
    uint16_t webSocketPort = 4498;   ///< служебный канал (позже)
    uint32_t maxClients = 200;
    std::string appId = "PolygonRP";
};

struct SyncConfig {
    uint32_t tickHz = 30;            ///< серверный тик
    uint32_t snapshotHz = 20;        ///< частота снапшотов
    uint32_t interestHz = 5;         ///< частота пересчёта видимости
    float interpDelayMs = 120.f;     ///< задержка интерполяции на клиенте (справочно)
};

struct InterestConfigFile {
    float enterRadius = 400.f;
    float exitRadius = 450.f;
    size_t maxKnownPerClient = 2048;
};

/// Мир: общая точка появления и время суток.
struct WorldConfig {
    float spawnX = 205.f;        ///< парковка у Легиона
    float spawnY = -800.f;
    float spawnZ = 30.f;
    float spawnHeading = 0.f;
    int hour = 12;               ///< единое время для всех клиентов
    int minute = 0;
};

struct AuthConfig {
    /// Секрет для проверки тикетов от веб-бэкенда. Если пуст — dev-режим (без проверки).
    std::string ticketSecret;
    bool allowDevMode = true;
};

struct RateLimitConfig {
    uint32_t rpcPerSecond = 30;
    uint32_t spawnPerSecond = 2;
    uint32_t snapshotPacketsPerSecond = 30;
};

struct ServerConfig {
    NetworkConfig network;
    SyncConfig sync;
    InterestConfigFile interest;
    WorldConfig world;
    OwnershipConfig ownership;
    AuthConfig auth;
    RateLimitConfig rateLimits;

    /// Читает JSON. При отсутствии файла или ошибке возвращает значения по умолчанию.
    static ServerConfig Load(const std::string& path);
};

}  // namespace gmp
