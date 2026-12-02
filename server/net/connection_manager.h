#pragma once
//
// Менеджер сессий (§1.2). Не зависит от транспорта: работает с абстрактным
// connectionHandle (uint64), поэтому его легко тестировать без сети.
//
// Правило из ответов v2.0: логика проверки тикета — только через
// ITicketValidator, никакого хардкода внутри менеджера.
//
#include <cstdint>
#include <memory>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "i_ticket_validator.h"
#include "math_types.h"
#include "rate_limiter.h"

namespace gmp {

/// Состояние подключения клиента.
enum class SessionState : uint8_t {
    Connecting = 0,
    Authenticated = 1,
    Spawned = 2,
};

struct ClientSession {
    uint64_t connection = 0;      ///< идентификатор транспорта
    uint32_t clientId = 0;        ///< наш id (из тикета)
    std::string displayName;

    SessionState state = SessionState::Connecting;

    Vec3 position;
    Vec3 velocity;
    float heading = 0.f;

    uint32_t dimension = 0;

    /// Состояние движения для §3.2 (MOVE_SPEED, IS_AIMING, IS_RAGDOLL).
    uint16_t moveSpeed = 0;       ///< скорость * 100
    int lastSentMotion = -1;      ///< что уже разослали
    int lastSentMoveSpeed = -1;
    uint8_t inputFlags = 0;        ///< W/A/S/D/Shift/Space/прицел/выстрел
    double lastMoveSeconds = 0.0;
    double spawnSeconds = 0.0;
    double deathSeconds = 0.0;   ///< когда умер (0 — жив)   ///< когда игрок вошёл (льгота на телепорт спавна)  ///< для расчёта допустимого шага
    uint8_t motionFlags = 0;      ///< 1 = целится, 2 = рэгдолл, 4 = в машине

    /// CLOTHES_HASH: пары component/drawable/texture/palette.
    std::vector<uint8_t> appearance;

    /// Отпечаток последнего отправленного состояния по сущности —
    /// для дельта-сжатия снапшотов (Часть III §3.2, модель Quake 3).
    std::unordered_map<uint64_t, uint64_t> lastSentState;
    /// Когда сущность последний раз попадала в снапшот (для keepalive).
    std::unordered_map<uint64_t, double> lastSentSeconds;

    /// Когда последний раз приходило состояние — для таймаут-очистки.
    double lastStateSeconds = 0.0;

    /// Сущности, о которых клиент уже получил EntityCreate (BAN-2).
    std::unordered_set<uint64_t> knownEntities;

    bool vehicleMode = false;
    uint64_t vehicleEntityId = 0;

    uint32_t lastMessageTick = 0;
    uint32_t ping = 0;

    RateLimiter rpcLimiter;
    RateLimiter spawnLimiter;
};

/// Результат попытки авторизации.
struct AuthOutcome {
    bool ok = false;
    std::string reason;
    uint32_t clientId = 0;
};

class ConnectionManager {
public:
    explicit ConnectionManager(TicketValidatorPtr validator, uint32_t maxClients = 200)
        : validator_(std::move(validator)), maxClients_(maxClients) {}

    /// Регистрирует новое подключение (до авторизации).
    ClientSession* AddConnection(uint64_t connection);

    /// Авторизация по тикету.
    AuthOutcome Authenticate(uint64_t connection, const std::string& ticket);

    /// Обновление позиции из пакета клиента.
    bool UpdatePosition(uint64_t connection, const Vec3& position, const Vec3& velocity, float heading,
                        uint32_t tick);

    ClientSession* Find(uint64_t connection);
    ClientSession* FindByClientId(uint32_t clientId);

    void Remove(uint64_t connection);

    std::vector<ClientSession*> All();
    size_t Count() const { return sessions_.size(); }
    bool Empty() const { return sessions_.empty(); }

    /// Проверка частоты RPC. false — пакет надо отбросить.
    bool AllowRpc(uint64_t connection, double deltaSeconds);
    bool AllowSpawn(uint64_t connection, double deltaSeconds);

private:
    TicketValidatorPtr validator_;
    uint32_t maxClients_ = 200;

    std::unordered_map<uint64_t, ClientSession> sessions_;
};

}  // namespace gmp
