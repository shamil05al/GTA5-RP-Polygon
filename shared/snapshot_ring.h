#pragma once
//
// Кольцевой буфер снапшотов для интерполяции (§3.4, тест ZT4).
//
// ВАЖНО: единица времени — МИЛЛИСЕКУНДЫ. Скорость — метры в секунду.
// Это убирает путаницу «тики против секунд»: клиент получает время
// от сервера в мс, и вся арифметика внутри — в мс.
//
#include <array>
#include <cstddef>
#include <cstdint>

#include "math_types.h"

namespace gmp {

/// Один сэмпл состояния сущности.
struct SnapshotSample {
    float timeMs = 0.f;      ///< время сэмпла в миллисекундах
    Vec3 position;
    Vec3 velocity;           ///< м/с
    float heading = 0.f;     ///< градусы
    bool valid = false;
};

/// Результат выборки.
struct InterpolatedState {
    Vec3 position;
    float heading = 0.f;
    bool extrapolated = false;
};

class SnapshotRing {
public:
    static constexpr size_t kCapacity = 64;

    /// Предел экстраполяции: дальше — держим последнее состояние.
    static constexpr float kMaxExtrapolationMs = 200.f;

    void Push(const SnapshotSample& sample) {
        samples_[head_] = sample;
        head_ = (head_ + 1) % kCapacity;
        if (count_ < kCapacity) ++count_;
    }

    size_t Count() const { return count_; }

    void Clear() {
        head_ = 0;
        count_ = 0;
        for (auto& sample : samples_) sample.valid = false;
    }

    /// Сэмпл по индексу от 0 (самый старый) до Count()-1 (самый новый).
    const SnapshotSample& At(size_t index) const {
        const size_t start = count_ == kCapacity ? head_ : 0;
        return samples_[(start + index) % kCapacity];
    }

    const SnapshotSample& Newest() const { return At(count_ == 0 ? 0 : count_ - 1); }

    /// Выборка состояния на момент timeMs.
    /// - до первого сэмпла — первый;
    /// - между сэмплами — линейная интерполяция;
    /// - после последнего — экстраполяция не дольше kMaxExtrapolationMs.
    InterpolatedState Sample(float timeMs, float maxExtrapolationMs = kMaxExtrapolationMs) const {
        InterpolatedState result;

        if (count_ == 0) return result;

        if (count_ == 1) {
            const auto& only = At(0);
            result.position = only.position;
            result.heading = only.heading;
            return result;
        }

        const auto& first = At(0);
        const auto& last = At(count_ - 1);

        if (timeMs <= first.timeMs) {
            result.position = first.position;
            result.heading = first.heading;
            return result;
        }

        if (timeMs >= last.timeMs) {
            result.position = last.position;
            result.heading = last.heading;

            const float aheadMs = timeMs - last.timeMs;

            if (aheadMs > 0.f && aheadMs <= maxExtrapolationMs) {
                result.position = last.position + last.velocity * (aheadMs / 1000.f);
                result.heading = last.heading;
                result.extrapolated = true;
            }

            return result;
        }

        // ищем пару сэмплов вокруг момента
        for (size_t i = count_ - 1; i > 0; --i) {
            const auto& b = At(i);
            const auto& a = At(i - 1);

            if (a.timeMs > timeMs) continue;

            const float span = b.timeMs - a.timeMs;
            const float k = span > 0.001f ? (timeMs - a.timeMs) / span : 1.f;

            result.position = a.position + (b.position - a.position) * k;
            result.heading = a.heading + Quat::ShortestAngleDelta(a.heading, b.heading) * k;
            return result;
        }

        result.position = first.position;
        result.heading = first.heading;
        return result;
    }

private:
    std::array<SnapshotSample, kCapacity> samples_{};
    size_t head_ = 0;
    size_t count_ = 0;
};

}  // namespace gmp
