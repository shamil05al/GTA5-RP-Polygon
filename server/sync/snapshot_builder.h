#pragma once
//
// Сборка снапшотов для клиента (§1.5, OS3): только известные сущности,
// приоритет по расстоянию, бюджет на пакет.
//
#include <cstdint>
#include <unordered_set>

#include "codec.h"
#include "entity_registry.h"

namespace gmp {

struct SnapshotBudget {
    size_t maxEntities = 256;      ///< сколько сущностей влезает в один пакет
    bool skipStaticFar = true;     ///< статичные вдалеке не шлём
    float staticRadius = 150.f;    ///< радиус для статичных
};

class SnapshotBuilder {
public:
    explicit SnapshotBuilder(SnapshotBudget budget = {}) : budget_(budget) {}

    /// Собирает снапшот для наблюдателя: только сущности из known.
    /// Порядок — по возрастанию расстояния (ближние важнее и обновляются чаще).
    void Build(const EntityRegistry& registry, const std::unordered_set<uint64_t>& known,
               const Vec3& viewer, uint32_t serverTick, Snapshot& out) const;

private:
    SnapshotBudget budget_;
};

}  // namespace gmp
