#pragma once

#include "../core/config.hpp"
#include <entt/entt.hpp>

namespace systems {

// Map joystick input to velocity using player speed
void applyInput(entt::registry& reg, const Config& config);

// Integrate velocity into position, clamp to map bounds
void movement(entt::registry& reg, const Config& config, float dt);

// Decrement greeting timers, remove expired greetings
void greetingTimer(entt::registry& reg, float dt);

// Destroy all entities marked for removal
void cleanup(entt::registry& reg);

// A2: Clear dirty flags after broadcast
void clearDirty(entt::registry& reg);

} // namespace systems
