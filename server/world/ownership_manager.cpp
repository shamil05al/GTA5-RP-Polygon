#include "ownership_manager.h"
#include "entity_registry.h"

#include <algorithm>
#include <cmath>

namespace gmp {

bool OwnershipManager::CanTakeOwner(const NetEntity& entity, uint32_t clientId,
                                    const std::vector<PlayerPresence>& players) const {
    // ищем, где находится запрашивающий
    const PlayerPresence* requester = nullptr;
    for (const auto& player : players) {
        if (player.clientId == clientId && player.alive) {
            requester = &player;
            break;
        }
    }

    if (requester == nullptr) return false;

    // брать можно только то, что рядом: иначе можно «дотянуться» до чужого
    return requester->position.Distance(entity.position) <= config_.streamOwnerRadius;
}

bool OwnershipManager::RequestOwnership(NetEntity& entity, uint32_t clientId,
                                        const std::vector<PlayerPresence>& players) {
    // игроком владеет только его собственный клиент
    if (entity.type == EntityType::PlayerPed) return false;
    if (entity.ownerClientId == clientId) return false;
    if (!CanTakeOwner(entity, clientId, players)) return false;

    entity.ownerClientId = clientId;
    entity.authority = AuthorityMode::PlayerOwned;
    releasing_.erase(entity.netId.id);

    return true;
}

void OwnershipManager::ReleaseOwnership(NetEntity& entity, double nowSeconds) {
    if (entity.type == EntityType::PlayerPed) return;

    entity.authority = AuthorityMode::StreamOwner;
    releasing_[entity.netId.id] = PendingRelease{nowSeconds + config_.vehicleExitGraceSeconds};
}

void OwnershipManager::UpdateStreamOwners(std::vector<NetEntity*>& entities,
                                          const std::vector<PlayerPresence>& players, double nowSeconds) {
    for (NetEntity* entity : entities) {
        if (entity == nullptr) continue;
        if (entity->type == EntityType::PlayerPed) continue;          // игрок не мигрирует
        if (entity->authority == AuthorityMode::StaticFrozen) continue;

        // grace после выхода из машины: даём бывшему владельцу 2 секунды тишины
        const auto pending = releasing_.find(entity->netId.id);
        if (pending != releasing_.end()) {
            if (nowSeconds < pending->second.releaseAt) continue;
            releasing_.erase(pending);
        }

        // ищем ближайшего
        const PlayerPresence* best = nullptr;
        float bestDistance = config_.streamOwnerRadius;

        for (const auto& player : players) {
            if (!player.alive) continue;

            const float distance = player.position.Distance(entity->position);
            if (distance >= bestDistance) continue;

            bestDistance = distance;
            best = &player;
        }

        if (best == nullptr) continue;

        const uint32_t currentOwner = entity->ownerClientId;

        if (currentOwner == 0) {
            entity->ownerClientId = best->clientId;
            entity->authority = AuthorityMode::PlayerOwned;
            continue;
        }

        if (currentOwner == best->clientId) continue;

        // гистерезис: не отбираем, пока новый кандидат не ближе на migrationHysteresis
        const PlayerPresence* current = nullptr;
        for (const auto& player : players) {
            if (player.clientId == currentOwner) {
                current = &player;
                break;
            }
        }

        if (current == nullptr) continue;

        const float currentDistance = current->position.Distance(entity->position);
        if (currentDistance - bestDistance < config_.migrationHysteresis) continue;

        entity->ownerClientId = best->clientId;
        entity->authority = AuthorityMode::PlayerOwned;
    }
}

void OwnershipManager::DropSilentOwners(std::vector<NetEntity*>& entities, double nowSeconds,
                                        uint32_t serverTick) {
    const double timeout = static_cast<double>(config_.ownerTimeoutSeconds);

    for (NetEntity* entity : entities) {
        if (entity == nullptr) continue;
        if (entity->type == EntityType::PlayerPed) continue;
        if (entity->ownerClientId == 0) continue;

        // тик обновления владельца старше таймаута -> сервер забирает сущность
        if (serverTick > entity->lastStateTick &&
            static_cast<double>(serverTick - entity->lastStateTick) / 30.0 > timeout) {
            entity->ownerClientId = 0;
            entity->authority = AuthorityMode::ServerOwned;
        }
    }
}

}  // namespace gmp
