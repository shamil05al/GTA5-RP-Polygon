// Головной тест-клиент: проверяет синхронизацию без GTA.
//
// Подключается к серверу, проходит рукопожатие по тикету, шлёт свою позицию
// и печатает, что получил в снапшотах. Два таких бота = проверка T1.
//
// Запуск:
//     bot.exe <имя> [x] [y] [z]
//
#include <chrono>
#include <cmath>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <string>
#include <thread>
#include <vector>

#include <steam/isteamnetworkingutils.h>
#include <steam/steamnetworkingsockets.h>

#include "codec.h"

using namespace gmp;

namespace {

constexpr uint16_t kHandshake = 1;
constexpr uint16_t kHandshakeResult = 2;
constexpr uint16_t kSnapshot = 32;
constexpr uint16_t kClientState = 33;
constexpr uint16_t kStateBag = 40;
constexpr uint16_t kRpc = 9;
constexpr uint16_t kRpcSetAppearance = 1;

void Log(const char* format, ...) {
    va_list args;
    va_start(args, format);
    std::vprintf(format, args);
    va_end(args);
    std::printf("\n");
    std::fflush(stdout);
}

}  // namespace

int main(int argc, char** argv) {
    const std::string name = argc > 1 ? argv[1] : "bot";

    float x = argc > 2 ? static_cast<float>(std::atof(argv[2])) : 200.f;
    float y = argc > 3 ? static_cast<float>(std::atof(argv[3])) : -800.f;
    float z = argc > 4 ? static_cast<float>(std::atof(argv[4])) : 30.f;

    SteamDatagramErrMsg errMsg;
    if (!GameNetworkingSockets_Init(nullptr, errMsg)) {
        Log("не удалось инициализировать GNS: %s", errMsg);
        return 1;
    }

    ISteamNetworkingSockets* sockets = SteamNetworkingSockets();

    SteamNetworkingIPAddr address;
    address.Clear();
    const std::string host = argc > 5 ? argv[5] : "127.0.0.1";
    address.ParseString(host.c_str());
    address.m_port = 4499;

    const HSteamNetConnection connection = sockets->ConnectByIPAddress(address, 0, nullptr);
    if (connection == k_HSteamNetConnection_Invalid) {
        Log("не удалось начать подключение");
        return 1;
    }

    Log("[%s] подключаюсь к %s:4499", name.c_str(), host.c_str());

    bool connected = false;
    bool appearanceSent = false;
    bool authenticated = false;

    auto previous = std::chrono::steady_clock::now();
    double sendAccumulator = 0.0;
    double printAccumulator = 0.0;
    uint32_t tick = 0;

    size_t lastEntityCount = 0;
    char lastSummary[256] = {0};

    for (;;) {
        sockets->RunCallbacks();

        // состояние соединения
        SteamNetConnectionInfo_t info;
        if (sockets->GetConnectionInfo(connection, &info)) {
            if (info.m_eState == k_ESteamNetworkingConnectionState_Connected && !connected) {
                connected = true;
                Log("[%s] соединение установлено", name.c_str());

                // рукопожатие: тип, длина тикета, тикет, длина имени, имя
                std::vector<uint8_t> handshake;
                ByteWriter writer(handshake);
                writer.U16(kHandshake);
                writer.U16(static_cast<uint16_t>(name.size()));
                for (const char character : name) writer.U8(static_cast<uint8_t>(character));
                writer.U16(static_cast<uint16_t>(name.size()));
                for (const char character : name) writer.U8(static_cast<uint8_t>(character));

                sockets->SendMessageToConnection(connection, handshake.data(),
                                                 static_cast<uint32_t>(handshake.size()),
                                                 k_nSteamNetworkingSend_Reliable, nullptr);
                Log("[%s] тикет отправлен", name.c_str());
            }

            if (info.m_eState == k_ESteamNetworkingConnectionState_ClosedByPeer ||
                info.m_eState == k_ESteamNetworkingConnectionState_ProblemDetectedLocally) {
                Log("[%s] соединение закрыто (причина %d)", name.c_str(), info.m_eEndReason);
                break;
            }
        }

        // приём
        SteamNetworkingMessage_t* messages[64];
        const int count = sockets->ReceiveMessagesOnConnection(connection, messages, 64);

        for (int i = 0; i < count; ++i) {
            SteamNetworkingMessage_t* message = messages[i];

            if (message != nullptr && message->m_cbSize >= 2) {
                ByteReader reader(static_cast<const uint8_t*>(message->m_pData),
                                  static_cast<size_t>(message->m_cbSize));
                const uint16_t type = reader.U16();

                if (type == kStateBag) {
                // проверяем разбор state bag: печатаем ключи
                const uint16_t count = reader.U16();
                std::printf("[%s] statebag: %u дельт\n", name.c_str(), count);

                for (uint16_t i = 0; i < count && !reader.Failed(); ++i) {
                    const uint64_t entityId = reader.U64();
                    const uint16_t key = reader.U16();
                    const uint8_t valueType = reader.U8();

                    if (valueType == 6) {
                        const uint8_t length = reader.U8();
                        std::string text;
                        for (uint8_t c = 0; c < length && !reader.Failed(); ++c) {
                            text.push_back(static_cast<char>(reader.U8()));
                        }
                        std::printf("[%s]   entity %llu key %u = \"%s\"\n", name.c_str(),
                                    static_cast<unsigned long long>(entityId), key, text.c_str());
                        continue;
                    }

                    // пропускаем значение нужного размера
                    switch (valueType) {
                        case 0: reader.I32(); break;
                        case 1: reader.Float(); break;
                        case 2: reader.U8(); break;
                        case 3: reader.Float(); reader.Float(); reader.Float(); break;
                        case 4: reader.Float(); reader.Float(); reader.Float(); reader.Float(); break;
                        case 5: for (int b = 0; b < 32; ++b) reader.U8(); break;
                        default: break;
                    }

                    std::printf("[%s]   entity %llu key %u тип %u\n", name.c_str(),
                                static_cast<unsigned long long>(entityId), key, valueType);
                }

                continue;
            }

            if (type == kHandshakeResult) {
                    const uint8_t status = reader.U8();
                    authenticated = status == 0;

                    // RPC с одеждой: проверяем путь client → server → StateBag
                    if (authenticated && !appearanceSent) {
                        appearanceSent = true;

                        std::vector<uint8_t> rpc;
                        ByteWriter rpcWriter(rpc);
                        rpcWriter.U16(kRpc);
                        rpcWriter.U16(kRpcSetAppearance);
                        rpcWriter.U8(12);

                        for (uint8_t component = 0; component < 12; ++component) {
                            rpcWriter.U8(component);
                            rpcWriter.U8(0);
                            rpcWriter.U8(0);
                            rpcWriter.U8(0);
                        }

                        sockets->SendMessageToConnection(connection, rpc.data(),
                                                         static_cast<uint32_t>(rpc.size()),
                                                         k_nSteamNetworkingSend_Reliable, nullptr);
                        std::printf("[%s] одежда отправлена (RPC)\n", name.c_str());
                    }
                    Log("[%s] рукопожатие: %s", name.c_str(), authenticated ? "ок" : "отказ");
                } else if (type == kSnapshot) {
                    Snapshot snapshot;
                    if (DecodeSnapshot(static_cast<const uint8_t*>(message->m_pData) + 2,
                                       static_cast<size_t>(message->m_cbSize) - 2, snapshot)) {
                        lastEntityCount = snapshot.entities.size();

                        std::snprintf(lastSummary, sizeof(lastSummary),
                                      "тик %u, сущностей %zu", snapshot.serverTick,
                                      snapshot.entities.size());

                        if (!snapshot.entities.empty()) {
                            const EntitySnapshot& first = snapshot.entities.front();
                            const Vec3 position = first.position.ToVec3();
                            Log("[%s] снапшот: %zu сущн., первая #%llu в (%.1f, %.1f, %.1f)",
                                name.c_str(), snapshot.entities.size(),
                                static_cast<unsigned long long>(first.netId.id), position.x,
                                position.y, position.z);
                        }
                    }
                }
            }

            if (message != nullptr) message->Release();
        }

        const auto now = std::chrono::steady_clock::now();
        const double delta = std::chrono::duration<double>(now - previous).count();
        previous = now;

        if (authenticated) {
            sendAccumulator += delta;
            printAccumulator += delta;

            // движение по кругу, чтобы было видно обновление позиций
            if (sendAccumulator >= 0.05) {
                sendAccumulator = 0.0;
                ++tick;

                const float angle = static_cast<float>(tick) * 0.03f;
                x += std::cos(angle) * 0.4f;
                y += std::sin(angle) * 0.4f;

                std::vector<uint8_t> state;
                ByteWriter writer(state);
                writer.U16(kClientState);
                writer.U32(tick);
                writer.I32(QuantizePos(x));
                writer.I32(QuantizePos(y));
                writer.I32(QuantizePos(z));
                writer.I16(0);
                writer.I16(0);
                writer.I16(0);
                writer.I16(40);    // velocity x (0.40 м/с)
                writer.I16(0);
                writer.I16(0);
                writer.U16(40);    // moveSpeed
                writer.U8(0);      // motionFlags

                sockets->SendMessageToConnection(connection, state.data(),
                                                 static_cast<uint32_t>(state.size()),
                                                 k_nSteamNetworkingSend_Unreliable, nullptr);
            }

            if (printAccumulator >= 1.0) {
                printAccumulator = 0.0;
                Log("[%s] позиция (%.1f, %.1f, %.1f) | получено: %s", name.c_str(), x, y, z,
                    lastSummary[0] != 0 ? lastSummary : "пока ничего");
            }
        }

        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }

    sockets->CloseConnection(connection, 0, "выход", false);
    GameNetworkingSockets_Kill();

    return lastEntityCount > 0 ? 0 : 2;
}
