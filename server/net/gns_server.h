#pragma once
//
// Сетевой слой на GameNetworkingSockets (§1.1). Только транспорт:
// приём/отправка байтов и события подключения. Никакой игровой логики —
// она в ConnectionManager и тик-лупе.
//
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

#include <steam/steamnetworkingsockets.h>

namespace gmp {

/// Входящее сообщение.
struct IncomingPacket {
    uint64_t connection = 0;     ///< HSteamNetConnection как число
    std::vector<uint8_t> data;
};

/// События транспорта.
struct NetCallbacks {
    std::function<void(uint64_t connection)> onConnected;
    std::function<void(uint64_t connection, int reason)> onDisconnected;
};

class GnsServer {
public:
    GnsServer() = default;
    ~GnsServer();

    GnsServer(const GnsServer&) = delete;
    GnsServer& operator=(const GnsServer&) = delete;

    /// Поднимает сокет. false — не удалось (порт занят и т.п.).
    bool Start(uint16_t port, NetCallbacks callbacks, std::string& error);

    /// Обрабатывает сетевые события и собирает входящие пакеты.
    void Poll(std::vector<IncomingPacket>& out);

    /// Отправка. reliable=false — снапшоты, true — события.
    bool Send(uint64_t connection, const void* data, size_t size, bool reliable);

    /// Закрывает соединение.
    void Close(uint64_t connection, const std::string& reason);

    void Shutdown();

    /// Локальный порт (для логов).
    uint16_t Port() const { return port_; }

private:
    void OnStatusChanged(SteamNetConnectionStatusChangedCallback_t* info);

    static void StatusChangedThunk(SteamNetConnectionStatusChangedCallback_t* info);

    HSteamListenSocket listenSocket_ = k_HSteamListenSocket_Invalid;
    HSteamNetPollGroup pollGroup_ = k_HSteamNetPollGroup_Invalid;

    NetCallbacks callbacks_;
    uint16_t port_ = 0;
    bool initialized_ = false;

    static GnsServer* instance_;
};

}  // namespace gmp
