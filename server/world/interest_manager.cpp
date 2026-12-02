#include "interest_manager.h"

#include "entity_registry.h"

namespace gmp {

void InterestManager::SetPosition(uint32_t clientId, const Vec3& position, uint32_t dimension) {
    auto& state = clients_[clientId];
    state.position = position;
    state.dimension = dimension;
}

void InterestManager::Remove(uint32_t clientId) { clients_.erase(clientId); }

bool InterestManager::Knows(uint32_t clientId, uint64_t entityId) const {
    const auto it = clients_.find(clientId);
    if (it == clients_.end()) return false;

    return it->second.known.count(entityId) != 0;
}

size_t InterestManager::KnownCount(uint32_t clientId) const {
    const auto it = clients_.find(clientId);
    return it == clients_.end() ? 0 : it->second.known.size();
}

std::vector<InterestDelta> InterestManager::Update(
    const std::unordered_map<uint64_t, NetEntity>& entities) {
    std::vector<InterestDelta> deltas;
    deltas.reserve(clients_.size());

    for (auto& pair : clients_) {
        const uint32_t clientId = pair.first;
        ClientState& state = pair.second;

        InterestDelta delta;
        delta.clientId = clientId;

        for (const auto& entityPair : entities) {
            const NetEntity& entity = entityPair.second;

            if (entity.dimension != state.dimension) {
                // смена измерения — сущность исчезает у клиента
                if (state.known.count(entity.netId.id) != 0) {
                    state.known.erase(entity.netId.id);
                    delta.toDestroy.push_back(entity.netId.id);
                }
                continue;
            }

            const bool known = state.known.count(entity.netId.id) != 0;
            const float distance = state.position.Distance(entity.position);

            // гистерезис: вход по enterRadius, выход по exitRadius
            const float threshold = known ? config_.exitRadius : config_.enterRadius;

            if (distance <= threshold) {
                if (!known && state.known.size() < config_.maxKnownPerClient) {
                    state.known.insert(entity.netId.id);
                    delta.toCreate.push_back(entity.netId);
                }
            } else if (known) {
                state.known.erase(entity.netId.id);
                delta.toDestroy.push_back(entity.netId.id);
            }
        }

        // сущности, которых больше нет в реестре
        for (auto it = state.known.begin(); it != state.known.end();) {
            if (entities.count(*it) == 0) {
                delta.toDestroy.push_back(*it);
                it = state.known.erase(it);
            } else {
                ++it;
            }
        }

        if (!delta.toCreate.empty() || !delta.toDestroy.empty()) deltas.push_back(std::move(delta));
    }

    return deltas;
}

}  // namespace gmp
