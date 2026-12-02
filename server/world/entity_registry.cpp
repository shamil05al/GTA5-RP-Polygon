#include "entity_registry.h"

namespace gmp {

EntityNetId EntityRegistry::Create(EntityType type, uint32_t modelHash, const Vec3& position,
                                   float heading, uint32_t ownerClientId, AuthorityMode authority,
                                   uint32_t tick) {
    const uint64_t id = nextId_++;

    NetEntity entity;
    entity.netId = EntityNetId{id, nextGeneration_++};
    entity.type = type;
    entity.modelHash = modelHash;
    entity.position = position;
    entity.heading = heading;
    entity.ownerClientId = ownerClientId;
    entity.authority = authority;
    entity.createdAtTick = tick;
    entity.lastStateTick = tick;

    entity.state.Set(StateKey::Position, position);
    entity.state.Set(StateKey::Health, 100);

    entities_.emplace(id, std::move(entity));
    generations_[id] = entities_.at(id).netId.generation;

    return entities_.at(id).netId;
}

bool EntityRegistry::Destroy(uint64_t id) {
    const auto it = entities_.find(id);
    if (it == entities_.end()) return false;

    entities_.erase(it);
    return true;
}

NetEntity* EntityRegistry::Find(uint64_t id) {
    const auto it = entities_.find(id);
    return it == entities_.end() ? nullptr : &it->second;
}

const NetEntity* EntityRegistry::Find(uint64_t id) const {
    const auto it = entities_.find(id);
    return it == entities_.end() ? nullptr : &it->second;
}

bool EntityRegistry::ValidateGeneration(uint64_t id, uint32_t generation) const {
    const auto it = generations_.find(id);
    return it != generations_.end() && it->second == generation;
}

uint32_t EntityRegistry::GenerationOf(uint64_t id) const {
    const auto it = generations_.find(id);
    return it == generations_.end() ? 0 : it->second;
}

bool EntityRegistry::ApplyState(uint64_t id, uint32_t generation, const Vec3& position,
                                const Quat& rotation, const Vec3& velocity, uint32_t tick) {
    if (!ValidateGeneration(id, generation)) return false;

    NetEntity* entity = Find(id);
    if (entity == nullptr) return false;

    if (!position.IsFinite()) return false;

    entity->position = position;
    entity->rotation = rotation;
    entity->velocity = velocity;
    entity->heading = rotation.Heading();
    entity->lastStateTick = tick;

    entity->state.Set(StateKey::Position, position);
    entity->state.Set(StateKey::Rotation, rotation);
    entity->state.Set(StateKey::Velocity, velocity);
    entity->state.Set(StateKey::Heading, entity->heading);

    return true;
}

std::vector<NetEntity*> EntityRegistry::All() {
    std::vector<NetEntity*> result;
    result.reserve(entities_.size());

    for (auto& pair : entities_) result.push_back(&pair.second);

    return result;
}

std::vector<NetEntity*> EntityRegistry::WithoutOwner() {
    std::vector<NetEntity*> result;

    for (auto& pair : entities_) {
        if (pair.second.ownerClientId == 0) result.push_back(&pair.second);
    }

    return result;
}

}  // namespace gmp
