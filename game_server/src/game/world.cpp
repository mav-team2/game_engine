#include "world.hpp"
#include "../core/logger.hpp"
#include <cmath>

entt::entity World::createPlayer(const SessionId& sid, const std::string& name,
                                  uint32_t sprite_id, float x, float y, void* ws) {
    auto entity = registry.create();
    registry.emplace<CPosition>(entity, x, y);
    registry.emplace<CVelocity>(entity);
    registry.emplace<CAvatar>(entity, sid, name, sprite_id);
    registry.emplace<CNetSession>(entity, ws);
    registry.emplace<CInput>(entity);

    sessions_[sid] = entity;
    LOG_INFO("Player entity created: " + sid);
    return entity;
}

void World::removePlayer(const SessionId& sid) {
    auto it = sessions_.find(sid);
    if (it != sessions_.end()) {
        if (registry.valid(it->second)) {
            registry.destroy(it->second);
        }
        sessions_.erase(it);
        LOG_INFO("Player removed: " + sid);
    }
}

bool World::hasPlayer(const SessionId& sid) const {
    return sessions_.count(sid) > 0;
}

std::optional<entt::entity> World::findPlayer(const SessionId& sid) const {
    auto it = sessions_.find(sid);
    if (it != sessions_.end() && registry.valid(it->second)) {
        return it->second;
    }
    return std::nullopt;
}

size_t World::playerCount() const {
    return sessions_.size();
}

void World::setPlayerInput(const SessionId& sid, float dx, float dy, uint32_t seq) {
    auto it = sessions_.find(sid);
    if (it == sessions_.end() || !registry.valid(it->second)) return;

    auto& input = registry.get<CInput>(it->second);
    // Only accept inputs with a newer sequence number
    if (seq > input.last_seq) {
        input.dx       = dx;
        input.dy       = dy;
        input.last_seq = seq;
    }
}

bool World::startGreeting(const SessionId& from, const SessionId& to, float duration) {
    auto from_e = findPlayer(from);
    auto to_e   = findPlayer(to);
    if (!from_e || !to_e) return false;

    auto& from_pos = registry.get<CPosition>(*from_e);
    auto& to_pos   = registry.get<CPosition>(*to_e);

    float dx   = from_pos.x - to_pos.x;
    float dy   = from_pos.y - to_pos.y;
    float dist = std::sqrt(dx * dx + dy * dy);

    // Must be within interaction range
    if (dist > 200.0f) return false;

    // Already greeting? Skip
    if (registry.all_of<CGreeting>(*from_e)) return false;

    // Apply greeting to both parties
    registry.emplace_or_replace<CGreeting>(*from_e, to, duration);
    registry.emplace_or_replace<CGreeting>(*to_e, from, duration);

    return true;
}

WorldSnapshot World::snapshot(Tick tick) const {
    WorldSnapshot snap;
    snap.tick = tick;

    auto view = registry.view<const CPosition, const CAvatar, const CVelocity>();
    for (auto [entity, pos, avatar, vel] : view.each()) {
        PlayerState state = PlayerState::Idle;
        if (registry.all_of<CGreeting>(entity)) {
            state = PlayerState::Greeting;
        } else if (std::abs(vel.dx) > 0.1f || std::abs(vel.dy) > 0.1f) {
            state = PlayerState::Moving;
        }

        snap.players.push_back({
            avatar.session_id,
            pos.x, pos.y,
            avatar.sprite_id,
            avatar.display_name,
            state
        });
    }

    return snap;
}
