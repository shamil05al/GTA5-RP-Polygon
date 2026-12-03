// Polygon Client — клиентский ASI-мод для GTA V.
//
// Фаза 2: подключение к нашему серверу, подавление одиночного режима,
// приём снапшотов и создание сущностей, отправка своей позиции.
//
#include <windows.h>

#include <chrono>
#include <cstdint>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <exception>
#include <unordered_map>
#include <fstream>
#include <string>
#include <vector>

#include "main.h"
#include "natives.h"
#include "types.h"

#include "codec.h"
#include "gns_client.h"
#include "entity_map.h"
#include "hardening/pause_controller.h"
#include "hardening/population_suppressor.h"
#include "hardening/death_interceptor.h"
#include "ui/debug_overlay.h"
#include "world/spawn_queue.h"
#include "shv_bridge.h"

namespace {

static void WAIT(DWORD milliseconds) { scriptWait(milliseconds); }


constexpr uint16_t kHandshake = 1;
/// Версия клиента: уходит на сервер, чтобы в логе было видно,
/// какая сборка реально запущена на каждом ПК
constexpr const char* kClientVersion = "0.9.54";
constexpr uint16_t kHandshakeResult = 2;
constexpr uint16_t kSnapshot = 32;
constexpr uint16_t kClientState = 33;
constexpr uint16_t kServerInfo = 37;
constexpr uint16_t kEntityCreate = 3;
constexpr uint16_t kEntityDestroy = 4;
constexpr uint16_t kCorrection = 35;
constexpr uint16_t kVehicleState = 41;
constexpr uint16_t kHeartbeat = 36;
constexpr uint16_t kRespawn = 42;
constexpr uint16_t kRpcDeath = 4;
constexpr uint16_t kStateBag = 40;
constexpr uint16_t kRpc = 9;
constexpr uint16_t kRpcSetAppearance = 1;
constexpr uint16_t kRpcRequestSpawnVehicle = 2;
constexpr uint16_t kRpcReportDamage = 3;

constexpr double kStateInterval = 0.033;  // 30 Гц: меньше задержка у других

polygon::GnsClient g_client;
polygon::EntityMap g_entities;

float g_lastAppearanceSeconds = 0.f;

/// Точка появления из рукопожатия — нужна для респавна без ожидания сервера
gmp::Vec3 g_spawnPoint{205.f, -800.f, 30.5f};
float g_spawnHeading = 0.f;

bool g_authenticated = false;
bool g_worldSuppressed = false;
double g_nextState = 0.0;
uint32_t g_tick = 0;

std::string g_serverHost = "127.0.0.1";
uint16_t g_serverPort = 4499;
polygon::PauseController g_pauseController;
polygon::DeathInterceptor g_deathInterceptor;
polygon::PopulationSuppressor g_suppressor;
polygon::SpawnQueue g_spawnQueue;
polygon::DebugOverlay g_overlay;
std::string g_playerName = "Player";
std::string g_ticket;          ///< токен аккаунта из лаунчера
Vector3 g_spawn{};
bool g_hasSpawn = false;
float g_spawnApplyUntil = 0.f;
std::unordered_map<uint64_t, std::string> g_playerNames;

/// CLOTHES_HASH по ТЗ §3.2: 4 байта на компонент (id, drawable, texture, palette).
std::unordered_map<uint64_t, std::vector<uint8_t>> g_appearances;
bool g_appearanceSent = false;

/// MOVE_SPEED и ANIMATION_STATE из state bags (§3.2)
std::unordered_map<uint64_t, float> g_entitySpeeds;
std::unordered_map<uint64_t, uint8_t> g_entityMotion;
int g_onlinePlayers = -1;
uint64_t g_myVehicleNetId = 0;   ///< в какой машине сижу (для наблюдателей)
int g_rttMs = -1;                 ///< последний измеренный RTT
double g_lastHeartbeatSent = 0.0;
int g_worldHour = -1;
int g_worldMinute = 0;
bool g_hasWorldTime = false;      // -1 = ещё не знаем
bool g_serverAlive = false;
bool g_autoTeleport = false;

std::chrono::steady_clock::time_point g_start = std::chrono::steady_clock::now();

double NowSeconds() {
    return std::chrono::duration<double>(std::chrono::steady_clock::now() - g_start).count();
}

// Лог рядом с игрой: CWD у процесса может быть любым
std::string LogPath() {
    static std::string path = [] {
        char buffer[MAX_PATH] = {0};
        HMODULE module = nullptr;

        if (GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
                                   GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                               reinterpret_cast<LPCSTR>(&LogPath), &module)) {
            char modulePath[MAX_PATH] = {0};
            if (GetModuleFileNameA(module, modulePath, MAX_PATH) > 0) {
                std::string full(modulePath);
                const auto slash = full.find_last_of("\\/");
                if (slash != std::string::npos) return full.substr(0, slash + 1) + "Polygon.Client.log";
            }
        }

        return std::string(buffer);
    }();

    return path;
}

void Log(const char* format, ...) {
    static std::ofstream log(LogPath().c_str(), std::ios::app);
    if (!log.is_open()) return;

    char buffer[1024];

    va_list args;
    va_start(args, format);
    std::vsnprintf(buffer, sizeof(buffer), format, args);
    va_end(args);

    log << buffer << std::endl;
}

void LoadConfig() {
    std::ifstream file("Polygon.ini");
    if (!file.is_open()) {
        Log("[клиент] версия %s", kClientVersion);
    Log("[клиент] Polygon.ini не найден, использую значения по умолчанию");
        return;
    }

    std::string line;
    while (std::getline(file, line)) {
        if (line.empty() || line[0] == ';' || line[0] == '#') continue;

        const auto equals = line.find('=');
        if (equals == std::string::npos) continue;

        const std::string key = line.substr(0, equals);
        const std::string value = line.substr(equals + 1);

        if (key == "ServerIp") g_serverHost = value;
        else if (key == "ServerPort") g_serverPort = static_cast<uint16_t>(std::atoi(value.c_str()));
        else if (key == "Name") g_playerName = value;
        else if (key == "Ticket") g_ticket = value;
        else if (key == "AutoTeleport") g_autoTeleport = value == "1";
    }

    Log("[клиент] сервер %s:%u, имя %s", g_serverHost.c_str(), g_serverPort, g_playerName.c_str());
}


void SendHandshake() {
    std::vector<uint8_t> buffer;
    gmp::ByteWriter writer(buffer);

    writer.U16(kHandshake);

    // первым полем идёт тикет аккаунта (токен из лаунчера), затем ник
    const std::string& ticket = g_ticket.empty() ? g_playerName : g_ticket;

    writer.U16(static_cast<uint16_t>(ticket.size()));
    for (const char character : ticket) writer.U8(static_cast<uint8_t>(character));
    writer.U16(static_cast<uint16_t>(g_playerName.size()));
    for (const char character : g_playerName) writer.U8(static_cast<uint8_t>(character));

    // Версия клиента — сервер покажет её в логе
    const std::string version(kClientVersion);
    writer.U16(static_cast<uint16_t>(version.size()));
    for (const char character : version) writer.U8(static_cast<uint8_t>(character));

    g_client.Send(buffer.data(), buffer.size(), true);
    Log("[клиент] рукопожатие отправлено");
}

void SuppressStoryMode() {
    if (g_worldSuppressed) return;

    // блокируем сценарии на всей карте: они плодят «своих» людей
    PED::ADD_SCENARIO_BLOCKING_AREA(-10000.f, -10000.f, -1000.f, 10000.f, 10000.f, 1000.f,
                                     false, true, true, true);

    PED::SET_CREATE_RANDOM_COPS(false);
    VEHICLE::SET_RANDOM_TRAINS(false);
    VEHICLE::SET_RANDOM_BOATS(false);
    VEHICLE::SET_GARBAGE_TRUCKS(false);
    VEHICLE::DELETE_ALL_TRAINS();

    VEHICLE::SET_ALL_VEHICLE_GENERATORS_ACTIVE();
    VEHICLE::SET_NUMBER_OF_PARKED_VEHICLES(0);
    VEHICLE::SET_FAR_DRAW_VEHICLES(false);
    VEHICLE::SET_DISTANT_CARS_ENABLED(false);

    PLAYER::SET_POLICE_IGNORE_PLAYER(PLAYER::PLAYER_ID(), true);
    PLAYER::SET_PLAYER_WANTED_LEVEL(PLAYER::PLAYER_ID(), 0, false);
    PLAYER::SET_PLAYER_WANTED_LEVEL_NOW(PLAYER::PLAYER_ID(), false);

    MISC::PAUSE_DEATH_ARREST_RESTART(true);
    MISC::FORCE_GAME_STATE_PLAYING();

    g_worldSuppressed = true;
    Log("[клиент] одиночный режим подавлен");
}

// Отправляем свою одежду один раз: иначе у каждого игрока она своя.
void SendMyAppearance() {
    const Ped player = PLAYER::PLAYER_PED_ID();
    if (player == 0 || !ENTITY::DOES_ENTITY_EXIST(player)) return;

    constexpr int kComponents = 12;
    constexpr int kMaxDrawable = 255;

    std::vector<uint8_t> buffer;
    gmp::ByteWriter writer(buffer);

    writer.U16(kRpc);
    writer.U16(kRpcSetAppearance);
    writer.U8(static_cast<uint8_t>(kComponents));

    int written = 0;

    for (int component = 0; component < kComponents; ++component) {
        int drawable = PED::GET_PED_DRAWABLE_VARIATION(player, component);
        int texture = PED::GET_PED_TEXTURE_VARIATION(player, component);

        if (drawable < 0 || drawable > kMaxDrawable) drawable = 0;
        if (texture < 0 || texture > kMaxDrawable) texture = 0;

        writer.U8(static_cast<uint8_t>(component));
        writer.U8(static_cast<uint8_t>(drawable));
        writer.U8(static_cast<uint8_t>(texture));
        writer.U8(0);
        written++;
    }

    // Отправляем только если одежда изменилась: тогда «переоделся»
    // тоже дойдёт до других, а не только первый вход
    static std::vector<uint8_t> lastSent;

    const bool changed = lastSent.size() != buffer.size() ||
                         !std::equal(lastSent.begin(), lastSent.end(), buffer.begin());

    if (!changed) return;

    lastSent = buffer;
    g_client.Send(buffer.data(), buffer.size(), true);
    g_appearanceSent = true;
    g_lastAppearanceSeconds = static_cast<float>(NowSeconds());
    Log("[клиент] одежда отправлена (%d компонентов)", written);
}

// Владелец машины шлёт её состояние (ТЗ §6: owner client simulates).
void SendVehicleState() {
    const Ped player = PLAYER::PLAYER_PED_ID();
    if (player == 0) return;

    if (PED::IS_PED_IN_ANY_VEHICLE(player, false) == FALSE) return;

    const Vehicle vehicle = PED::GET_VEHICLE_PED_IS_IN(player, false);
    if (vehicle == 0) return;

    // ищем сетевой id по локальному handle
    uint64_t netId = g_entities.FindNetIdByHandle(vehicle);
    if (netId == 0) return;

    const Vector3 position = ENTITY::GET_ENTITY_COORDS(vehicle, true);
    const Vector3 velocity = ENTITY::GET_ENTITY_VELOCITY(vehicle);

    std::vector<uint8_t> buffer;
    gmp::ByteWriter writer(buffer);
    writer.U16(kVehicleState);
    writer.U64(netId);
    writer.I32(gmp::QuantizePos(position.x));
    writer.I32(gmp::QuantizePos(position.y));
    writer.I32(gmp::QuantizePos(position.z));
    writer.I16(gmp::QuantizeAngle(ENTITY::GET_ENTITY_HEADING(vehicle)));
    writer.I16(static_cast<int16_t>(std::clamp(velocity.x * 100.f, -32700.f, 32700.f)));
    writer.I16(static_cast<int16_t>(std::clamp(velocity.y * 100.f, -32700.f, 32700.f)));
    writer.I16(static_cast<int16_t>(std::clamp(velocity.z * 100.f, -32700.f, 32700.f)));

    g_client.Send(buffer.data(), buffer.size(), false);
}

// Heartbeat: раз в 2 секунды, по нему меряем RTT (метрика приёмки ≤100 мс)
void SendHeartbeat() {
    const double now = NowSeconds();
    if (now - g_lastHeartbeatSent < 2.0) return;

    g_lastHeartbeatSent = now;

    std::vector<uint8_t> buffer;
    gmp::ByteWriter writer(buffer);
    writer.U16(kHeartbeat);
    writer.U32(static_cast<uint32_t>(now * 1000.0));   // отметка времени клиента

    g_client.Send(buffer.data(), buffer.size(), false);
}

// ТЗ §1.4: клиент НЕ создаёт машины сам — только просит сервер.
void RequestSpawnVehicle() {
    std::vector<uint8_t> buffer;
    gmp::ByteWriter writer(buffer);

    writer.U16(kRpc);
    writer.U16(kRpcRequestSpawnVehicle);
    writer.U32(970598228u);   // sultan; позже модель будет из инвентаря

    g_client.Send(buffer.data(), buffer.size(), true);
    Log("[клиент] запрос спавна машины отправлен");
}

// §3.2 BODY_DAMAGE/ENGINE_HEALTH: владелец сообщает урон RPC, сервер
// проверяет и рассылает state bag-ом
void ReportVehicleDamage() {
    const Ped player = PLAYER::PLAYER_PED_ID();
    if (player == 0) return;
    if (PED::IS_PED_IN_ANY_VEHICLE(player, false) == FALSE) return;

    const Vehicle vehicle = PED::GET_VEHICLE_PED_IS_IN(player, false);
    if (vehicle == 0) return;

    const uint64_t netId = g_entities.FindNetIdByHandle(vehicle);
    if (netId == 0) return;

    static float lastSent = -100.f;
    const float now = static_cast<float>(NowSeconds());
    if (now - lastSent < 1.0f) return;
    lastSent = now;

    const float bodyHealth = VEHICLE::GET_VEHICLE_BODY_HEALTH(vehicle);
    const float engineHealth = VEHICLE::GET_VEHICLE_ENGINE_HEALTH(vehicle);

    std::vector<uint8_t> buffer;
    gmp::ByteWriter writer(buffer);
    writer.U16(kRpc);
    writer.U16(kRpcReportDamage);
    writer.U64(netId);
    writer.Float(bodyHealth);
    writer.Float(engineHealth);

    g_client.Send(buffer.data(), buffer.size(), true);
}

// Смерть: сообщаем серверу, он решает, когда и где возродить.
// Без этого игра виснет на экране смерти.
void ReportDeathIfNeeded() {
    static bool reported = false;

    const Ped player = PLAYER::PLAYER_PED_ID();
    if (player == 0) return;

    const bool dead = PED::IS_PED_DEAD_OR_DYING(player, true) != FALSE;

    if (!dead) {
        reported = false;
        return;
    }

    if (reported) return;
    reported = true;

    std::vector<uint8_t> buffer;
    gmp::ByteWriter writer(buffer);
    writer.U16(kRpc);
    writer.U16(kRpcDeath);

    g_client.Send(buffer.data(), buffer.size(), true);
    Log("[клиент] сообщил о смерти");

    // Поднимаем себя СРАЗУ на клиенте: иначе игра успевает уйти
    // в чёрный экран загрузки и висит там.
    NETWORK::NETWORK_RESURRECT_LOCAL_PLAYER(g_spawnPoint.x, g_spawnPoint.y, g_spawnPoint.z,
                                            g_spawnHeading, FALSE, FALSE, 0);

    PED::CLEAR_PED_BLOOD_DAMAGE(player);
    ENTITY::SET_ENTITY_HEALTH(player, 200, 0);
    Log("[клиент] поднялся сам на %.1f %.1f %.1f", g_spawnPoint.x, g_spawnPoint.y,
        g_spawnPoint.z);
}

void SendMyState() {
    const Ped player = PLAYER::PLAYER_PED_ID();
    if (player == 0) return;

    const Vector3 position = ENTITY::GET_ENTITY_COORDS(player, true);
    const Vector3 velocity = ENTITY::GET_ENTITY_VELOCITY(player);
    // Направление: heading в градусах. Раньше слали Euler-углы и сервер
    // собирал из них кватернион — из-за этого пед смотрел не туда.
    const float heading = ENTITY::GET_ENTITY_HEADING(player);

    std::vector<uint8_t> buffer;
    gmp::ByteWriter writer(buffer);

    writer.U16(kClientState);
    writer.U32(++g_tick);
    writer.I32(gmp::QuantizePos(position.x));
    writer.I32(gmp::QuantizePos(position.y));
    writer.I32(gmp::QuantizePos(position.z));
    writer.I16(0);
    writer.I16(0);
    writer.I16(gmp::QuantizeAngle(heading));

    // VELOCITY и MOVE_SPEED (ТЗ §3.2): по ним клиенты понимают, идёт игрок или бежит
    writer.I16(static_cast<int16_t>(std::clamp(velocity.x * 100.f, -32700.f, 32700.f)));
    writer.I16(static_cast<int16_t>(std::clamp(velocity.y * 100.f, -32700.f, 32700.f)));
    writer.I16(static_cast<int16_t>(std::clamp(velocity.z * 100.f, -32700.f, 32700.f)));

    const float speed = std::sqrt(velocity.x * velocity.x + velocity.y * velocity.y + velocity.z * velocity.z);
    writer.U16(static_cast<uint16_t>(std::clamp(speed * 100.f, 0.f, 65535.f)));

    // ANIMATION_STATE (§3.2): биты состояния, чтобы чужие педы прыгали и стреляли
    uint8_t motionFlags = 0;
    if (PED::IS_PED_AIMING_FROM_COVER(player) || PLAYER::IS_PLAYER_FREE_AIMING(PLAYER::PLAYER_ID())) motionFlags |= 1;
    if (PED::IS_PED_RAGDOLL(player)) motionFlags |= 2;
    if (PED::IS_PED_IN_ANY_VEHICLE(player, false)) motionFlags |= 4;
    if (PED::IS_PED_JUMPING(player) || PED::IS_PED_FALLING(player)) motionFlags |= 8;
    if (PED::IS_PED_SHOOTING(player)) motionFlags |= 16;
    if (PED::IS_PED_IN_MELEE_COMBAT(player)) motionFlags |= 32;
    writer.U8(motionFlags);

    // Input Flags (ответ на вопрос 11, вариант A3): нужны серверу для
    // валидации движения — может ли игрок так быстро бежать
    uint8_t inputFlags = 0;
    if (GetAsyncKeyState('W') & 0x8000) inputFlags |= 1;
    if (GetAsyncKeyState('S') & 0x8000) inputFlags |= 2;
    if (GetAsyncKeyState('A') & 0x8000) inputFlags |= 4;
    if (GetAsyncKeyState('D') & 0x8000) inputFlags |= 8;
    if (GetAsyncKeyState(VK_SHIFT) & 0x8000) inputFlags |= 16;
    if (GetAsyncKeyState(VK_SPACE) & 0x8000) inputFlags |= 32;
    if (GetAsyncKeyState(VK_RBUTTON) & 0x8000) inputFlags |= 64;   // прицел
    if (GetAsyncKeyState(VK_LBUTTON) & 0x8000) inputFlags |= 128;  // выстрел
    writer.U8(inputFlags);

    // в какой машине сижу: наблюдатели посадят педа именно в неё
    uint64_t vehicleNetId = 0;
    if (PED::IS_PED_IN_ANY_VEHICLE(player, false) != FALSE) {
        const Vehicle myVehicle = PED::GET_VEHICLE_PED_IS_IN(player, false);
        if (myVehicle != 0) vehicleNetId = g_entities.FindNetIdByHandle(myVehicle);
    }

    g_myVehicleNetId = vehicleNetId;
    writer.U64(vehicleNetId);

    g_client.Send(buffer.data(), buffer.size(), false);
}

void HandlePacket(const std::vector<uint8_t>& payload) {
    if (payload.size() < 2) return;

    gmp::ByteReader reader(payload.data(), payload.size());
    const uint16_t type = reader.U16();

    if (type == kHeartbeat) {
        const uint32_t sentMs = reader.U32();
        if (reader.Failed()) return;

        const int rtt = static_cast<int>(NowSeconds() * 1000.0) - static_cast<int>(sentMs);
        if (rtt >= 0 && rtt < 5000) g_rttMs = rtt;
        return;
    }

    if (type == kRespawn) {
        const float x = reader.Float();
        const float y = reader.Float();
        const float z = reader.Float();
        const float heading = reader.Float();

        if (reader.Failed()) return;

        const Ped player = PLAYER::PLAYER_PED_ID();

        // Сначала поднимаем педа, иначе сетевой респавн не сработает
        if (PED::IS_PED_DEAD_OR_DYING(player, true) != FALSE) {
            PED::RESURRECT_PED(player);
            ENTITY::SET_ENTITY_HEALTH(player, 200, 0);
        }

        PED::CLEAR_PED_BLOOD_DAMAGE(player);
        TASK::CLEAR_PED_TASKS_IMMEDIATELY(player);

        // Сетевой респавн: перебивает одиночную «загрузку» после смерти
        NETWORK::NETWORK_RESURRECT_LOCAL_PLAYER(x, y, z, heading, FALSE, FALSE, 0);

        ENTITY::SET_ENTITY_COORDS(player, x, y, z, false, false, false, true);
        ENTITY::SET_ENTITY_HEADING(player, heading);

        Log("[клиент] возрождён в %.1f %.1f %.1f", x, y, z);
        return;
    }

    if (type == kCorrection) {
        // Сервер не согласился с позицией — мягкий откат (ответ на вопрос 13)
        const float x = reader.Float();
        const float y = reader.Float();
        const float z = reader.Float();

        if (reader.Failed()) return;

        const Ped player = PLAYER::PLAYER_PED_ID();
        if (player == 0 || !ENTITY::DOES_ENTITY_EXIST(player)) return;

        ENTITY::SET_ENTITY_COORDS(player, x, y, z, false, false, false, true);
        Log("[клиент] коррекция от сервера: %.1f %.1f %.1f", x, y, z);
        return;
    }

    if (type == kEntityCreate) {
        // ТЗ §6 / BAN-2: сущность создаётся только после EntityCreate
        const uint64_t entityId = reader.U64();
        const uint8_t entityType = reader.U8();
        const uint32_t modelHash = reader.U32();

        const float x = reader.Float();
        const float y = reader.Float();
        const float z = reader.Float();
        const float heading = reader.Float();

        // Full Sync: одежда приходит вместе с созданием
        const uint8_t appearanceLength = reader.U8();
        std::vector<uint8_t> appearance;

        for (uint8_t i = 0; i < appearanceLength && !reader.Failed(); ++i) {
            appearance.push_back(reader.U8());
        }

        if (reader.Failed()) return;

        if (!appearance.empty()) {
            g_entities.SetAppearance(entityId, appearance);
        }

        g_entities.CreateFromServer(entityId, entityType, modelHash,
                                    gmp::Vec3(x, y, z), heading,
                                    static_cast<float>(NowSeconds()));
        return;
    }

    if (type == kEntityDestroy) {
        const uint64_t entityId = reader.U64();
        if (!reader.Failed()) g_entities.DestroyFromServer(entityId);
        return;
    }

    if (type == kStateBag) {
        const uint16_t count = reader.U16();

        for (uint16_t i = 0; i < count && !reader.Failed(); ++i) {
            const uint64_t entityId = reader.U64();
            const uint16_t key = reader.U16();
            const uint8_t valueType = reader.U8();

            if (valueType == 6) {   // строка (NAME_TAG)
                const uint8_t length = reader.U8();
                std::string text;
                text.reserve(length);
                for (uint8_t c = 0; c < length && !reader.Failed(); ++c) {
                    text.push_back(static_cast<char>(reader.U8()));
                }

                if (!reader.Failed()) g_playerNames[entityId] = text;
                continue;
            }

            const gmp::StateValue value = DecodeStateValue(reader);
            if (reader.Failed()) break;

            // §3.3: любое состояние кладём в кэш сущности
            g_entities.StoreState(entityId, static_cast<gmp::StateKey>(key), value);

            switch (static_cast<gmp::StateKey>(key)) {
                case gmp::StateKey::ClothesHash: {
                    // std::get бросает при несовпадении типа — проверяем явно
                    const gmp::StateBytes* bytes = std::get_if<gmp::StateBytes>(&value);
                    if (bytes == nullptr) break;

                    std::vector<uint8_t> appearance(bytes->begin(), bytes->end());
                    g_appearances[entityId] = appearance;
                    g_entities.SetAppearance(entityId, appearance);
                    break;
                }
                case gmp::StateKey::MoveSpeed:
                    if (const float* speed = std::get_if<float>(&value)) {
                        g_entitySpeeds[entityId] = *speed;
                    }
                    break;
                case gmp::StateKey::AnimationState:
                    if (const int32_t* flags = std::get_if<int32_t>(&value)) {
                        g_entityMotion[entityId] = static_cast<uint8_t>(*flags);

            // диагностика посадки: видно, приходит ли флаг «в машине»
            if (true) {
                Log("[клиент] флаги %llu: %u (в машине: %s)",
                    static_cast<unsigned long long>(entityId),
                    static_cast<unsigned int>(*flags),
                    ((*flags) & 4) ? "да" : "нет");
            }
                        g_entities.SetMotionFlags(entityId, static_cast<uint8_t>(*flags));
                    }
                    break;
                default:
                    break;
            }
        }

        return;
    }

    if (type == kServerInfo) {
        g_onlinePlayers = static_cast<int>(reader.U16());

        const int hour = static_cast<int>(reader.U8());
        const int minute = static_cast<int>(reader.U8());

        if (!reader.Failed()) {
            g_worldHour = hour;
            g_worldMinute = minute;
            g_hasWorldTime = true;
        }

        g_serverAlive = true;
        return;
    }

    if (type == kHandshakeResult) {
        const uint8_t status = reader.U8();
        const uint64_t myEntity = reader.U64();

        // сервер присылает общую точку появления
        if (status == 0 && !reader.Failed()) {
            gmp::Vec3 spawnPoint;
            spawnPoint.x = reader.Float();
            spawnPoint.y = reader.Float();
            spawnPoint.z = reader.Float();
            const float spawnHeading = reader.Float();

            if (!reader.Failed()) {
                g_spawnQueue.SetSpawn(spawnPoint, spawnHeading, static_cast<float>(NowSeconds()));
                g_spawnPoint = spawnPoint;
                g_spawnHeading = spawnHeading;
                Log("[клиент] точка появления: %.1f %.1f %.1f", spawnPoint.x, spawnPoint.y, spawnPoint.z);
            }
        }

        g_authenticated = status == 0;

        if (g_authenticated) {
            g_appearanceSent = false;   // отправим текущую одежду после спавна
        }

        if (g_authenticated && g_autoTeleport) {
            const Ped player = PLAYER::PLAYER_PED_ID();
            if (player != 0) {
                ENTITY::SET_ENTITY_COORDS(player, 205.f, -800.f, 30.f, false, false, false, true);
                Log("[клиент] автотелепорт в тестовую зону");
            }
        }

        if (g_authenticated && myEntity != 0) g_entities.SetSelf(myEntity);

        Log(g_authenticated ? "[клиент] рукопожатие: ок" : "[клиент] рукопожатие: отказ");
        return;
    }

    if (type == kSnapshot) {
        gmp::Snapshot snapshot;
        if (gmp::DecodeSnapshot(payload.data() + 2, payload.size() - 2, snapshot)) {
            g_entities.ApplySnapshot(snapshot, static_cast<float>(NowSeconds()));
        }
    }
}

}  // namespace

// Состояние нашего сервера в углу экрана: видно, что клиент жив и видит сервер.
// Единое время суток: без этого у каждого игрока свой цикл дня и ночи.
// Единое время суток от сервера: у каждого игрока иначе свой цикл дня и ночи.
void ApplyWorldClock() {
    if (!g_hasWorldTime) return;

    CLOCK::SET_CLOCK_TIME(g_worldHour, g_worldMinute, 0);
    NETWORK::NETWORK_OVERRIDE_CLOCK_TIME(g_worldHour, g_worldMinute, 0);
}

// Ники над головами: без них непонятно, кто есть кто.
void DrawNameTags() {
    if (!g_authenticated) return;

    const auto players = g_entities.PlayerHandles();

    for (const auto& entry : players) {
        const uint64_t netId = entry.first;
        const int handle = entry.second;

        const auto nameIt = g_playerNames.find(netId);
        if (nameIt == g_playerNames.end() || nameIt->second.empty()) continue;

        const Vector3 position = ENTITY::GET_ENTITY_COORDS(handle, true);
        float screenX = 0.f;
        float screenY = 0.f;

        if (!GRAPHICS::GET_SCREEN_COORD_FROM_WORLD_COORD(position.x, position.y, position.z + 1.0f,
                                                    &screenX, &screenY)) {
            continue;
        }

        HUD::SET_TEXT_FONT(4);
        HUD::SET_TEXT_SCALE(0.0f, 0.30f);
        HUD::SET_TEXT_COLOUR(255, 255, 255, 220);
        HUD::SET_TEXT_CENTRE(TRUE);
        HUD::SET_TEXT_OUTLINE();
        HUD::BEGIN_TEXT_COMMAND_DISPLAY_TEXT("STRING");
        HUD::ADD_TEXT_COMPONENT_SUBSTRING_PLAYER_NAME(nameIt->second.c_str());
        HUD::END_TEXT_COMMAND_DISPLAY_TEXT(screenX, screenY, 0);
    }
}

static void scriptMain() {
    Log("[клиент] старт");
    LoadConfig();

    g_start = std::chrono::steady_clock::now();

    g_client.Connect(g_serverHost, g_serverPort);

    bool handshakeSent = false;
    float handshakeSentAt = 0.f;

    while (true) {
        const float now = static_cast<float>(NowSeconds());

        // Сеть крутим ВСЕГДА: без RunCallbacks рукопожатие GNS не завершится,
        // и IsConnected() никогда не станет true.
        std::vector<polygon::Packet> packets;
        g_client.Poll(packets);

        for (const polygon::Packet& packet : packets) {
            // любое исключение в разборе не должно убивать скрипт
            try {
                HandlePacket(packet.data);
            } catch (const std::exception& error) {
                Log("[клиент] исключение в пакете: %s", error.what());
            } catch (...) {
                Log("[клиент] неизвестное исключение в пакете");
            }
        }

        if (!g_client.IsConnected()) {
            handshakeSent = false;
            g_authenticated = false;

            // Автопереподключение (backoff 3 секунды): сервер можно
            // перезапускать, не закрывая игру
            static float nextReconnect = 0.f;
            if (now >= nextReconnect) {
                nextReconnect = now + 3.f;

                g_client.Reset();
                g_client.Shutdown();

                if (g_client.Connect(g_serverHost, g_serverPort)) {
                    Log("[клиент] переподключение к %s:%u", g_serverHost.c_str(), g_serverPort);
                }
            }

            WAIT(100);
            continue;
        }

        if (!handshakeSent) {
            SendHandshake();
            handshakeSent = true;
            handshakeSentAt = now;
        }

        // сервер молчит — это самая частая причина "не подключился"
        if (!g_authenticated && handshakeSent && now - handshakeSentAt > 5.f) {
            static bool warned = false;
            if (!warned) {
                warned = true;
                Log("[клиент] сервер не ответил за 5 с — проверь адрес, порт и файрвол");
            }
        }

        if (g_authenticated) {
            SuppressStoryMode();

            if (now >= g_nextState) {
                g_nextState = now + kStateInterval;
                SendMyState();
                SendHeartbeat();
                ReportDeathIfNeeded();
                SendVehicleState();
                ReportVehicleDamage();
            }

            // g_entities.Tick защищён: исключение здесь убивает скрипт и игру
            try {
                g_entities.Tick(now);
            } catch (const std::exception& error) {
                Log("[клиент] исключение в обновлении сущностей: %s", error.what());
            } catch (...) {
                Log("[клиент] неизвестное исключение в обновлении сущностей");
            }

            // раз в 5 секунд: сколько сущностей ведём (для проверки синхры)
            static float nextReport = 0.f;
            if (now >= nextReport) {
                nextReport = now + 5.f;
                Log("[клиент] сущностей %zu (активных %zu)", g_entities.Count(), g_entities.ActiveCount());
            }
        }

        // Свою одежду пока не отправляем: у всех дефолтный комплект (§3.2).
        // Когда появится создание персонажа, здесь будет CLOTHES_HASH из базы.
        // Проверяем одежду регулярно: смена комплекта должна доходить до других
        static float nextAppearanceCheck = 0.f;

        if (g_authenticated && now >= nextAppearanceCheck && PLAYER::PLAYER_PED_ID() != 0) {
            nextAppearanceCheck = static_cast<float>(now) + 1.0f;
            SendMyAppearance();
        }

        if (false) {
            g_appearanceSent = true;
        }

        static bool deathInit = false;
    if (!deathInit) { deathInit = true; g_deathInterceptor.Initialize(); }

    g_suppressor.Tick();
        g_deathInterceptor.Tick();
    g_pauseController.Tick();
        ApplyWorldClock();
        g_spawnQueue.Tick(now);

        polygon::OverlayData overlay;
        overlay.authenticated = g_authenticated;
        overlay.onlinePlayers = g_onlinePlayers;
        overlay.worldHour = g_worldHour;
        overlay.worldMinute = g_worldMinute;
        overlay.worldEntities = static_cast<unsigned int>(g_entities.Count());
        overlay.worldFingerprint = g_entities.WorldFingerprint();
        overlay.rttMs = g_rttMs;
        g_overlay.Draw(overlay);
        DrawNameTags();

        // F9 — переподключиться к серверу без выхода из игры
        static bool f9Pressed = false;
        const bool f9Down = (GetAsyncKeyState(VK_F9) & 0x8000) != 0;

        if (f9Down && !f9Pressed) {
            Log("[клиент] ручное переподключение");
            g_client.Reset();
            g_client.Shutdown();
            g_client.Connect(g_serverHost, g_serverPort);
            g_authenticated = false;
            handshakeSent = false;
        }

        f9Pressed = f9Down;

        // F5 — попросить сервер заспавнить машину (BAN-2: сам не создаём)
        static bool f5Pressed = false;
        const bool f5Down = (GetAsyncKeyState(VK_F5) & 0x8000) != 0;

        if (f5Down && !f5Pressed && g_authenticated) {
            RequestSpawnVehicle();
        }

        f5Pressed = f5Down;

        // F7 — тестовый телепорт в зону заглушек (для проверки синхры)
        if (GetAsyncKeyState(VK_F7) & 0x8000) {
            const Ped player = PLAYER::PLAYER_PED_ID();
            if (player != 0) {
                ENTITY::SET_ENTITY_COORDS(player, 205.f, -800.f, 30.f, false, false, false, true);
                Log("[клиент] телепорт в тестовую зону");
            }
        }

        WAIT(0);
    }
}

DWORD WINAPI RegisterThread(LPVOID parameter) {
    const HMODULE instance = static_cast<HMODULE>(parameter);

    // ASI-лоадер грузит только *.asi, а ScriptHookV.dll — обычная DLL.
    // Раньше его подтягивал SHVDN; теперь грузим сами, чтобы не зависеть от него.
    if (GetModuleHandleA("ScriptHookV.dll") == nullptr) {
        const HMODULE shv = LoadLibraryA("ScriptHookV.dll");
        Log(shv != nullptr ? "[клиент] ScriptHookV загружен нами"
                           : "[клиент] не удалось загрузить ScriptHookV.dll");
    }

    // ASI-лоадер (dinput8) грузит нас раньше ScriptHookV, а тот появляется
    // только когда игра догрузится — ждём до 10 минут, отмечая прогресс
    constexpr int kAttempts = 6000;   // 6000 * 100 мс = 10 минут

    for (int attempt = 0; attempt < kAttempts; ++attempt) {
        if (polygon::ShvBridgeReady()) {
            scriptRegister(instance, scriptMain);
            Log("[клиент] зарегистрирован в ScriptHookV (попытка %d, %.0f с)",
                attempt, attempt * 0.1);
            return 0;
        }

        if (attempt > 0 && attempt % 300 == 0) {
            Log("[клиент] жду ScriptHookV: %.0f с", attempt * 0.1);
        }

        Sleep(100);
    }

    Log("[клиент] ScriptHookV не найден за 10 минут");
    return 0;
}

BOOL APIENTRY DllMain(HMODULE instance, DWORD reason, LPVOID) {
    switch (reason) {
        case DLL_PROCESS_ATTACH:
            DisableThreadLibraryCalls(instance);
            Log("[клиент] DLL_PROCESS_ATTACH, жду ScriptHookV");
            CreateThread(nullptr, 0, RegisterThread, instance, 0, nullptr);
            break;

        case DLL_PROCESS_DETACH:
            scriptUnregister(instance);
            g_client.Shutdown();
            g_entities.Clear();
            break;

        default:
            break;
    }

    return TRUE;
}
