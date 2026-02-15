#include "world.hpp"
#include "../core/logger.hpp"

entt::entity World::createPlayer(const SessionId& sid, const std::string& name,
                                  uint32_t sprite_id, float x, float y, void* ws) {
    auto entity = registry.create();
    registry.emplace<CPosition>(entity, x, y);
    registry.emplace<CVelocity>(entity);
    registry.emplace<CAvatar>(entity, sid, name, sprite_id);
    registry.emplace<CNetSession>(entity, ws);
    registry.emplace<CInput>(entity);
    registry.emplace<CDirty>(entity);  // A2: new player is dirty

    sessions_[toSessionKey(sid)] = entity;   // B1: integer key
    LOG_INFO("Player entity created: " + sid);
    return entity;
}

void World::removePlayer(const SessionId& sid) {
    auto key = toSessionKey(sid);            // B1
    auto it = sessions_.find(key);
    if (it != sessions_.end()) {
        if (registry.valid(it->second)) {
            registry.destroy(it->second);
        }
        sessions_.erase(it);
        LOG_INFO("Player removed: " + sid);
    }
}

bool World::hasPlayer(const SessionId& sid) const {
    return sessions_.count(toSessionKey(sid)) > 0;   // B1
}

std::optional<entt::entity> World::findPlayer(const SessionId& sid) const {
    auto it = sessions_.find(toSessionKey(sid));      // B1
    if (it != sessions_.end() && registry.valid(it->second)) {
        return it->second;
    }
    return std::nullopt;
}

size_t World::playerCount() const {
    return sessions_.size();
}

void World::setPlayerInput(const SessionId& sid, float dx, float dy, uint32_t seq) {
    auto it = sessions_.find(toSessionKey(sid));      // B1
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

    float dx     = from_pos.x - to_pos.x;
    float dy     = from_pos.y - to_pos.y;
    float dist_sq = dx * dx + dy * dy;

    // Must be within interaction range (squared comparison avoids sqrt)
    constexpr float kInteractionRange    = 200.0f;
    constexpr float kInteractionRangeSq  = kInteractionRange * kInteractionRange;
    if (dist_sq > kInteractionRangeSq) return false;

    // Already greeting? Skip
    if (registry.all_of<CGreeting>(*from_e)) return false;

    // Apply greeting to both parties
    registry.emplace_or_replace<CGreeting>(*from_e, to, duration);
    registry.emplace_or_replace<CGreeting>(*to_e, from, duration);

    // A2: greeting state changed
    registry.emplace_or_replace<CDirty>(*from_e);
    registry.emplace_or_replace<CDirty>(*to_e);

    return true;
}

WorldSnapshot World::snapshot(Tick tick) const {
    WorldSnapshot snap;
    snapshotInto(tick, snap);
    return snap;
}

void World::snapshotInto(Tick tick, WorldSnapshot& out) const {
    out.tick = tick;
    out.players.clear();  // keep capacity for reuse

    auto view = registry.view<const CPosition, const CAvatar, const CVelocity>();
    for (auto [entity, pos, avatar, vel] : view.each()) {
        PlayerState state = PlayerState::Idle;
        if (registry.all_of<CGreeting>(entity)) {
            state = PlayerState::Greeting;
        } else if (vel.dx * vel.dx + vel.dy * vel.dy > 0.01f) {
            state = PlayerState::Moving;
        }

        out.players.push_back({
            avatar.session_id,
            pos.x, pos.y,
            avatar.sprite_id,
            avatar.display_name,
            state
        });
    }
}

void World::dirtySnapshotInto(Tick tick, WorldSnapshot& out) const {
    out.tick = tick;
    out.players.clear();

    // Only iterate entities marked as dirty
    // Note: CDirty is a tag (empty struct) — EnTT excludes it from structured bindings
    auto view = registry.view<const CDirty, const CPosition, const CAvatar, const CVelocity>();
    for (auto [entity, pos, avatar, vel] : view.each()) {
        PlayerState state = PlayerState::Idle;
        if (registry.all_of<CGreeting>(entity)) {
            state = PlayerState::Greeting;
        } else if (vel.dx * vel.dx + vel.dy * vel.dy > 0.01f) {
            state = PlayerState::Moving;
        }

        out.players.push_back({
            avatar.session_id,
            pos.x, pos.y,
            avatar.sprite_id,
            avatar.display_name,
            state
        });
    }
}

void World::collectRemovedSessions(std::vector<std::string>& out) const {
    out.clear();
    // CMarkedForRemoval is a tag — excluded from structured bindings
    auto view = registry.view<const CMarkedForRemoval, const CAvatar>();
    for (auto [entity, avatar] : view.each()) {
        out.push_back(avatar.session_id);
    }
}
