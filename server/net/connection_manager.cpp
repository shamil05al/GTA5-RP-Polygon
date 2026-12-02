#include "connection_manager.h"

#include <algorithm>

namespace gmp {

ClientSession* ConnectionManager::AddConnection(uint64_t connection) {
    if (sessions_.size() >= maxClients_) return nullptr;

    ClientSession session;
    session.connection = connection;
    session.state = SessionState::Connecting;

    auto result = sessions_.emplace(connection, std::move(session));
    return &result.first->second;
}

AuthOutcome ConnectionManager::Authenticate(uint64_t connection, const std::string& ticket) {
    AuthOutcome outcome;

    const auto it = sessions_.find(connection);
    if (it == sessions_.end()) {
        outcome.reason = "подключение не зарегистрировано";
        return outcome;
    }

    if (validator_ == nullptr) {
        outcome.reason = "валидатор тикетов не задан";
        return outcome;
    }

    const TicketValidationResult result = validator_->Validate(ticket);
    if (!result.valid) {
        outcome.reason = result.error.empty() ? "тикет отклонён" : result.error;
        return outcome;
    }

    // один clientId не может быть подключён дважды
    for (const auto& pair : sessions_) {
        if (pair.first == connection) continue;
        if (pair.second.clientId == result.clientId &&
            pair.second.state != SessionState::Connecting) {
            outcome.reason = "этот игрок уже подключён";
            return outcome;
        }
    }

    ClientSession& session = it->second;
    session.clientId = result.clientId;
    session.displayName = result.displayName;
    session.state = SessionState::Authenticated;

    outcome.ok = true;
    outcome.clientId = result.clientId;

    return outcome;
}

bool ConnectionManager::UpdatePosition(uint64_t connection, const Vec3& position, const Vec3& velocity,
                                       float heading, uint32_t tick) {
    const auto it = sessions_.find(connection);
    if (it == sessions_.end()) return false;
    if (it->second.state != SessionState::Authenticated &&
        it->second.state != SessionState::Spawned) {
        return false;
    }

    if (!position.IsFinite()) return false;

    ClientSession& session = it->second;
    session.position = position;
    session.velocity = velocity;
    session.heading = heading;
    session.lastMessageTick = tick;

    return true;
}

ClientSession* ConnectionManager::Find(uint64_t connection) {
    const auto it = sessions_.find(connection);
    return it == sessions_.end() ? nullptr : &it->second;
}

ClientSession* ConnectionManager::FindByClientId(uint32_t clientId) {
    for (auto& pair : sessions_) {
        if (pair.second.clientId == clientId) return &pair.second;
    }

    return nullptr;
}

void ConnectionManager::Remove(uint64_t connection) { sessions_.erase(connection); }

std::vector<ClientSession*> ConnectionManager::All() {
    std::vector<ClientSession*> result;
    result.reserve(sessions_.size());

    for (auto& pair : sessions_) result.push_back(&pair.second);

    return result;
}

bool ConnectionManager::AllowRpc(uint64_t connection, double deltaSeconds) {
    const auto it = sessions_.find(connection);
    if (it == sessions_.end()) return false;

    it->second.rpcLimiter.Refill(deltaSeconds);
    return it->second.rpcLimiter.Consume();
}

bool ConnectionManager::AllowSpawn(uint64_t connection, double deltaSeconds) {
    const auto it = sessions_.find(connection);
    if (it == sessions_.end()) return false;

    it->second.spawnLimiter.Refill(deltaSeconds);
    return it->second.spawnLimiter.Consume();
}

}  // namespace gmp
