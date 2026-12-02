#pragma once
//
// Ограничение частоты пакетов (§6 VAL-7). Простое ведро токенов:
// дешево, без аллокаций, достаточно для защиты от спама.
//
#include <cstdint>

namespace gmp {

class RateLimiter {
public:
    RateLimiter() = default;

    RateLimiter(uint32_t perSecond, uint32_t burst)
        : ratePerSecond_(perSecond == 0 ? 1 : perSecond),
          tokens_(burst == 0 ? perSecond : burst),
          capacity_(burst == 0 ? perSecond : burst) {}

    /// Обновляет ведро по времени.
    void Refill(double deltaSeconds) {
        if (deltaSeconds <= 0.0) return;

        tokens_ += deltaSeconds * static_cast<double>(ratePerSecond_);
        if (tokens_ > static_cast<double>(capacity_)) tokens_ = static_cast<double>(capacity_);
    }

    /// Пытается потратить один токен.
    bool Consume(uint32_t count = 1) {
        if (tokens_ < static_cast<double>(count)) return false;

        tokens_ -= static_cast<double>(count);
        return true;
    }

    bool Empty() const { return tokens_ < 1.0; }

private:
    uint32_t ratePerSecond_ = 30;
    double tokens_ = 30.0;
    uint32_t capacity_ = 30;
};

}  // namespace gmp
