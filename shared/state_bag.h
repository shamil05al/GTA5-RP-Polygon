#pragma once
//
// State bags (§3.2): серверное состояние сущности как набор пар ключ-значение.
// Клиент их не меняет — только получает дельтами (BAN-3).
//
#include <array>
#include <cstdint>
#include <unordered_map>
#include <variant>

#include "entity_types.h"
#include "math_types.h"

namespace gmp {

using StateBytes = std::array<uint8_t, 64>;   // 12 компонентов по 4 байта + запас

using StateValue = std::variant<int32_t, float, bool, Vec3, Quat, StateBytes>;

/// Изменение одного ключа — уходит клиентам надёжным каналом.
struct StateBagDelta {
    uint64_t entityId = 0;
    StateKey key = StateKey::Position;
    StateValue value;
    uint32_t serverTick = 0;
    bool removed = false;
};

class StateBag {
public:
    void Set(StateKey key, StateValue value) { values_[static_cast<uint16_t>(key)] = std::move(value); }

    void Remove(StateKey key) { values_.erase(static_cast<uint16_t>(key)); }

    bool Has(StateKey key) const { return values_.count(static_cast<uint16_t>(key)) != 0; }

    const StateValue* Get(StateKey key) const {
        const auto it = values_.find(static_cast<uint16_t>(key));
        return it == values_.end() ? nullptr : &it->second;
    }

    template <typename T>
    T GetOr(StateKey key, T fallback) const {
        const StateValue* value = Get(key);
        if (value == nullptr) return fallback;

        const T* typed = std::get_if<T>(value);
        return typed == nullptr ? fallback : *typed;
    }

    void MarkDirty(StateKey key, uint32_t tick) {
        pending_.push_back(StateBagDelta{0, key, StateValue{}, tick, false});
    }

    const std::unordered_map<uint16_t, StateValue>& All() const { return values_; }
    size_t Size() const { return values_.size(); }

private:
    std::unordered_map<uint16_t, StateValue> values_;
    std::vector<StateBagDelta> pending_;
};

}  // namespace gmp
