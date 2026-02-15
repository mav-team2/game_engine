#include "systems.hpp"
#include "components.hpp"
#include <algorithm>
#include <cmath>

namespace systems {

void applyInput(entt::registry& reg, const Config& config) {
    auto view = reg.view<const CInput, CVelocity>();
    for (auto [entity, input, vel] : view.each()) {
        Vec2 dir{input.dx, input.dy};
        if (dir.length() > 1.0f) {
            dir = dir.normalized();
        }
        vel.dx = dir.x * config.player_speed;
        vel.dy = dir.y * config.player_speed;
    }
}

void movement(entt::registry& reg, const Config& config, float dt) {
    auto view = reg.view<CPosition, const CVelocity>();
    for (auto [entity, pos, vel] : view.each()) {
        // A2: only mark dirty if velocity is non-zero
        if (vel.dx * vel.dx + vel.dy * vel.dy > 0.0001f) {
            pos.x += vel.dx * dt;
            pos.y += vel.dy * dt;
            pos.x = std::clamp(pos.x, 0.0f, config.map_width);
            pos.y = std::clamp(pos.y, 0.0f, config.map_height);
            reg.emplace_or_replace<CDirty>(entity);
        }
    }
}

void greetingTimer(entt::registry& reg, float dt) {
    // Collect entities whose greeting expired (can't remove while iterating)
    std::vector<entt::entity> expired;

    auto view = reg.view<CGreeting>();
    for (auto [entity, greeting] : view.each()) {
        greeting.remaining -= dt;
        if (greeting.remaining <= 0.0f) {
            expired.push_back(entity);
        }
    }

    for (auto e : expired) {
        reg.remove<CGreeting>(e);
        reg.emplace_or_replace<CDirty>(e);  // A2: state changed
    }
}

void cleanup(entt::registry& reg) {
    auto view = reg.view<CMarkedForRemoval>();
    reg.destroy(view.begin(), view.end());
}

void clearDirty(entt::registry& reg) {
    auto view = reg.view<CDirty>();
    reg.remove<CDirty>(view.begin(), view.end());
}

} // namespace systems
