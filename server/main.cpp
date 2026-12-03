// Точка входа сервера (§1.1).
//
// Минимальный, но рабочий цикл для проверки синхронизации:
//   - приём подключений и рукопожатие по тикету;
//   - приём состояния клиента (позиция/поворот);
//   - реестр сущностей;
//   - interest + ownership;
//   - снапшоты известных сущностей 20 Гц.
//
// Всё второстепенное (античит, экономика, БД, веб) — заглушки по требованию.
//
#include <algorithm>
#include <atomic>
#include <cmath>
#include <chrono>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <memory>
#include <sstream>
#include <string>
#include <thread>
#include <unordered_map>
#include <vector>

#include "codec.h"
#include "connection_manager.h"
#include "account_ticket_validator.h"
#include "auth_service.h"
#include "dev_ticket_validator.h"
#include "entity_registry.h"
#include "gns_server.h"
#include "http_service.h"
#include <nlohmann/json.hpp>

#include "http_service.h"
#include <nlohmann/json.hpp>

#if __has_include(<sqlite3.h>)
#include "sqlite_persistence_provider.h"
#define POLYGON_HAS_SQLITE 1
#endif
#include "interest_manager.h"
#include "ownership_manager.h"
#include "server_config.h"
#include "snapshot_builder.h"

using namespace gmp;

namespace {

/// Типы сообщений прикладного уровня (совпадают с PacketType из shared/protocol.h).
constexpr uint16_t kHandshake = 1;
constexpr uint16_t kServerInfo = 37;
// Валидация движения (VAL-3 спидхак, VAL-4 телепорт)
constexpr float kMaxPedSpeed = 12.f;        // бег ~43 км/ч
constexpr float kMoveTolerance = 2.5f;      // мягкий люфт на пакет
constexpr float kTeleportDistance = 100.f;  // жёсткий порог

/// Одежда из базы по clientId — чтобы показать её другим сразу при входе
std::unordered_map<uint32_t, std::vector<uint8_t>> g_dbClothes;

/// Занятые места: ключ = vehicleId * 8 + seat, значение = clientId
std::unordered_map<uint64_t, uint32_t> g_vehicleSeats;
std::unordered_map<uint64_t, int> g_seatOfPlayer;   ///< clientId → место

std::atomic<uint32_t> rejectedAuthority{0};
std::atomic<uint32_t> rejectedTeleports{0};
std::atomic<uint32_t> rejectedSpeed{0};

constexpr uint16_t kCorrection = 35;
constexpr uint16_t kVehicleState = 41;
constexpr uint16_t kHeartbeat = 36;
constexpr uint16_t kEntityCreate = 3;
constexpr uint16_t kEntityDestroy = 4;
constexpr uint16_t kStateBag = 40;
constexpr uint16_t kRpc = 9;
constexpr uint16_t kRpcSetAppearance = 1;
constexpr uint16_t kRpcRequestSpawnVehicle = 2;
constexpr uint16_t kRpcReportDamage = 3;
constexpr uint16_t kRpcDeath = 4;
constexpr uint16_t kRespawn = 42;
constexpr uint16_t kHandshakeResult = 2;
constexpr uint16_t kSnapshot = 32;
constexpr uint16_t kClientState = 33;

/// Сколько реальных секунд длится одна игровая минута.
constexpr double kSecondsPerGameMinute = 2.0;

constexpr uint8_t kAuthOk = 0;
constexpr uint8_t kAuthBadVersion = 1;
constexpr uint8_t kAuthBadTicket = 2;
constexpr uint8_t kAuthServerFull = 3;

/// Минимальное состояние клиента.
struct ClientStateMessage {
    uint32_t clientTick = 0;
    Vec3 position;
    Quat rotation;
    Vec3 velocity;
};

void Log(const char* format, ...) {
    va_list args;
    va_start(args, format);
    std::vprintf(format, args);
    va_end(args);
    std::printf("\n");
    std::fflush(stdout);
}

/// Спавн заглушки: несколько машин и педов рядом со стартовой точкой,
/// чтобы было что синхронизировать до появления менеджера населения.
/// Отправляет одну дельту StateBag (§3.2) в соединение.
void SendStateBagDelta(GnsServer& server, uint64_t connection, uint64_t entityId, StateKey key,
                       const StateValue& value, uint32_t tick) {
    std::vector<uint8_t> buffer;
    ByteWriter writer(buffer);

    writer.U16(kStateBag);
    writer.U16(1);
    writer.U64(entityId);
    writer.U16(static_cast<uint16_t>(key));
    EncodeStateValue(writer, value);

    server.Send(connection, buffer.data(), buffer.size(), true);
}

/// Рассылает дельту всем заспавненным игрокам.
void BroadcastStateBagDelta(GnsServer& server, ConnectionManager& connections, uint64_t entityId,
                            StateKey key, const StateValue& value, uint32_t tick) {
    std::vector<uint8_t> buffer;
    ByteWriter writer(buffer);

    writer.U16(kStateBag);
    writer.U16(1);
    writer.U64(entityId);
    writer.U16(static_cast<uint16_t>(key));
    EncodeStateValue(writer, value);

    for (ClientSession* other : connections.All()) {
        if (other->state != SessionState::Spawned) continue;
        server.Send(other->connection, buffer.data(), buffer.size(), true);
    }
}


/// Пресет внешности (проверенные ID для mp_m_freemode_01).
/// Используется, если клиент ещё не прислал свою одежду.
const std::vector<uint8_t>& DefaultAppearance() {
    static const std::vector<uint8_t> preset = {
        0, 0, 0, 0,       // 0  голова
        1, 1, 0, 0,       // 1  борода
        2, 2, 0, 0,       // 2  волосы
        3, 15, 0, 0,      // 3  торс (футболка)
        4, 21, 0, 0,      // 4  штаны (джинсы)
        5, 255, 0, 0,     // 5  парашют (нет)
        6, 34, 0, 0,      // 6  обувь
        7, 255, 0, 0,     // 7  аксессуар (нет)
        8, 15, 0, 0,      // 8  нижняя рубашка
        9, 255, 0, 0,     // 9  бронежилет (нет)
        10, 255, 0, 0,    // 10 наклейки (нет)
        11, 15, 0, 0,     // 11 верхняя одежда
    };
    return preset;
}

/// CLOTHES_HASH: 10 компонентов по 3 байта = 30 байт (укладываемся в StateBytes).
StateValue PackClothes(const std::vector<uint8_t>& appearance) {
    StateBytes bytes{};
    size_t offset = 0;

    const size_t components = appearance.size() / 4;
    for (size_t i = 0; i < components && offset + 3 <= bytes.size(); ++i) {
        bytes[offset++] = appearance[i * 4 + 0];   // component
        bytes[offset++] = appearance[i * 4 + 1];   // drawable
        bytes[offset++] = appearance[i * 4 + 2];   // texture
        bytes[offset++] = appearance[i * 4 + 3];   // palette
    }

    return StateValue{bytes};
}


/// Серверная симуляция НПЦ (ТЗ §2.9): каждый НПЦ идёт к своей точке.
/// Позиция одинаковая для всех клиентов, потому что считается только здесь.
struct NpcState {
    Vec3 target;
    float speed = 1.3f;
};

std::unordered_map<uint64_t, NpcState> npcStates;

void NpcSimulation(EntityRegistry& registry, uint32_t tick, double deltaSeconds) {
    constexpr float kArriveDistance = 1.0f;
    constexpr float kWalkRadius = 9.0f;

    for (const auto& entityPair : registry.Map()) {
        NetEntity& entity = const_cast<NetEntity&>(entityPair.second);

        if (entity.type != EntityType::Ped) continue;
        if (entity.authority != AuthorityMode::StaticFrozen) continue;

        NpcState& state = npcStates[entity.netId.id];

        if (state.target.x == 0.f && state.target.y == 0.f) {
            state.target = entity.position;
        }

        const float dx = state.target.x - entity.position.x;
        const float dy = state.target.y - entity.position.y;
        const float distance = std::sqrt(dx * dx + dy * dy);

        if (distance < kArriveDistance) {
            // новая точка рядом, чтобы НПЦ не стоял на месте
            const float angle = static_cast<float>(tick % 360) * 3.14159265f / 180.f;
            state.target = Vec3(entity.position.x + std::cos(angle) * kWalkRadius,
                                entity.position.y + std::sin(angle) * kWalkRadius,
                                entity.position.z);
            continue;
        }

        const float step = std::min(static_cast<float>(state.speed * deltaSeconds), distance);
        const float nx = entity.position.x + dx / distance * step;
        const float ny = entity.position.y + dy / distance * step;

        const float headingDegrees =
            std::atan2(dx, dy) * 180.f / 3.14159265f;   // 0 = север, по часовой

        registry.ApplyState(entity.netId.id, entity.netId.generation,
                            Vec3(nx, ny, entity.position.z), entity.rotation,
                            Vec3(), tick);

        const float halfAngle = headingDegrees * 3.14159265f / 360.f;
        registry.ApplyState(entity.netId.id, entity.netId.generation,
                            Vec3(nx, ny, entity.position.z),
                            Quat(0.f, 0.f, std::sin(halfAngle), std::cos(halfAngle)),
                            Vec3(), tick);
    }
}

void SpawnStubPopulation(EntityRegistry& registry, uint32_t tick) {
    struct Stub {
        EntityType type;
        uint32_t model;
        float x;
        float y;
        float z;
        float heading;
    };

    // Модели: sultan, police, a_m_y_skater_01 (проверенные joaat-хеши).
    // Z = 31.0 — уровень асфальта парковки; на 30.0 машины утопали в бетоне.
    const Stub stubs[] = {
        {EntityType::Ped, 3251894647u, 203.0f, -805.0f, 30.2f, 0.0f},
        {EntityType::Ped, 3251894647u, 212.0f, -808.0f, 30.2f, 120.0f},
        {EntityType::Ped, 3251894647u, 221.0f, -804.0f, 30.2f, 240.0f},
    };

    for (const Stub& stub : stubs) {
        registry.Create(stub.type, stub.model, Vec3(stub.x, stub.y, stub.z), stub.heading,
                        /*ownerClientId*/ 0, AuthorityMode::StaticFrozen, tick);
    }

    Log("Создано %zu заглушек мира", sizeof(stubs) / sizeof(stubs[0]));
}

}  // namespace

int main(int /*argc*/, char** /*argv*/) {
    const ServerConfig config = ServerConfig::Load("config/server_config.json");

    Log("Polygon RP server");
    Log("порт: %u, тик: %u Гц, снапшоты: %u Гц", config.network.port, config.sync.tickHz,
        config.sync.snapshotHz);

    // Аккаунты (ТЗ §3.5): пароли в SQLite, тикет = токен из лаунчера
    auto auth = std::make_shared<AuthService>();
    if (auth->AttachDatabase("accounts.db")) {
        Log("[auth] аккаунты: accounts.db");
    } else {
        Log("[auth] база аккаунтов недоступна — только dev-вход");
    }

    std::shared_ptr<ITicketValidator> validator =
        std::make_shared<AccountTicketValidator>(auth, config.auth.allowDevMode);
    ConnectionManager connections(validator, config.network.maxClients);

    // Персистентность персонажей (ТЗ §3.5): SQLite для dev
    std::shared_ptr<IPersistenceProvider> persistence;

#ifdef POLYGON_HAS_SQLITE
    auto sqliteStore = std::make_shared<SqlitePersistenceProvider>();
    if (sqliteStore->Open("characters.db")) {
        persistence = sqliteStore;
    } else {
        Log("[db] персонажи не сохраняются");
    }
#endif

    double uptimeSeconds = 0.0;   // сколько секунд работает сервер
    EntityRegistry registry;
    std::unordered_map<uint32_t, uint64_t> playerEntities;
    OwnershipManager ownership(config.ownership);
    InterestManager interest(InterestConfig{config.interest.enterRadius, config.interest.exitRadius,
                                            config.interest.maxKnownPerClient});
    SnapshotBuilder builder;

    uint32_t tick = 1;
    SpawnStubPopulation(registry, tick);

    HttpService http;
    GnsServer server;
    std::string error;

    NetCallbacks callbacks;
    callbacks.onConnected = [&](uint64_t connection) {
        if (connections.AddConnection(connection) == nullptr) {
            server.Close(connection, "сервер заполнен");
            return;
        }

        Log("подключение %llu", static_cast<unsigned long long>(connection));
    };

    callbacks.onDisconnected = [&](uint64_t connection, int reason) {
        ClientSession* session = connections.Find(connection);

        if (session != nullptr) {
            interest.Remove(session->clientId);

            // Освобождаем занятое место в машине
            const auto seatIt = g_seatOfPlayer.find(session->clientId);

            if (seatIt != g_seatOfPlayer.end()) {
                g_vehicleSeats.erase(session->vehicleEntityId * 8 + (seatIt->second + 1));
                g_seatOfPlayer.erase(seatIt);
            }

            // Убираем персонажа из мира: иначе у остальных остаётся его «труп»
            const auto entityIt = playerEntities.find(session->clientId);

            if (entityIt != playerEntities.end()) {
                const uint64_t entityId = entityIt->second;

                for (ClientSession* other : connections.All()) {
                    if (other->knownEntities.count(entityId) == 0) continue;

                    std::vector<uint8_t> destroyBuffer;
                    ByteWriter destroyWriter(destroyBuffer);
                    destroyWriter.U16(kEntityDestroy);
                    destroyWriter.U64(entityId);

                    server.Send(other->connection, destroyBuffer.data(), destroyBuffer.size(), true);
                    other->knownEntities.erase(entityId);
                }

                registry.Destroy(entityId);
                playerEntities.erase(entityIt);

                Log("персонаж %s удалён из мира (сущность %llu)", session->displayName.c_str(),
                    static_cast<unsigned long long>(entityId));
            }

            // Машины вышедшего водителя остаются в мире frozen (критерий приёмки)
            for (const auto& entityPair : registry.Map()) {
                NetEntity& vehicle = const_cast<NetEntity&>(entityPair.second);

                if (vehicle.type != EntityType::Vehicle) continue;
                if (vehicle.ownerClientId != session->clientId) continue;

                vehicle.ownerClientId = 0;
                vehicle.authority = AuthorityMode::StaticFrozen;

                BroadcastStateBagDelta(server, connections, vehicle.netId.id,
                                       StateKey::OwnerId, StateValue{static_cast<int32_t>(0)}, tick);

                Log("машина %llu заморожена после выхода водителя",
                    static_cast<unsigned long long>(vehicle.netId.id));
            }

            Log("отключение %llu (%s), причина %d", static_cast<unsigned long long>(connection),
                session->displayName.c_str(), reason);
        }

        connections.Remove(connection);
    };


    if (!server.Start(config.network.port, callbacks, error)) {
        Log("не удалось поднять сервер: %s", error.c_str());
        return 1;
    }

    Log("сервер слушает порт %u", server.Port());

    // HTTP для лаунчера: версии и раздача файлов обновления
    http.SetVersions("0.9.58", "0.9.58");
    // Регистрация и вход идут через лаунчер по HTTP (§5 bridge)
    http.SetApiHandler([auth](const std::string& path, const std::string& body) -> std::string {
        nlohmann::json answer;
        answer["ok"] = false;

        nlohmann::json request;
        try {
            request = nlohmann::json::parse(body.empty() ? "{}" : body);
        } catch (const std::exception&) {
            answer["error"] = "некорректный запрос";
            return answer.dump();
        }

        const std::string login = request.value("login", std::string{});
        const std::string password = request.value("password", std::string{});

        if (path == "/api/auth/register") {
            std::string error;
            const std::string token = auth->Register(login, password, error);

            if (token.empty()) {
                answer["error"] = error.empty() ? "регистрация не удалась" : error;
                return answer.dump();
            }

            answer["ok"] = true;
            answer["token"] = token;
            answer["login"] = login;
            return answer.dump();
        }

        if (path == "/api/auth/login") {
            std::string error;
            const std::string token = auth->Login(login, password, error);

            if (token.empty()) {
                answer["error"] = error.empty() ? "вход не удался" : error;
                return answer.dump();
            }

            answer["ok"] = true;
            answer["token"] = token;
            answer["login"] = login;
            return answer.dump();
        }

        if (path == "/api/auth/logout") {
            auth->Logout(request.value("token", std::string{}));
            answer["ok"] = true;
            return answer.dump();
        }

        answer["error"] = "неизвестный запрос";
        return answer.dump();
    });

    http.SetStatusProvider([&connections]() {
        std::ostringstream json;
        json << "{\"players\":" << connections.Count()
         << ",\"rejectedAuthority\":" << rejectedAuthority.load()
         << ",\"rejectedTeleports\":" << rejectedTeleports.load()
         << ",\"rejectedSpeed\":" << rejectedSpeed.load() << "}";
        return json.str();
    });
    if (http.Start(4567, "public")) Log("HTTP для лаунчера: порт 4567");
    else Log("HTTP не удалось поднять (порт 4567 занят?)");

    const double tickSeconds = 1.0 / static_cast<double>(config.sync.tickHz);
    const double snapshotSeconds = 1.0 / static_cast<double>(config.sync.snapshotHz);
    const double interestSeconds = 1.0 / static_cast<double>(config.sync.interestHz);

    double snapshotAccumulator = 0.0;
    double interestAccumulator = 0.0;

    std::vector<IncomingPacket> packets;
        auto previous = std::chrono::steady_clock::now();

    for (;;) {
        packets.clear();
        server.Poll(packets);

        for (const IncomingPacket& packet : packets) {
            if (packet.data.size() < 3) continue;

            ByteReader reader(packet.data.data(), packet.data.size());
            const uint16_t messageType = reader.U16();
            Log("[srv] пакет тип %u, %zu байт", messageType, packet.data.size());

            if (messageType == kHandshake) {
                // payload: длина тикета + тикет, длина имени + имя
                const uint16_t ticketLength = reader.U16();
                std::string ticket;
                for (uint16_t i = 0; i < ticketLength && !reader.Failed(); ++i) {
                    ticket.push_back(static_cast<char>(reader.U8()));
                }

                const uint16_t nameLength = reader.U16();
                std::string name;
                for (uint16_t i = 0; i < nameLength && !reader.Failed(); ++i) {
                    name.push_back(static_cast<char>(reader.U8()));
                }

                const AuthOutcome outcome = connections.Authenticate(packet.connection, ticket);
                Log("[srv] auth: ok=%d причина=%s", outcome.ok ? 1 : 0, outcome.reason.c_str());

                if (!outcome.ok) {
                    std::vector<uint8_t> response;
                    ByteWriter writer(response);
                    writer.U16(kHandshakeResult);
                    writer.U8(kAuthBadTicket);
                    writer.U64(0);
                    server.Send(packet.connection, response.data(), response.size(), true);

                    Log("отказ в подключении: %s", outcome.reason.c_str());
                    continue;
                }

                ClientSession* session = connections.Find(packet.connection);
                Log("[srv] сессия: %s", session != nullptr ? "найдена" : "НЕТ");
                if (session == nullptr) continue;

                session->displayName = name.empty() ? outcome.reason : name;
                session->state = SessionState::Spawned;

                // игрок как сущность ядра
                constexpr uint32_t kFreemodeModel = 1885233650u;   // mp_m_freemode_01

                // Позиция сессии может быть нулевой или мусорной — приводим к парковке
                {
                    const float px = session->position.x;
                    const float py = session->position.y;
                    const float pz = session->position.z;

                    const bool bad = !(px > -4000.f && px < 4000.f) ||
                                     !(py > -4000.f && py < 4000.f) ||
                                     !(pz > -5.f && pz < 900.f);

                    if (bad) {
                        session->position = Vec3(config.world.spawnX, config.world.spawnY,
                                                 config.world.spawnZ);
                        Log("[srv] позиция сессии была невалидной — ставлю парковку");
                    }
                }

                Log("[srv] registry.Create для игрока: позиция %.1f %.1f %.1f",
                    session->position.x, session->position.y, session->position.z);

                const EntityNetId netId = registry.Create(EntityType::PlayerPed, kFreemodeModel,
                                                          session->position, 0.f, session->clientId,
                                                          AuthorityMode::PlayerOwned, tick);

                Log("[srv] сущность игрока создана: %llu", static_cast<unsigned long long>(netId.id));
                // Если этот клиент уже был в мире (переподключение) — убираем
                // старую сущность, иначе у других остаётся дубль-«призрак»
                {
                    const auto previous = playerEntities.find(session->clientId);

                    if (previous != playerEntities.end() && previous->second != netId.id) {
                        const uint64_t staleId = previous->second;

                        for (ClientSession* other : connections.All()) {
                            if (other->knownEntities.count(staleId) == 0) continue;

                            std::vector<uint8_t> destroyBuffer;
                            ByteWriter destroyWriter(destroyBuffer);
                            destroyWriter.U16(kEntityDestroy);
                            destroyWriter.U64(staleId);

                            server.Send(other->connection, destroyBuffer.data(),
                                        destroyBuffer.size(), true);
                            other->knownEntities.erase(staleId);
                        }

                        registry.Destroy(staleId);
                        Log("убрана старая сущность %llu клиента %s",
                            static_cast<unsigned long long>(staleId),
                            session->displayName.c_str());
                    }
                }

                playerEntities[session->clientId] = netId.id;

                // Позиция для видимости — из реестра (session->position может
                // отставать при валидации, и тогда игрок не видит окружающих)
                const auto entityIt = playerEntities.find(session->clientId);

                if (entityIt != playerEntities.end()) {
                    const NetEntity* entity = registry.Find(entityIt->second);

                    if (entity != nullptr) {
                        interest.SetPosition(session->clientId, entity->position, session->dimension);
                        continue;
                    }
                }

                interest.SetPosition(session->clientId, session->position, session->dimension);


                // ответ клиенту: статус + id его сущности (чтобы не создавал дубль себя)
                {
                    std::vector<uint8_t> response;
                    ByteWriter writer(response);
                    writer.U16(kHandshakeResult);
                    writer.U8(kAuthOk);
                    writer.U64(netId.id);

                    // точка появления: все заходят на парковку у Легиона,
                    // а не туда, где сохранился сюжетный режим
                    // ТЗ §3.5: если персонаж уже есть в базе — заходим туда, где вышли
                    Vec3 spawnPoint(config.world.spawnX, config.world.spawnY, config.world.spawnZ);
                    float spawnHeading = config.world.spawnHeading;

                    if (persistence) {
                        std::optional<PlayerSession> saved;

#ifdef POLYGON_HAS_SQLITE
                        saved = sqliteStore->LoadByName(session->displayName);
                    Log("[srv] персонаж из базы: %s", saved.has_value() ? "есть" : "нет");
#endif

                        // Позиция из базы могла быть испорчена старым багом
                        // (коррекция в пустоту) — проверяем границы мира
                        const bool sanePosition =
                            saved.has_value() && saved->valid &&
                            std::abs(saved->position.x) < 4000.f &&
                            std::abs(saved->position.y) < 4000.f &&
                            saved->position.z > -5.f &&
                            saved->position.z < 900.f;

                        if (sanePosition) {
                            spawnPoint = saved->position;
                            spawnHeading = saved->heading;
                            g_dbClothes[session->clientId] = saved->clothes;

                            Log("персонаж %s из базы: %.1f %.1f %.1f, денег %lld",
                                saved->displayName.c_str(), spawnPoint.x, spawnPoint.y, spawnPoint.z,
                                static_cast<long long>(saved->cash + saved->bank));
                        } else if (saved.has_value() && saved->valid) {
                            Log("персонаж %s: сохранённая позиция вне мира (%.1f %.1f %.1f) — спавн на парковке",
                                session->displayName.c_str(), saved->position.x, saved->position.y,
                                saved->position.z);
                        } else {
                            Log("персонаж %s новый — спавн на парковке", session->displayName.c_str());

                            // Новый персонаж создаётся с пресетом внешности:
                            // наблюдатели сразу видят его одетым, а не дефолтным
                            session->appearance = DefaultAppearance();
                            Log("новый персонаж %s одет по пресету (%zu байт)",
                                session->displayName.c_str(), session->appearance.size());
                        }
                    }

                    writer.Float(spawnPoint.x);
                    writer.Float(spawnPoint.y);
                    writer.Float(spawnPoint.z);
                    writer.Float(spawnHeading);

                    // Сервер обязан знать, откуда игрок начал: иначе первый же
                    // пакет состояния выглядит как телепорт из нуля координат
                    session->position = spawnPoint;

                    // Сущность была создана в (0,0,0) — переносим её в реальную
                    // точку спавна, иначе сервер считает игрока в центре карты
                    // и не показывает его другим
                    {
                        NetEntity* ownEntity = registry.Find(netId.id);

                        if (ownEntity != nullptr) {
                            const float halfAngle = spawnHeading * 3.14159265f / 360.f;

                            registry.ApplyState(netId.id, netId.generation, spawnPoint,
                                                Quat(0.f, 0.f, std::sin(halfAngle),
                                                     std::cos(halfAngle)),
                                                Vec3(), tick);

                            Log("переносим сущность %llu в точку спавна %.1f %.1f %.1f",
                                static_cast<unsigned long long>(netId.id), spawnPoint.x,
                                spawnPoint.y, spawnPoint.z);
                        }
                    }

                    Log("[srv] точка спавна: %.1f %.1f %.1f", spawnPoint.x, spawnPoint.y, spawnPoint.z);

                    // §3.2 NameTag: имя персонажа сразу всем, не ждём RPC
                    {
                        StateBytes nameBytes{};
                        const size_t nameLength =
                            std::min(session->displayName.size(), nameBytes.size());
                        std::copy_n(session->displayName.begin(), nameLength, nameBytes.begin());

                        BroadcastStateBagDelta(server, connections, netId.id, StateKey::NameTag,
                                               StateValue{nameBytes}, tick);

                        Log("имя для других: %s", session->displayName.c_str());
                    }

                    // §3.2 CLOTHES_HASH: одежда из базы видна сразу
                    {
                        const auto clothesIt = g_dbClothes.find(session->clientId);

                        if (clothesIt != g_dbClothes.end() && !clothesIt->second.empty()) {
                            StateBytes clothesBytes{};
                            const size_t clothesLength =
                                std::min(clothesIt->second.size(), clothesBytes.size());
                            std::copy_n(clothesIt->second.begin(), clothesLength,
                                        clothesBytes.begin());

                            BroadcastStateBagDelta(server, connections, netId.id,
                                                   StateKey::ClothesHash,
                                                   StateValue{clothesBytes}, tick);

                            Log("одежда для других: %zu деталей (%s)",
                                clothesIt->second.size() / 3, session->displayName.c_str());
                        }
                    }

                    session->heading = spawnHeading;
                    session->lastMoveSeconds = uptimeSeconds;
                    session->spawnSeconds = uptimeSeconds;

                    server.Send(packet.connection, response.data(), response.size(), true);
                }

                // §3.2: имя и одежда раздаются дельтами StateBag

                {
                    // имя строкой: тип 6 в StateValue — отдельный маленький пакет
                    std::vector<uint8_t> nameOut;
                    ByteWriter nameWriter(nameOut);
                    nameWriter.U16(kStateBag);
                    nameWriter.U16(1);
                    nameWriter.U64(netId.id);
                    nameWriter.U16(static_cast<uint16_t>(StateKey::NameTag));
                    nameWriter.U8(6);
                    nameWriter.U8(static_cast<uint8_t>(session->displayName.size()));
                    for (const char ch : session->displayName) {
                        nameWriter.U8(static_cast<uint8_t>(ch));
                    }

                    for (ClientSession* other : connections.All()) {
                        if (other->state != SessionState::Spawned) continue;
                        server.Send(other->connection, nameOut.data(), nameOut.size(), true);
                    }
                }

                if (!session->appearance.empty()) {
                    BroadcastStateBagDelta(server, connections, netId.id, StateKey::ClothesHash,
                                           PackClothes(session->appearance), tick);
                }

                // новому игроку — состояние уже присутствующих
                for (const ClientSession* other : connections.All()) {
                    if (other->state != SessionState::Spawned) continue;

                    const auto otherEntity = playerEntities.find(other->clientId);
                    if (otherEntity == playerEntities.end()) continue;

                    std::vector<uint8_t> nameOut;
                    ByteWriter nameWriter(nameOut);
                    nameWriter.U16(kStateBag);
                    nameWriter.U16(1);
                    nameWriter.U64(otherEntity->second);
                    nameWriter.U16(static_cast<uint16_t>(StateKey::NameTag));
                    nameWriter.U8(6);
                    nameWriter.U8(static_cast<uint8_t>(other->displayName.size()));
                    for (const char ch : other->displayName) {
                        nameWriter.U8(static_cast<uint8_t>(ch));
                    }
                    server.Send(session->connection, nameOut.data(), nameOut.size(), true);

                    if (!other->appearance.empty()) {
                        SendStateBagDelta(server, session->connection, otherEntity->second,
                                          StateKey::ClothesHash, PackClothes(other->appearance), tick);
                    }
                }

                session->spawnSeconds = uptimeSeconds;

                Log("игрок %s вошёл (clientId %u, сущность %llu)", session->displayName.c_str(),
                    session->clientId, static_cast<unsigned long long>(netId.id));

                continue;
            }

            if (messageType == kRpc) {
                ClientSession* session = connections.Find(packet.connection);
                if (session == nullptr || session->state != SessionState::Spawned) continue;

                // BAN-3: клиент не пишет state bag напрямую, только RPC
                const uint16_t rpcId = reader.U16();
                if (rpcId == kRpcDeath) {
                    // Игрок умер: сервер решает, когда возродить
                    if (session->deathSeconds <= 0.0) {
                        session->deathSeconds = uptimeSeconds;
                        Log("смерть: %s", session->displayName.c_str());
                    }
                    continue;
                }
                if (rpcId == kRpcReportDamage) {
                    const uint64_t vehicleId = reader.U64();
                    const float bodyHealth = reader.Float();
                    const float engineHealth = reader.Float();

                    if (reader.Failed()) continue;

                    NetEntity* vehicle = registry.Find(vehicleId);
                    if (vehicle == nullptr || vehicle->type != EntityType::Vehicle) continue;

                    // простая валидация: урон только от владельца
                    if (vehicle->ownerClientId != 0 && vehicle->ownerClientId != session->clientId) {
                        continue;
                    }

                    BroadcastStateBagDelta(server, connections, vehicleId, StateKey::BodyDamage,
                                           StateValue{bodyHealth}, tick);
                    BroadcastStateBagDelta(server, connections, vehicleId, StateKey::EngineHealth,
                                           StateValue{engineHealth}, tick);
                    continue;
                }

                if (rpcId == kRpcRequestSpawnVehicle) {
                    // ТЗ §1.4 spawn_request: создаёт только сервер, с лимитом
                    const uint32_t modelHash = reader.U32();
                    if (reader.Failed()) continue;

                    if (!session->spawnLimiter.Consume()) {
                        Log("спавн %s: превышен лимит", session->displayName.c_str());
                        continue;
                    }

                    // точка перед игроком по его направлению
                    const float headingRadians = session->heading * 3.14159265f / 180.f;
                    const float offset = 3.5f;

                    // Z ниже на 0.5 м: машина должна сесть колёсами на асфальт,
                    // а не появиться в воздухе
                    const Vec3 spawnPoint(session->position.x - std::sin(headingRadians) * offset,
                                          session->position.y + std::cos(headingRadians) * offset,
                                          session->position.z - 0.5f);

                    const EntityNetId vehicleNetId =
                        registry.Create(EntityType::Vehicle, modelHash, spawnPoint,
                                        session->heading, 0, AuthorityMode::ServerOwned, tick);

                    Log("спавн: машина %llu по запросу %s",
                        static_cast<unsigned long long>(vehicleNetId.id),
                        session->displayName.c_str());

                    continue;
                }

                if (rpcId != kRpcSetAppearance) continue;

                const uint8_t count = reader.U8();
                session->appearance.clear();

                for (uint8_t i = 0; i < count && !reader.Failed(); ++i) {
                    for (int field = 0; field < 4; ++field) {
                        session->appearance.push_back(reader.U8());
                    }
                }

                if (reader.Failed()) continue;

                const auto entityIt = playerEntities.find(session->clientId);
                if (entityIt == playerEntities.end()) continue;

                BroadcastStateBagDelta(server, connections, entityIt->second, StateKey::ClothesHash,
                                       PackClothes(session->appearance), tick);

                Log("внешний вид %s: %u компонентов", session->displayName.c_str(), count);
                continue;
            }

            if (messageType == kVehicleState) {
                // Владелец-водитель присылает состояние машины (ТЗ §6, ownership)
                ClientSession* session = connections.Find(packet.connection);
                if (session == nullptr || session->state != SessionState::Spawned) continue;

                const uint64_t vehicleId = reader.U64();

                const int32_t rawVX = reader.I32();
                const int32_t rawVY = reader.I32();
                const int32_t rawVZ = reader.I32();
                const int16_t rawHeading = reader.I16();
                const int16_t rawVelX = reader.I16();
                const int16_t rawVelY = reader.I16();
                const int16_t rawVelZ = reader.I16();

                if (reader.Failed()) continue;

                NetEntity* vehicle = registry.Find(vehicleId);
                if (vehicle == nullptr || vehicle->type != EntityType::Vehicle) continue;

                // Владение переходит к тому, кто реально сидит в машине:
                // прежний владелец мог выйти, и его VehicleId уже не совпадает
                bool ownerInside = false;

                if (vehicle->ownerClientId != 0) {
                    for (ClientSession* other : connections.All()) {
                        if (other->clientId != vehicle->ownerClientId) continue;
                        if (other->vehicleEntityId == vehicleId) ownerInside = true;
                        break;
                    }
                }

                if (vehicle->ownerClientId != 0 && !ownerInside) {
                    Log("машина %llu: владелец сменён (%u → %u)",
                        static_cast<unsigned long long>(vehicleId), vehicle->ownerClientId,
                        session->clientId);
                    vehicle->ownerClientId = 0;
                }

                // первый, кто сел, становится владельцем; чужую машину не отбираем
                if (vehicle->ownerClientId == 0) {
                    vehicle->ownerClientId = session->clientId;
                    vehicle->authority = AuthorityMode::PlayerOwned;
                    vehicle->lastOwnerUpdateTick = tick;

                    BroadcastStateBagDelta(server, connections, vehicleId, StateKey::OwnerId,
                                           StateValue{static_cast<int32_t>(session->clientId)}, tick);

                    Log("машина %llu: владелец %s", static_cast<unsigned long long>(vehicleId),
                        session->displayName.c_str());
                }

                if (vehicle->ownerClientId != session->clientId) continue;

                const float headingDegrees = static_cast<float>(rawHeading) / 100.f;
                const float halfAngle = headingDegrees * 3.14159265f / 360.f;

                registry.ApplyState(vehicleId, vehicle->netId.generation,
                                    Vec3(static_cast<float>(rawVX) / 2000.f,
                                         static_cast<float>(rawVY) / 2000.f,
                                         static_cast<float>(rawVZ) / 2000.f),
                                    Quat(0.f, 0.f, std::sin(halfAngle), std::cos(halfAngle)),
                                    Vec3(static_cast<float>(rawVelX) / 100.f,
                                         static_cast<float>(rawVelY) / 100.f,
                                         static_cast<float>(rawVelZ) / 100.f),
                                    tick);

                vehicle->lastOwnerUpdateTick = tick;
                continue;
            }

            if (messageType == kHeartbeat) {
                // Отвечаем тем же пакетом: клиент считает RTT
                std::vector<uint8_t> echo;
                ByteWriter echoWriter(echo);
                echoWriter.U16(kHeartbeat);
                echoWriter.U32(reader.U32());

                server.Send(packet.connection, echo.data(), echo.size(), false);
                continue;
            }

            if (messageType == kClientState) {
                ClientSession* session = connections.Find(packet.connection);
                if (session == nullptr || session->state != SessionState::Spawned) continue;

                ClientStateMessage state;
                state.clientTick = reader.U32();

                // Читаем ПОСЛЕДОВАТЕЛЬНО: порядок вычисления аргументов в C++
                // не определён, и MSVC читает справа налево — координаты путались.
                const int32_t rawX = reader.I32();
                const int32_t rawY = reader.I32();
                const int32_t rawZ = reader.I32();

                const int16_t rawRotX = reader.I16();
                const int16_t rawRotY = reader.I16();
                const int16_t rawRotZ = reader.I16();

                state.position = Vec3(static_cast<float>(rawX) / 2000.f,
                                      static_cast<float>(rawY) / 2000.f,
                                      static_cast<float>(rawZ) / 2000.f);

                // В третьем поле приходит heading в градусах (см. QuantizeAngle)
                const float headingDegrees = static_cast<float>(rawRotZ) / 100.f;
                // кватернион поворота вокруг вертикали
                const float halfAngle = headingDegrees * 3.14159265f / 360.f;
                state.rotation = Quat(0.f, 0.f, std::sin(halfAngle), std::cos(halfAngle));

                // VELOCITY и MOVE_SPEED по ТЗ §3.2: без них интерполяция и
                // анимация чужих педов угадываются
                const int16_t rawVelX = reader.I16();
                const int16_t rawVelY = reader.I16();
                const int16_t rawVelZ = reader.I16();

                state.velocity = Vec3(static_cast<float>(rawVelX) / 100.f,
                                      static_cast<float>(rawVelY) / 100.f,
                                      static_cast<float>(rawVelZ) / 100.f);

                const uint16_t moveSpeed = reader.U16();
                const uint8_t motionFlags = reader.U8();
                const uint8_t inputFlags = reader.U8();
                const uint64_t clientVehicleId = reader.U64();

                if (reader.Failed()) continue;

                session->moveSpeed = moveSpeed;
                session->motionFlags = motionFlags;

                // §3.2: состояние движения рассылаем СРАЗУ при изменении.
                // Раньше уходило раз в секунду — наблюдатель секунду видел
                // педа пешком, тот врезался в машину и «вылетал» из неё.
                {
                    const auto playerEntity = playerEntities.find(session->clientId);

                    if (playerEntity != playerEntities.end()) {
                        if (static_cast<int>(motionFlags) != session->lastSentMotion) {
                            session->lastSentMotion = static_cast<int>(motionFlags);
                            BroadcastStateBagDelta(server, connections, playerEntity->second,
                                                   StateKey::AnimationState,
                                                   StateValue{static_cast<int32_t>(motionFlags)}, tick);
                        }

                        if (static_cast<int>(moveSpeed) != session->lastSentMoveSpeed) {
                            session->lastSentMoveSpeed = static_cast<int>(moveSpeed);
                            BroadcastStateBagDelta(server, connections, playerEntity->second,
                                                   StateKey::MoveSpeed,
                                                   StateValue{static_cast<float>(moveSpeed) / 100.f}, tick);
                        }
                    }
                }
                session->inputFlags = inputFlags;

                if (clientVehicleId != session->vehicleEntityId) {
                    // Освобождаем прежнее место
                    const auto previousSeat = g_seatOfPlayer.find(session->clientId);

                    if (previousSeat != g_seatOfPlayer.end() && session->vehicleEntityId != 0) {
                        g_vehicleSeats.erase(session->vehicleEntityId * 8 + previousSeat->second);
                        g_seatOfPlayer.erase(previousSeat);
                    }

                    session->vehicleEntityId = clientVehicleId;

                    // Назначаем свободное место: сначала водительское (-1),
                    // затем пассажирские 0..3
                    if (clientVehicleId != 0) {
                        int seat = -100;

                        for (const int candidate : {-1, 0, 1, 2, 3}) {
                            const uint64_t key = clientVehicleId * 8 + (candidate + 1);
                            if (g_vehicleSeats.find(key) == g_vehicleSeats.end()) {
                                seat = candidate;
                                g_vehicleSeats[key] = session->clientId;
                                g_seatOfPlayer[session->clientId] = candidate;
                                break;
                            }
                        }

                        if (seat != -100) {
                            Log("машина %llu: %s занял место %d",
                                static_cast<unsigned long long>(clientVehicleId),
                                session->displayName.c_str(), seat);

                            const auto playerEntity = playerEntities.find(session->clientId);

                            if (playerEntity != playerEntities.end()) {
                                BroadcastStateBagDelta(server, connections, playerEntity->second,
                                                       StateKey::SeatIndex,
                                                       StateValue{static_cast<int32_t>(seat)}, tick);
                            }
                        } else {
                            Log("машина %llu: мест нет для %s",
                                static_cast<unsigned long long>(clientVehicleId),
                                session->displayName.c_str());
                        }
                    }

                    const auto playerEntity = playerEntities.find(session->clientId);
                    if (playerEntity != playerEntities.end()) {
                        BroadcastStateBagDelta(server, connections, playerEntity->second,
                                               StateKey::VehicleId,
                                               StateValue{static_cast<int32_t>(clientVehicleId)}, tick);
                    }
                }
                session->lastStateSeconds = uptimeSeconds;

                // --- Валидация движения (гибрид C из ответа на вопрос 10) ---
                const float dt = std::max(0.016f, static_cast<float>(uptimeSeconds - session->lastMoveSeconds));
                session->lastMoveSeconds = uptimeSeconds;

                Vec3 moveDelta(state.position.x - session->position.x,
                               state.position.y - session->position.y,
                               state.position.z - session->position.z);

                const float moved = std::sqrt(moveDelta.x * moveDelta.x +
                                              moveDelta.y * moveDelta.y +
                                              moveDelta.z * moveDelta.z);

                // VAL-4: телепорт — жёстко отбиваем.
                // Исключение: первые 10 секунд после входа — это спавн клиента
                // (spawn_queue ставит игрока на точку), а не читерский прыжок.
                const bool spawnGrace = (uptimeSeconds - session->spawnSeconds) < 10.0;

                if (moved > kTeleportDistance && !spawnGrace) {
                    ++rejectedAuthority;
                    rejectedTeleports++;

                    Log("валидация: телепорт %.0f м у %s — отбит", moved, session->displayName.c_str());

                    std::vector<uint8_t> correction;
                    ByteWriter correctWriter(correction);
                    correctWriter.U16(kCorrection);
                    correctWriter.Float(session->position.x);
                    correctWriter.Float(session->position.y);
                    correctWriter.Float(session->position.z);

                    server.Send(packet.connection, correction.data(), correction.size(), true);
                    continue;
                }

                // VAL-3: спидхак — мягкая коррекция (тянем к допустимому)
                const float allowed = kMaxPedSpeed * dt + kMoveTolerance;
                Vec3 validated = state.position;

                if (moved > allowed && moved > 0.001f && !spawnGrace) {
                    ++rejectedAuthority;
                    rejectedSpeed++;

                    const float scale = allowed / moved;
                    validated = Vec3(session->position.x + moveDelta.x * scale,
                                     session->position.y + moveDelta.y * scale,
                                     session->position.z + moveDelta.z * scale);
                }

                connections.UpdatePosition(packet.connection, validated, state.velocity, 0.f, tick);

                if (!(validated.x == state.position.x && validated.y == state.position.y &&
                      validated.z == state.position.z)) {
                    std::vector<uint8_t> correction;
                    ByteWriter correctWriter(correction);
                    correctWriter.U16(kCorrection);
                    correctWriter.Float(validated.x);
                    correctWriter.Float(validated.y);
                    correctWriter.Float(validated.z);

                    server.Send(packet.connection, correction.data(), correction.size(), true);
                }

                state.position = validated;

                const auto entityIt = playerEntities.find(session->clientId);
                if (entityIt != playerEntities.end()) {
                    registry.ApplyState(entityIt->second, registry.GenerationOf(entityIt->second),
                                        state.position, state.rotation, state.velocity, tick);
                }

                continue;
            }
        }

        static double infoAccumulator = 0.0;

        const auto now = std::chrono::steady_clock::now();
        const double deltaSeconds = std::chrono::duration<double>(now - previous).count();
        uptimeSeconds += deltaSeconds;
        previous = now;

        // НПЦ двигаются здесь, поэтому у всех клиентов одинаково
        NpcSimulation(registry, tick, deltaSeconds);

        snapshotAccumulator += deltaSeconds;
        interestAccumulator += deltaSeconds;

        // видимость пересчитываем реже, чем тик
        if (interestAccumulator >= interestSeconds) {
            interestAccumulator = 0.0;

            for (ClientSession* session : connections.All()) {
                if (session->state != SessionState::Spawned) continue;
                // Берём позицию из реестра: session->position может отставать
                // (спавн, валидация), из-за чего один видит другого, а второй нет
                const auto entityIt = playerEntities.find(session->clientId);
                if (entityIt == playerEntities.end()) continue;

                const NetEntity* entity = registry.Find(entityIt->second);
                if (entity == nullptr) continue;

                interest.SetPosition(session->clientId, entity->position, session->dimension);
            }

            interest.Update(registry.Map());
        }

        // снапшоты
        if (snapshotAccumulator >= snapshotSeconds) {
            snapshotAccumulator = 0.0;

            Snapshot snapshot;
            for (ClientSession* session : connections.All()) {
                if (session->state != SessionState::Spawned) continue;

                snapshot.entities.clear();

                // известные сущности клиента собираем из interest
                std::unordered_set<uint64_t> known;
                for (const auto& entityPair : registry.Map()) {
                    if (interest.Knows(session->clientId, entityPair.first)) {
                        known.insert(entityPair.first);
                    }
                }

                // BAN-2: сначала EntityCreate на всё новое, потом снапшоты
                for (const auto& entityPair : registry.Map()) {
                    if (!interest.Knows(session->clientId, entityPair.first)) continue;
                    if (session->knownEntities.count(entityPair.first) != 0) continue;

                    const NetEntity& entity = entityPair.second;

                    std::vector<uint8_t> createBuffer;
                    ByteWriter createWriter(createBuffer);
                    createWriter.U16(kEntityCreate);
                    createWriter.U64(entity.netId.id);
                    createWriter.U8(static_cast<uint8_t>(entity.type));
                    createWriter.U32(entity.modelHash);
                    createWriter.Float(entity.position.x);
                    createWriter.Float(entity.position.y);
                    createWriter.Float(entity.position.z);
                    createWriter.Float(entity.heading);

                    // Full Sync внешности (§3.2): одежда идёт сразу в пакете
                    // создания, чтобы наблюдатель применил её до синхронизации
                    // позиции и не получил «дефолтного» педа
                    {
                        std::vector<uint8_t> appearanceBlob;

                        if (entity.type == EntityType::PlayerPed) {
                            for (ClientSession* other : connections.All()) {
                                const auto playerEntity = playerEntities.find(other->clientId);

                                if (playerEntity != playerEntities.end() &&
                                    playerEntity->second == entity.netId.id) {
                                    appearanceBlob = other->appearance;
                                    break;
                                }
                            }
                        }

                        const size_t count = std::min<size_t>(appearanceBlob.size(), 60);
                        createWriter.U8(static_cast<uint8_t>(count));

                        for (size_t i = 0; i < count; ++i) {
                            createWriter.U8(appearanceBlob[i]);
                        }
                    }

                    server.Send(session->connection, createBuffer.data(), createBuffer.size(), true);
                    session->knownEntities.insert(entityPair.first);
                }

                // Scope events: сущность вышла из радиуса — шлём EntityDestroy,
                // чтобы клиент не держал её у себя
                for (auto knownIt = session->knownEntities.begin();
                     knownIt != session->knownEntities.end();) {
                    if (interest.Knows(session->clientId, *knownIt)) {
                        ++knownIt;
                        continue;
                    }

                    std::vector<uint8_t> destroyBuffer;
                    ByteWriter destroyWriter(destroyBuffer);
                    destroyWriter.U16(kEntityDestroy);
                    destroyWriter.U64(*knownIt);

                    server.Send(session->connection, destroyBuffer.data(), destroyBuffer.size(), true);
                    session->lastSentState.erase(*knownIt);
                    session->lastSentSeconds.erase(*knownIt);
                    knownIt = session->knownEntities.erase(knownIt);
                }

                builder.Build(registry, known, session->position, tick, snapshot);

                // Дельта-сжатие: шлём только изменившиеся сущности
                snapshot.entities.erase(
                    std::remove_if(snapshot.entities.begin(), snapshot.entities.end(),
                                   [session, uptimeSeconds](const EntitySnapshot& entity) {
                                       const uint64_t hash =
                                           (static_cast<uint64_t>(entity.netId.id) * 1000003u) ^
                                           (static_cast<uint64_t>(static_cast<uint32_t>(entity.position.x)) << 40) ^
                                           (static_cast<uint64_t>(static_cast<uint32_t>(entity.position.y)) << 20) ^
                                           static_cast<uint64_t>(static_cast<uint32_t>(entity.position.z)) ^
                                           (static_cast<uint64_t>(static_cast<uint16_t>(entity.rotation.yaw)) << 48) ^
                                           static_cast<uint64_t>(entity.healthPct);

                                       const auto it = session->lastSentState.find(entity.netId.id);

                                       // Интерполяции нужны регулярные сэмплы: даже
                                       // неизменившуюся сущность шлём не реже 60 мс,
                                       // иначе движение дёргается
                                       const auto timeIt = session->lastSentSeconds.find(entity.netId.id);
                                       const bool stale = timeIt == session->lastSentSeconds.end() ||
                                                          (uptimeSeconds - timeIt->second) > 0.06;

                                       if (it != session->lastSentState.end() && it->second == hash && !stale) {
                                           return true;   // не изменилось и недавно слали
                                       }

                                       session->lastSentState[entity.netId.id] = hash;
                                       session->lastSentSeconds[entity.netId.id] = uptimeSeconds;
                                       return false;
                                   }),
                    snapshot.entities.end());

                if (snapshot.entities.empty()) {
                    // нечего отправлять — экономим пакет
                    continue;
                }

                std::vector<uint8_t> buffer;
                ByteWriter writer(buffer);
                writer.U16(kSnapshot);
                EncodeSnapshot(snapshot, buffer);

                server.Send(session->connection, buffer.data(), buffer.size(), false);
            }
        }

        // Время суток: стартуем от конфига и идём вперёд.
        // Одна игровая минута = kSecondsPerGameMinute реальных секунд.
        const int startMinutes = config.world.hour * 60 + config.world.minute;
        const int elapsedMinutes = static_cast<int>(uptimeSeconds / kSecondsPerGameMinute);
        const int totalMinutes = (startMinutes + elapsedMinutes) % 1440;
        const int worldHour = totalMinutes / 60;
        const int worldMinute = totalMinutes % 60;

        // раз в секунду: состояние движения игроков дельтами StateBag (§3.2)
        for (ClientSession* session : connections.All()) {
            if (session->state != SessionState::Spawned) continue;

            const auto entityIt = playerEntities.find(session->clientId);
            if (entityIt == playerEntities.end()) continue;

            BroadcastStateBagDelta(server, connections, entityIt->second, StateKey::MoveSpeed,
                                   StateValue{static_cast<float>(session->moveSpeed) / 100.f}, tick);
            BroadcastStateBagDelta(server, connections, entityIt->second, StateKey::AnimationState,
                                   StateValue{static_cast<int32_t>(session->motionFlags)}, tick);

            // §3.2 CLOTHES_HASH: внешность повторяем раз в секунду, чтобы её
            // получали и те, кто подключился позже (иначе все видят дефолт)
            // Если клиент ещё не прислал одежду — шлём проверенный пресет,
            // чтобы наблюдатель не видел дефолтного лысого педа
            {
                const std::vector<uint8_t>& appearance = session->appearance.empty()
                    ? DefaultAppearance()
                    : session->appearance;

                BroadcastStateBagDelta(server, connections, entityIt->second, StateKey::ClothesHash,
                                       PackClothes(appearance), tick);
            }
        }
        // раз в 10 секунд сохраняем персонажей (ТЗ §3.5)
        static double saveAccumulator = 0.0;
        saveAccumulator += deltaSeconds;

        if (saveAccumulator >= 10.0 && persistence) {
            saveAccumulator = 0.0;

            for (ClientSession* session : connections.All()) {
                if (session->state != SessionState::Spawned) continue;

                PlayerSession data;
                data.displayName = session->displayName;
                data.position = session->position;
                data.heading = session->heading;
                data.clothes = session->appearance;
                data.valid = true;

                persistence->SavePlayerSession(session->clientId, data);
            }
        }

        // Таймаут: если состояние не приходит 10 секунд — убираем персонажа из мира,
        // чтобы у остальных не висел «зависший» игрок
        {
            static double timeoutAccumulator = 0.0;
            timeoutAccumulator += deltaSeconds;

            if (timeoutAccumulator >= 1.0) {
                timeoutAccumulator = 0.0;

                for (ClientSession* session : connections.All()) {
                    if (session->state != SessionState::Spawned) continue;
                    if (session->lastStateSeconds <= 0.0) continue;
                    if (uptimeSeconds - session->lastStateSeconds < 10.0) continue;

                    const auto entityIt = playerEntities.find(session->clientId);
                    if (entityIt == playerEntities.end()) continue;

                    const uint64_t entityId = entityIt->second;

                    for (ClientSession* other : connections.All()) {
                        if (other->knownEntities.count(entityId) == 0) continue;

                        std::vector<uint8_t> destroyBuffer;
                        ByteWriter destroyWriter(destroyBuffer);
                        destroyWriter.U16(kEntityDestroy);
                        destroyWriter.U64(entityId);

                        server.Send(other->connection, destroyBuffer.data(), destroyBuffer.size(), true);
                        other->knownEntities.erase(entityId);
                        other->lastSentState.erase(entityId);
                    }

                    registry.Destroy(entityId);
                    playerEntities.erase(entityIt);

                    Log("таймаут: персонаж %s убран из мира", session->displayName.c_str());
                }
            }
        }

        // раз в секунду сообщаем клиентам онлайн и время суток (для HUD)
        infoAccumulator += deltaSeconds;
        if (infoAccumulator >= 1.0) {
            infoAccumulator = 0.0;

            std::vector<uint8_t> infoBuffer;
            ByteWriter infoWriter(infoBuffer);
            infoWriter.U16(kServerInfo);
            infoWriter.U16(static_cast<uint16_t>(connections.Count()));

            // единое время суток для всех: клиенты выставляют его себе
            infoWriter.U8(static_cast<uint8_t>(worldHour));
            infoWriter.U8(static_cast<uint8_t>(worldMinute));

            for (ClientSession* session : connections.All()) {
                if (session->state != SessionState::Spawned) continue;
                server.Send(session->connection, infoBuffer.data(), infoBuffer.size(), false);
            }
        }

        ++tick;

        const auto frameEnd = std::chrono::steady_clock::now();
        const double spent = std::chrono::duration<double>(frameEnd - now).count();
        const double sleepFor = tickSeconds - spent;

        if (sleepFor > 0.0) {
            std::this_thread::sleep_for(std::chrono::duration<double>(sleepFor));
        }
    }
}
