#include "snapshot_builder.h"

#include <algorithm>
#include <vector>

namespace gmp {

namespace {
struct Candidate {
    const NetEntity* entity = nullptr;
    float distanceSquared = 0.f;
};
}  // namespace

void SnapshotBuilder::Build(const EntityRegistry& registry, const std::unordered_set<uint64_t>& known,
                            const Vec3& viewer, uint32_t serverTick, Snapshot& out) const {
    out.serverTick = serverTick;
    out.entities.clear();

    std::vector<Candidate> candidates;
    candidates.reserve(known.size());

    for (const uint64_t id : known) {
        const NetEntity* entity = registry.Find(id);
        if (entity == nullptr) continue;

        const float distanceSquared = viewer.DistanceSquared(entity->position);

        if (budget_.skipStaticFar && entity->authority == AuthorityMode::StaticFrozen) {
            if (distanceSquared > budget_.staticRadius * budget_.staticRadius) continue;
        }

        candidates.push_back(Candidate{entity, distanceSquared});
    }

    // ближние первыми: они попадут в бюджет при переполнении
    std::sort(candidates.begin(), candidates.end(),
              [](const Candidate& a, const Candidate& b) {
                  return a.distanceSquared < b.distanceSquared;
              });

    const size_t limit = std::min(candidates.size(), budget_.maxEntities);
    out.entities.reserve(limit);

    for (size_t i = 0; i < limit; ++i) {
        const NetEntity& entity = *candidates[i].entity;

        EntitySnapshot snapshot;
        snapshot.netId = entity.netId;
        snapshot.position = QPos::From(entity.position);
        snapshot.rotation = QAngle::From(entity.rotation);
        snapshot.velocity = QVel::From(entity.velocity);
        snapshot.stateFlags = 0;
        snapshot.healthPct = 100;
        snapshot.deltaMask = 0xFF;   // первая версия: полное состояние
        snapshot.modelHash = entity.modelHash;
        snapshot.type = static_cast<uint8_t>(entity.type);

        out.entities.push_back(snapshot);
    }
}

}  // namespace gmp
