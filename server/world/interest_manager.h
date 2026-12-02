#pragma once
//
// Interest management (§4 спеки): кто какие сущности видит.
// Ключевое — гистерезис: сущность появляется на enterRadius и исчезает
// только за exitRadius, иначе на границе она мигает.
//
#include <cstdint>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "entity_types.h"
#include "math_types.h"

namespace gmp {

struct InterestConfig {
    float enterRadius = 400.f;   ///< появляется
    float exitRadius = 450.f;    ///< исчезает (больше enter — анти-мигание)
    size_t maxKnownPerClient = 2048;
};

/// Что изменилось для одного клиента за тик.
struct InterestDelta {
    uint32_t clientId = 0;
    std::vector<EntityNetId> toCreate;
    std::vector<uint64_t> toDestroy;
};

class InterestManager {
public:
    explicit InterestManager(InterestConfig config = {}) : config_(config) {}

    void SetPosition(uint32_t clientId, const Vec3& position, uint32_t dimension = 0);
    void Remove(uint32_t clientId);

    bool Knows(uint32_t clientId, uint64_t entityId) const;

    /// Пересчитывает известный набор для всех клиентов и возвращает дельты.
    /// Вызывать раз в тик стриминга (например, 5–10 Гц), не каждый кадр.
    std::vector<InterestDelta> Update(const std::unordered_map<uint64_t, struct NetEntity>& entities);

    size_t KnownCount(uint32_t clientId) const;

private:
    struct ClientState {
        Vec3 position;
        uint32_t dimension = 0;
        std::unordered_set<uint64_t> known;
    };

    InterestConfig config_;
    std::unordered_map<uint32_t, ClientState> clients_;
};

}  // namespace gmp
