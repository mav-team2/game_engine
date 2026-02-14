#include "game_loop.hpp"
#include "../ecs/systems.hpp"
#include "../core/logger.hpp"

#include <utility>

GameLoop::GameLoop(const Config& config) : config_(config) {
    LOG_INFO("GameLoop initialized: " + std::to_string(config.tick_rate) + " ticks/sec");
}

void GameLoop::tick() {
    float dt = config_.tickInterval();

    // 1. Drain cross-thread events (Redis pub/sub)
    processExternalEvents();

    // 2. ECS systems
    systems::applyInput(world_.registry, config_);
    systems::movement(world_.registry, config_, dt);
    systems::greetingTimer(world_.registry, dt);

    // 3. Interaction requests from this tick
    processInteractions();

    // 4. Remove dead entities
    systems::cleanup(world_.registry);

    tick_++;
}

void GameLoop::queueInput(const SessionId& sid, float dx, float dy, uint32_t seq) {
    // Directly update the entity — same thread, no queue needed
    world_.setPlayerInput(sid, dx, dy, seq);
}

void GameLoop::queueInteraction(const SessionId& from,
                                 const std::string& action,
                                 const SessionId& target) {
    interaction_queue_.push_back({from, action, target});
}

void GameLoop::queueEvent(GameEvent event) {
    std::lock_guard<std::mutex> lock(event_mutex_);
    event_queue_.push(std::move(event));
}

void GameLoop::processExternalEvents() {
    std::queue<GameEvent> local;
    {
        std::lock_guard<std::mutex> lock(event_mutex_);
        std::swap(local, event_queue_);
    }

    while (!local.empty()) {
        std::visit([this](auto& ev) {
            using T = std::decay_t<decltype(ev)>;
            if constexpr (std::is_same_v<T, PlayerJoinEvent>) {
                LOG_INFO("Redis join event: " + ev.session_id);
                // Pre-spawn entity (WebSocket .open will overwrite if they connect)
                if (!world_.hasPlayer(ev.session_id)) {
                    world_.createPlayer(ev.session_id, ev.display_name,
                                        ev.sprite_id, ev.spawn_x, ev.spawn_y,
                                        nullptr);
                }
            } else if constexpr (std::is_same_v<T, PlayerLeaveEvent>) {
                LOG_INFO("Redis leave event: " + ev.session_id);
                world_.removePlayer(ev.session_id);
            }
        }, local.front());
        local.pop();
    }
}

void GameLoop::processInteractions() {
    for (auto& req : interaction_queue_) {
        if (req.action == "greet") {
            if (world_.startGreeting(req.from, req.target, config_.greeting_duration)) {
                LOG_DEBUG("Greeting: " + req.from + " -> " + req.target);
            }
        }
    }
    interaction_queue_.clear();
}
