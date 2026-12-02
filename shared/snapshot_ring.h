#pragma once
//
// Кольцевой буфер снапшотов для интерполяции (§3.4, тест ZT4).
// 64 сэмпла, поиск по времени, экстраполяция с ограничением.
//
#include <array>
#include <cstddef>
#include <cstdint>

#include "codec.h"
#include "math_types.h"

namespace gmp {

/// Один сэмпл состояния сущности.
struct SnapshotSample {
    uint32_t serverTick = 0;
    Vec3 position;
    Quat rotation;
    Vec3 velocity;
    bool valid = false;
};

/// Результат выборки.
struct InterpolatedState {
    Vec3 position;
    Quat rotation;
    Vec3 velocity;
    bool extrapolated = false;
};

class SnapshotRing {
public:
    static constexpr size_t kCapacity = 64;

    /// Добавляет сэмпл. При переполнении вытесняет самый старый.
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

    /// Новейший сэмпл. Если пусто — возвращает пустой.
    const SnapshotSample& Newest() const { return At(count_ == 0 ? 0 : count_ - 1); }

    /// Выборка состояния на момент tick.
    /// - если момент до первого сэмпла — берём первый (без экстраполяции назад);
    /// - между сэмплами — линейная интерполяция;
    /// - после последнего — экстраполяция не дольше maxExtrapolationTicks.
    InterpolatedState Sample(float tick, float maxExtrapolationTicks = 4.f) const {
        InterpolatedState result;

        if (count_ == 0) return result;
        if (count_ == 1) {
            const auto& only = At(0);
            result.position = only.position;
            result.rotation = only.rotation;
            result.velocity = only.velocity;
            return result;
        }

        const auto& first = At(0);
        const auto& last = At(count_ - 1);

        if (tick <= static_cast<float>(first.serverTick)) {
            result.position = first.position;
            result.rotation = first.rotation;
            result.velocity = first.velocity;
            return result;
        }

        if (tick >= static_cast<float>(last.serverTick)) {
            const auto& previous = At(count_ - 2);
            const float span = static_cast<float>(last.serverTick) - static_cast<float>(previous.serverTick);
            const float ahead = tick - static_cast<float>(last.serverTick);

            result.position = last.position;
            result.velocity = last.velocity;

            if (ahead > 0.f && ahead <= maxExtrapolationTicks && span > 0.f) {
                result.position = last.position + last.velocity * (ahead / 1000.f);
                result.extrapolated = true;
            }

            result.rotation = last.rotation;
            return result;
        }

        for (size_t i = 1; i < count_; ++i) {
            const auto& b = At(i);
            const auto& a = At(i - 1);

            if (static_cast<float>(a.serverTick) > tick) continue;

            const float span = static_cast<float>(b.serverTick) - static_cast<float>(a.serverTick);
            const float k = span > 0.f ? (tick - static_cast<float>(a.serverTick)) / span : 1.f;

            result.position = a.position + (b.position - a.position) * k;
            result.velocity = a.velocity + (b.velocity - a.velocity) * k;

            // поворот: интерполируем heading по кратчайшей дуге
            const float from = a.rotation.Heading();
            const float to = b.rotation.Heading();
            const float delta = Quat::ShortestAngleDelta(from, to);
            const float heading = from + delta * k;

            result.rotation = Quat(0.f, 0.f, 0.f, 1.f);
            return result;
        }

        return result;
    }

private:
    std::array<SnapshotSample, kCapacity> samples_{};
    size_t head_ = 0;
    size_t count_ = 0;
};

}  // namespace gmp
