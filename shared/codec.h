#pragma once
//
// Кодек: сериализация пакетов в little-endian байты (§1.2, тест ZT1 identity).
// Без аллокаций в горячем пути: буфер передаётся снаружи.
//
#include <cstdint>
#include <cstring>
#include <vector>
#include <variant>

#include "entity_types.h"
#include "protocol.h"
#include "quantize.h"
#include "state_bag.h"

namespace gmp {

/// Писатель в буфер. Не выделяет память сам — пишет в переданный vector.
class ByteWriter {
public:
    explicit ByteWriter(std::vector<uint8_t>& buffer) : buffer_(buffer) {}

    void U8(uint8_t value) { buffer_.push_back(value); }

    void U16(uint16_t value) {
        buffer_.push_back(static_cast<uint8_t>(value & 0xFF));
        buffer_.push_back(static_cast<uint8_t>((value >> 8) & 0xFF));
    }

    void U32(uint32_t value) {
        for (int i = 0; i < 4; ++i) buffer_.push_back(static_cast<uint8_t>((value >> (8 * i)) & 0xFF));
    }

    void U64(uint64_t value) {
        for (int i = 0; i < 8; ++i) buffer_.push_back(static_cast<uint8_t>((value >> (8 * i)) & 0xFF));
    }

    void I16(int16_t value) { U16(static_cast<uint16_t>(value)); }
    void I32(int32_t value) { U32(static_cast<uint32_t>(value)); }

    void Float(float value) {
        uint32_t bits = 0;
        std::memcpy(&bits, &value, sizeof(bits));
        U32(bits);
    }

    void QPosValue(const QPos& value) {
        I32(value.x);
        I32(value.y);
        I32(value.z);
    }

    void QVelValue(const QVel& value) {
        I16(value.x);
        I16(value.y);
        I16(value.z);
    }

    void QAngleValue(const QAngle& value) {
        I16(value.pitch);
        I16(value.roll);
        I16(value.yaw);
    }

    size_t Size() const { return buffer_.size(); }

private:
    std::vector<uint8_t>& buffer_;
};

/// Читатель. Любое чтение за границей буфера возвращает 0 и выставляет fail().
class ByteReader {
public:
    ByteReader(const uint8_t* data, size_t size) : data_(data), size_(size) {}

    bool Failed() const { return failed_; }
    bool Done() const { return offset_ >= size_; }
    size_t Remaining() const { return offset_ <= size_ ? size_ - offset_ : 0; }

    uint8_t U8() { return static_cast<uint8_t>(Take(1)); }

    uint16_t U16() {
        uint16_t value = 0;
        for (int i = 0; i < 2; ++i) value |= static_cast<uint16_t>(Take(1)) << (8 * i);
        return value;
    }

    uint32_t U32() {
        uint32_t value = 0;
        for (int i = 0; i < 4; ++i) value |= static_cast<uint32_t>(Take(1)) << (8 * i);
        return value;
    }

    uint64_t U64() {
        uint64_t value = 0;
        for (int i = 0; i < 8; ++i) value |= static_cast<uint64_t>(Take(1)) << (8 * i);
        return value;
    }

    int16_t I16() { return static_cast<int16_t>(U16()); }
    int32_t I32() { return static_cast<int32_t>(U32()); }

    float Float() {
        const uint32_t bits = U32();
        float value = 0.f;
        std::memcpy(&value, &bits, sizeof(value));
        return value;
    }

    QPos ReadQPos() { return {I32(), I32(), I32()}; }
    QVel ReadQVel() { return {I16(), I16(), I16()}; }
    QAngle ReadQAngle() { return {I16(), I16(), I16()}; }

private:
    uint8_t Take(size_t count) {
        if (offset_ + count > size_) {
            failed_ = true;
            offset_ = size_;
            return 0;
        }

        const uint8_t value = data_[offset_];
        offset_ += count;
        return value;
    }

    const uint8_t* data_;
    size_t size_;
    size_t offset_ = 0;
    bool failed_ = false;
};

/// Одна сущность в снапшоте.
struct EntitySnapshot {
    EntityNetId netId;
    QPos position;
    QAngle rotation;
    QVel velocity;
    uint16_t stateFlags = 0;
    uint8_t healthPct = 100;
    uint8_t deltaMask = 0xFF;   ///< 0xFF — полное состояние, иначе только изменённые поля
    uint32_t modelHash = 0;     ///< модель для создания на клиенте
    uint8_t type = 0;           ///< EntityType: 0 игрок, 1 пед, 2 машина, 3 объект
};

/// Снапшот: тик сервера + набор сущностей.
struct Snapshot {
    uint32_t serverTick = 0;
    std::vector<EntitySnapshot> entities;
};

/// Кодирует снапшот в буфер. Возвращает число записанных байт.
size_t EncodeSnapshot(const Snapshot& snapshot, std::vector<uint8_t>& out);

/// Декодирует снапшот. При битых данных возвращает false и пустой результат.
bool DecodeSnapshot(const uint8_t* data, size_t size, Snapshot& out);


// ---------------------------------------------------------------------------
// StateBagDelta (§3.2): клиент получает состояние только этими дельтами (BAN-3)
// ---------------------------------------------------------------------------
enum class StateValueType : uint8_t {
    Int32 = 0,
    Float = 1,
    Bool = 2,
    Vec3 = 3,
    Quat = 4,
    Bytes = 5,
};

inline void EncodeStateValue(ByteWriter& writer, const StateValue& value) {
    const auto index = static_cast<uint8_t>(value.index());
    writer.U8(index);

    switch (index) {
        case 0: writer.I32(std::get<int32_t>(value)); break;
        case 1: writer.Float(std::get<float>(value)); break;
        case 2: writer.U8(std::get<bool>(value) ? 1 : 0); break;
        case 3: {
            const Vec3& vector = std::get<Vec3>(value);
            writer.Float(vector.x);
            writer.Float(vector.y);
            writer.Float(vector.z);
            break;
        }
        case 4: {
            const Quat& rotation = std::get<Quat>(value);
            writer.Float(rotation.x);
            writer.Float(rotation.y);
            writer.Float(rotation.z);
            writer.Float(rotation.w);
            break;
        }
        case 5: {
            const StateBytes& bytes = std::get<StateBytes>(value);
            for (const uint8_t byte : bytes) writer.U8(byte);
            break;
        }
        default: break;
    }
}

inline StateValue DecodeStateValue(ByteReader& reader) {
    const uint8_t index = reader.U8();

    switch (index) {
        case 0: return StateValue{reader.I32()};
        case 1: return StateValue{reader.Float()};
        case 2: return StateValue{reader.U8() != 0};
        case 3: return StateValue{Vec3(reader.Float(), reader.Float(), reader.Float())};
        case 4: return StateValue{Quat(reader.Float(), reader.Float(), reader.Float(), reader.Float())};
        case 5: {
            StateBytes bytes{};
            for (uint8_t& byte : bytes) byte = reader.U8();
            return StateValue{bytes};
        }
        default: return StateValue{int32_t{0}};
    }
}

}  // namespace gmp
