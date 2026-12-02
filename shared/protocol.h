#pragma once
//
// Протокол: типы пакетов, каналы, заголовок кадра, версия.
// Единственный источник истины для сервера, клиента и тестов (§1.1).
//
#include <cstdint>

namespace gmp {

/// Версия протокола. Меняется при любом несовместимом изменении формата.
constexpr uint16_t kProtocolVersion = 1;

/// Сигнатура UDP-пакета: отсекает случайный трафик на порту.
constexpr uint32_t kMagic = 0x504F4C59;  // 'POLY'

/// Тип пакета.
enum class PacketType : uint8_t {
    // надёжные (reliable)
    Handshake = 1,
    HandshakeResult = 2,
    EntityCreate = 3,
    EntityDestroy = 4,
    OwnershipChanged = 5,
    PlayerJoined = 6,
    PlayerLeft = 7,
    DimensionChanged = 8,
    Rpc = 9,
    RpcResult = 10,
    ChatMessage = 11,

    // ненадёжные (unreliable)
    Snapshot = 32,
    ClientState = 33,
    RequestSpawn = 34,
    Correction = 35,
    Heartbeat = 36,
    ServerInfo = 37,
    StateBag = 40,
    VehicleState = 41,
    Respawn = 42,        ///< сервер разрешает возрождение   ///< владелец-водитель присылает состояние машины    ///< §3.2 StateBagDelta: надёжный канал
};

/// Канал доставки: определяет, как отправлять пакет.
enum class NetChannel : uint8_t {
    Reliable = 0,
    Unreliable = 1,
};

constexpr NetChannel ChannelOf(PacketType type) {
    return static_cast<uint8_t>(type) >= 32 ? NetChannel::Unreliable : NetChannel::Reliable;
}

/// Заголовок UDP-пакета.
struct NetFrame {
    uint32_t magic = kMagic;
    uint32_t sessionId = 0;
    uint16_t sequence = 0;
    uint16_t ackSequence = 0;
    uint32_t serverTick = 0;
    uint8_t packetType = 0;
    uint8_t channel = 0;
    uint16_t reserved = 0;
};

static_assert(sizeof(NetFrame) == 20, "NetFrame должен быть ровно 20 байт");

/// Коды отказа при рукопожатии.
enum class HandshakeError : uint8_t {
    None = 0,
    BadVersion = 1,
    BadTicket = 2,
    ServerFull = 3,
    Banned = 4,
    BadName = 5,
};

/// Тип движения в клиентском состоянии.
enum class InputState : uint8_t {
    Idle = 0,
    Walking = 1,
    Running = 2,
    Sprinting = 3,
    InVehicle = 4,
};

}  // namespace gmp
