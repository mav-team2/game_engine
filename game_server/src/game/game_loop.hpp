#pragma once

#include "world.hpp"
#include "../core/config.hpp"
#include "../core/types.hpp"

#include <queue>
#include <mutex>
#include <variant>
#include <vector>
#include <string>

// ── Events from Redis subscriber thread ──────────────────────────────

struct PlayerJoinEvent {
    SessionId   session_id;
    std::string display_name;
    uint32_t    sprite_id;
    float       spawn_x;
    float       spawn_y;
};

struct PlayerLeaveEvent {
    SessionId session_id;
};

using GameEvent = std::variant<PlayerJoinEvent, PlayerLeaveEvent>;

// ── Interaction request (same thread as tick) ────────────────────────

struct InteractionRequest {
    SessionId   from;
    std::string action;
    SessionId   target;
};

// ── GameLoop ─────────────────────────────────────────────────────────

class GameLoop {
public:
    explicit GameLoop(const Config& config);

    // Called by uWS timer on the event loop thread
    void tick();

    // Input from WebSocket handlers — same thread as tick(), no mutex
    void queueInput(const SessionId& sid, float dx, float dy, uint32_t seq);
    void queueInteraction(const SessionId& from,
                          const std::string& action,
                          const SessionId& target);

    // Events from Redis subscriber — different thread, mutex-protected
    void queueEvent(GameEvent event);

    World&       world()       { return world_; }
    const World& world() const { return world_; }
    Tick currentTick()   const { return tick_; }

private:
    void processExternalEvents();
    void processInteractions();

    Config config_;
    World  world_;
    Tick   tick_ = 0;

    // Same-thread queue (WebSocket handlers → tick)
    std::vector<InteractionRequest> interaction_queue_;

    // Cross-thread queue (Redis subscriber → tick)
    std::queue<GameEvent> event_queue_;
    std::mutex            event_mutex_;
};
