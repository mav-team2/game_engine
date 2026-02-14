#pragma once

#include "../ecs/components.hpp"
#include "../core/types.hpp"
#include <entt/entt.hpp>
#include <unordered_map>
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

private:
    std::unordered_map<SessionId, entt::entity> sessions_;
};
