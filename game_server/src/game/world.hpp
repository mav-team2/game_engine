#pragma once

#include "../ecs/components.hpp"
#include "../core/types.hpp"
#include <entt/entt.hpp>
#include <ankerl/unordered_dense.h>
#include <optional>
#include <string>

class World {
public:
    entt::registry registry;

    entt::entity createPlayer(const SessionId& sid, const std::string& name,
                              uint32_t sprite_id, float x, float y, void* ws);

    void removePlayer(const SessionId& sid);
    bool hasPlayer(const SessionId& sid) const;
    std::optional<entt::entity> findPlayer(const SessionId& sid) const;
    size_t playerCount() const;

    // Update joystick input for a player
    void setPlayerInput(const SessionId& sid, float dx, float dy, uint32_t seq);

    // Attempt a greeting interaction between two players
    bool startGreeting(const SessionId& from, const SessionId& to, float duration);

    // Build plain-data snapshot for network serialization
    WorldSnapshot snapshot(Tick tick) const;

    // In-place variant — reuses existing buffer capacity (avoids reallocation)
    void snapshotInto(Tick tick, WorldSnapshot& out) const;

    // A2: Build snapshot of only dirty (changed) entities
    void dirtySnapshotInto(Tick tick, WorldSnapshot& out) const;

    // A2: Collect session IDs of entities removed this tick
    void collectRemovedSessions(std::vector<std::string>& out) const;

private:
    // B1+B2: uint64_t key (FNV-1a hash) in flat hash map
    ankerl::unordered_dense::map<SessionKey, entt::entity> sessions_;
};
