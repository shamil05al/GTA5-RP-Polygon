// Polygon Client — клиентский ASI-мод для GTA V.
//
// Фаза 2: подключение к нашему серверу, подавление одиночного режима,
// приём снапшотов и создание сущностей, отправка своей позиции.
//
#include <windows.h>

#include <chrono>
#include <cstdint>
#include <cstdio>
#include <fstream>
#include <string>
#include <vector>

#include "main.h"
#include "natives.h"
#include "types.h"

#include "codec.h"
#include "gns_client.h"
#include "entity_map.h"
#include "shv_bridge.h"

namespace {

static void WAIT(DWORD milliseconds) { scriptWait(milliseconds); }


constexpr uint16_t kHandshake = 1;
constexpr uint16_t kHandshakeResult = 2;
constexpr uint16_t kSnapshot = 32;
constexpr uint16_t kClientState = 33;
constexpr uint16_t kServerInfo = 37;

constexpr double kStateInterval = 0.05;   // 20 Гц

polygon::GnsClient g_client;
polygon::EntityMap g_entities;

bool g_authenticated = false;
bool g_worldSuppressed = false;
double g_nextState = 0.0;
uint32_t g_tick = 0;

std::string g_serverHost = "127.0.0.1";
uint16_t g_serverPort = 4499;
std::string g_playerName = "Player";
Vector3 g_spawn{};
float g_spawnHeading = 0.f;
bool g_hasSpawn = false;
float g_spawnApplyUntil = 0.f;
int g_onlinePlayers = -1;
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
        else if (key == "AutoTeleport") g_autoTeleport = value == "1";
    }

    Log("[клиент] сервер %s:%u, имя %s", g_serverHost.c_str(), g_serverPort, g_playerName.c_str());
}

void SendHandshake() {
    std::vector<uint8_t> buffer;
    gmp::ByteWriter writer(buffer);

    writer.U16(kHandshake);
    writer.U16(static_cast<uint16_t>(g_playerName.size()));
    for (const char character : g_playerName) writer.U8(static_cast<uint8_t>(character));
    writer.U16(static_cast<uint16_t>(g_playerName.size()));
    for (const char character : g_playerName) writer.U8(static_cast<uint8_t>(character));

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

void KeepWorldSuppressed() {
    // Пауза в сюжетном режиме останавливает и время, и синхронизацию.
    // Важно: когда игра на паузе, скрипт тоже не тикает, поэтому одного
    // SET_GAME_PAUSED(false) мало — не даём меню паузы открыться вообще.
    PAD::DISABLE_CONTROL_ACTION(0, 199, true);   // INPUT_FRONTEND_PAUSE_ALTERNATE
    PAD::DISABLE_CONTROL_ACTION(0, 200, true);   // INPUT_FRONTEND_PAUSE
    MISC::SET_GAME_PAUSED(false);

    VEHICLE::SET_VEHICLE_DENSITY_MULTIPLIER_THIS_FRAME(0.f);
    VEHICLE::SET_RANDOM_VEHICLE_DENSITY_MULTIPLIER_THIS_FRAME(0.f);
    VEHICLE::SET_PARKED_VEHICLE_DENSITY_MULTIPLIER_THIS_FRAME(0.f);
    PED::SET_PED_DENSITY_MULTIPLIER_THIS_FRAME(0.f);
    PED::SET_SCENARIO_PED_DENSITY_MULTIPLIER_THIS_FRAME(0.f, 0.f);
    MISC::FORCE_GAME_STATE_PLAYING();
}

void SendMyState() {
    const Ped player = PLAYER::PLAYER_PED_ID();
    if (player == 0) return;

    const Vector3 position = ENTITY::GET_ENTITY_COORDS(player, true);
    const Vector3 velocity = ENTITY::GET_ENTITY_VELOCITY(player);
    const Vector3 rotation = ENTITY::GET_ENTITY_ROTATION(player, 0);

    std::vector<uint8_t> buffer;
    gmp::ByteWriter writer(buffer);

    writer.U16(kClientState);
    writer.U32(++g_tick);
    writer.I32(gmp::QuantizePos(position.x));
    writer.I32(gmp::QuantizePos(position.y));
    writer.I32(gmp::QuantizePos(position.z));
    writer.I16(gmp::QuantizeAngle(rotation.x));
    writer.I16(gmp::QuantizeAngle(rotation.y));
    writer.I16(gmp::QuantizeAngle(rotation.z));

    g_client.Send(buffer.data(), buffer.size(), false);
}

void HandlePacket(const std::vector<uint8_t>& payload) {
    if (payload.size() < 2) return;

    gmp::ByteReader reader(payload.data(), payload.size());
    const uint16_t type = reader.U16();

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
            g_spawn.x = reader.Float();
            g_spawn.y = reader.Float();
            g_spawn.z = reader.Float();
            g_spawnHeading = reader.Float();
            g_hasSpawn = !reader.Failed();
            g_spawnApplyUntil = static_cast<float>(NowSeconds()) + 8.f;
        }

        g_authenticated = status == 0;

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
// Ставим игрока в общую точку появления. Первые секунды после входа
// повторяем — игра успевает вернуть персонажа на сюжетную позицию.
// Единое время суток: без этого у каждого игрока свой цикл дня и ночи.
void ApplyWorldTime() {
    if (!g_hasWorldTime) return;

    CLOCK::SET_CLOCK_TIME(g_worldHour, g_worldMinute, 0);
    NETWORK::NETWORK_OVERRIDE_CLOCK_TIME(g_worldHour, g_worldMinute, 0);
}
void ApplySpawnPoint() {
    if (!g_hasSpawn) return;

    const float now = static_cast<float>(NowSeconds());
    if (now > g_spawnApplyUntil) return;

    const Ped player = PLAYER::PLAYER_PED_ID();
    if (player == 0 || !ENTITY::DOES_ENTITY_EXIST(player)) return;

    const Vector3 position = ENTITY::GET_ENTITY_COORDS(player, true);
    const float dx = position.x - g_spawn.x;
    const float dy = position.y - g_spawn.y;
    const float dz = position.z - g_spawn.z;

    if (dx * dx + dy * dy + dz * dz < 4.f) return;   // уже на месте

    if (ENTITY::IS_ENTITY_A_PED(player)) {
        PED::SET_PED_COORDS_KEEP_VEHICLE(player, g_spawn.x, g_spawn.y, g_spawn.z);
    } else {
        ENTITY::SET_ENTITY_COORDS(player, g_spawn.x, g_spawn.y, g_spawn.z, false, false, false, true);
    }

    ENTITY::SET_ENTITY_HEADING(player, g_spawnHeading);
}
void DrawServerHud() {
    if (!g_authenticated) return;

    char line[128];
    if (g_onlinePlayers < 0) {
        std::snprintf(line, sizeof(line), "Polygon RP  |  подключено");
    } else {
        std::snprintf(line, sizeof(line), "Polygon RP  |  онлайн %d", g_onlinePlayers);
    }

    HUD::SET_TEXT_FONT(4);
    HUD::SET_TEXT_SCALE(0.0f, 0.32f);
    HUD::SET_TEXT_COLOUR(255, 255, 255, 215);
    HUD::SET_TEXT_RIGHT_JUSTIFY(TRUE);
    HUD::SET_TEXT_WRAP(0.0f, 0.985f);
    HUD::SET_TEXT_OUTLINE();
    HUD::BEGIN_TEXT_COMMAND_DISPLAY_TEXT("STRING");
    HUD::ADD_TEXT_COMPONENT_SUBSTRING_PLAYER_NAME(line);
    HUD::END_TEXT_COMMAND_DISPLAY_TEXT(0.985f, 0.012f, 0);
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

        for (const polygon::Packet& packet : packets) HandlePacket(packet.data);

        if (!g_client.IsConnected()) {
            handshakeSent = false;
            g_authenticated = false;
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
            }

            g_entities.Tick(now);

            // раз в 5 секунд: сколько сущностей ведём (для проверки синхры)
            static float nextReport = 0.f;
            if (now >= nextReport) {
                nextReport = now + 5.f;
                Log("[клиент] сущностей %zu (активных %zu)", g_entities.Count(), g_entities.ActiveCount());
            }
        }

        KeepWorldSuppressed();
        ApplyWorldTime();
        ApplySpawnPoint();
        DrawServerHud();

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
