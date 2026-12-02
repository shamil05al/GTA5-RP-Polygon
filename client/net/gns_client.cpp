#include "gns_client.h"

#include <cstdio>

namespace polygon {

GnsClient::~GnsClient() { Shutdown(); }

bool GnsClient::Connect(const std::string& host, uint16_t port) {
    SteamDatagramErrMsg errMsg;

    if (!initialized_) {
        if (!GameNetworkingSockets_Init(nullptr, errMsg)) return false;
        initialized_ = true;
    }

    // ParseString тянет линковку sdk-части GNS; разбираем адрес сами
    SteamNetworkingIPAddr address;
    address.Clear();

    unsigned a = 0, b = 0, c = 0, d = 0;
    if (std::sscanf(host.c_str(), "%u.%u.%u.%u", &a, &b, &c, &d) == 4) {
        const uint32_t ip = (a << 24) | (b << 16) | (c << 8) | d;
        address.SetIPv4(ip, port);
    } else {
        address.SetIPv6LocalHost(port);
    }

    connection_ = SteamNetworkingSockets()->ConnectByIPAddress(address, 0, nullptr);

    return connection_ != k_HSteamNetConnection_Invalid;
}

bool GnsClient::IsConnected() const {
    if (connection_ == k_HSteamNetConnection_Invalid) return false;

    SteamNetConnectionInfo_t info;
    if (!SteamNetworkingSockets()->GetConnectionInfo(connection_, &info)) return false;

    return info.m_eState == k_ESteamNetworkingConnectionState_Connected;
}

void GnsClient::Poll(std::vector<Packet>& out) {
    if (!initialized_) return;

    // RunCallbacks нужен всегда: он двигает рукопожатие и доставку
    SteamNetworkingSockets()->RunCallbacks();

    if (connection_ == k_HSteamNetConnection_Invalid) return;

    SteamNetworkingMessage_t* messages[128];
    const int count = SteamNetworkingSockets()->ReceiveMessagesOnConnection(connection_, messages, 128);

    for (int i = 0; i < count; ++i) {
        SteamNetworkingMessage_t* message = messages[i];

        if (message != nullptr && message->m_cbSize > 0) {
            Packet packet;
            packet.data.assign(static_cast<uint8_t*>(message->m_pData),
                               static_cast<uint8_t*>(message->m_pData) + message->m_cbSize);
            out.push_back(std::move(packet));
        }

        if (message != nullptr) message->Release();
    }
}

bool GnsClient::Send(const void* data, size_t size, bool reliable) {
    if (connection_ == k_HSteamNetConnection_Invalid || data == nullptr || size == 0) return false;

    const int flags = reliable ? k_nSteamNetworkingSend_Reliable : k_nSteamNetworkingSend_Unreliable;

    const EResult result = SteamNetworkingSockets()->SendMessageToConnection(
        connection_, data, static_cast<uint32_t>(size), flags, nullptr);

    return result == k_EResultOK;
}

void GnsClient::Reset() {
    if (connection_ != k_HSteamNetConnection_Invalid) {
        SteamNetworkingSockets()->CloseConnection(connection_, 0, "reconnect", false);
        connection_ = k_HSteamNetConnection_Invalid;
    }
}

void GnsClient::Shutdown() {
    Reset();

    if (initialized_) {
        GameNetworkingSockets_Kill();
        initialized_ = false;
    }
}

}  // namespace polygon
