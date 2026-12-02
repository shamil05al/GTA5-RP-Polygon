#include "gns_server.h"

#include <cstring>

#include <steam/isteamnetworkingutils.h>

namespace gmp {

GnsServer* GnsServer::instance_ = nullptr;

namespace {
constexpr int kMaxMessagesPerPoll = 256;
}

GnsServer::~GnsServer() { Shutdown(); }

bool GnsServer::Start(uint16_t port, NetCallbacks callbacks, std::string& error) {
    if (initialized_) return true;

    SteamDatagramErrMsg errMsg;
    if (!GameNetworkingSockets_Init(nullptr, errMsg)) {
        error = errMsg;
        return false;
    }

    initialized_ = true;
    callbacks_ = std::move(callbacks);
    port_ = port;

    // Явный IPv4: клиенты подключаются по 192.168.x.x, тогда как неопределённый
    // адрес у SteamNetworkingSockets даёт IPv6-сокет
    SteamNetworkingIPAddr address;
    address.SetIPv4(0, port);   // 0.0.0.0 — слушаем все интерфейсы по IPv4

    listenSocket_ = SteamNetworkingSockets()->CreateListenSocketIP(address, 0, nullptr);
    if (listenSocket_ == k_HSteamListenSocket_Invalid) {
        error = "не удалось создать слушающий сокет (порт занят?)";
        Shutdown();
        return false;
    }

    pollGroup_ = SteamNetworkingSockets()->CreatePollGroup();
    if (pollGroup_ == k_HSteamNetPollGroup_Invalid) {
        error = "не удалось создать poll group";
        Shutdown();
        return false;
    }

    instance_ = this;
    // колбэк статуса живёт на ISteamNetworkingUtils, а не на сокетах
    SteamNetworkingUtils()->SetGlobalCallback_SteamNetConnectionStatusChanged(&StatusChangedThunk);


    return true;
}

void GnsServer::StatusChangedThunk(SteamNetConnectionStatusChangedCallback_t* info) {
    if (instance_ != nullptr) instance_->OnStatusChanged(info);
}

void GnsServer::OnStatusChanged(SteamNetConnectionStatusChangedCallback_t* info) {
    if (info == nullptr) return;

    const uint64_t connection = static_cast<uint64_t>(info->m_hConn);

    switch (info->m_info.m_eState) {
        case k_ESteamNetworkingConnectionState_Connecting: {
            // принимаем соединение и сразу привязываем к poll group
            if (SteamNetworkingSockets()->AcceptConnection(info->m_hConn) != k_EResultOK) {
                SteamNetworkingSockets()->CloseConnection(
                    info->m_hConn, 0, "не удалось принять соединение", false);
                break;
            }

            SteamNetworkingSockets()->SetConnectionPollGroup(info->m_hConn, pollGroup_);

            if (callbacks_.onConnected) callbacks_.onConnected(connection);
            break;
        }

        case k_ESteamNetworkingConnectionState_ClosedByPeer:
        case k_ESteamNetworkingConnectionState_ProblemDetectedLocally: {
            if (callbacks_.onDisconnected) {
                callbacks_.onDisconnected(connection, info->m_info.m_eEndReason);
            }

            SteamNetworkingSockets()->CloseConnection(info->m_hConn, 0, nullptr, false);
            break;
        }

        default:
            break;
    }
}

void GnsServer::Poll(std::vector<IncomingPacket>& out) {
    SteamNetworkingSockets()->RunCallbacks();

    SteamNetworkingMessage_t* messages[kMaxMessagesPerPoll];
    const int count =
        SteamNetworkingSockets()->ReceiveMessagesOnPollGroup(pollGroup_, messages, kMaxMessagesPerPoll);

    for (int i = 0; i < count; ++i) {
        SteamNetworkingMessage_t* message = messages[i];

        if (message != nullptr && message->m_cbSize > 0) {
            IncomingPacket packet;
            packet.connection = static_cast<uint64_t>(message->m_conn);
            packet.data.assign(static_cast<uint8_t*>(message->m_pData),
                               static_cast<uint8_t*>(message->m_pData) + message->m_cbSize);
            out.push_back(std::move(packet));
        }

        if (message != nullptr) message->Release();
    }
}

bool GnsServer::Send(uint64_t connection, const void* data, size_t size, bool reliable) {
    if (listenSocket_ == k_HSteamListenSocket_Invalid || data == nullptr || size == 0) return false;

    const int flags = reliable ? k_nSteamNetworkingSend_Reliable : k_nSteamNetworkingSend_Unreliable;

    const EResult result = SteamNetworkingSockets()->SendMessageToConnection(
        static_cast<HSteamNetConnection>(connection), data, static_cast<uint32_t>(size), flags, nullptr);

    return result == k_EResultOK;
}

void GnsServer::Close(uint64_t connection, const std::string& reason) {
    SteamNetworkingSockets()->CloseConnection(
        static_cast<HSteamNetConnection>(connection), 0, reason.c_str(), false);
}

void GnsServer::Shutdown() {
    if (instance_ == this) instance_ = nullptr;

    if (initialized_) {
        if (listenSocket_ != k_HSteamListenSocket_Invalid) {
            SteamNetworkingSockets()->CloseListenSocket(listenSocket_);
            listenSocket_ = k_HSteamListenSocket_Invalid;
        }

        if (pollGroup_ != k_HSteamNetPollGroup_Invalid) {
            SteamNetworkingSockets()->DestroyPollGroup(pollGroup_);
            pollGroup_ = k_HSteamNetPollGroup_Invalid;
        }

        GameNetworkingSockets_Kill();
        initialized_ = false;
    }
}

}  // namespace gmp
