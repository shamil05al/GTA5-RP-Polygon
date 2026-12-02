#pragma once
//
// Сетевой клиент на GameNetworkingSockets.
// Только транспорт: подключение, приём/отправка байтов.
//
#include <cstdint>
#include <string>
#include <vector>

#include <steam/steamnetworkingsockets.h>

namespace polygon {

struct Packet {
    std::vector<uint8_t> data;
};

class GnsClient {
public:
    GnsClient() = default;
    ~GnsClient();

    GnsClient(const GnsClient&) = delete;
    GnsClient& operator=(const GnsClient&) = delete;

    /// Подключается к серверу. false — не удалось инициализировать.
    bool Connect(const std::string& host, uint16_t port);

    /// true, когда соединение установлено.
    bool IsConnected() const;

    /// Забирает все входящие пакеты.
    void Poll(std::vector<Packet>& out);

    bool Send(const void* data, size_t size, bool reliable);

    /// Закрывает соединение (для переподключения).
    void Reset();

    void Shutdown();

private:
    HSteamNetConnection connection_ = k_HSteamNetConnection_Invalid;
    bool initialized_ = false;
};

}  // namespace polygon
