#include "test_utils.hpp"

#include "../src/core/config.hpp"
#include "../src/ecs/components.hpp"
#include "../src/ecs/systems.hpp"
#include "../src/game/world.hpp"

#include <vector>

namespace {

void test_rejects_stale_input_sequence() {
    World world;
    auto entity = world.createPlayer("alpha", "Alpha", 1, 10.0f, 20.0f, nullptr);

    world.setPlayerInput("alpha", 1.0f, 0.0f, 5);
    world.setPlayerInput("alpha", -1.0f, 0.0f, 4);

    const auto& input = world.registry.get<CInput>(entity);
    require(input.last_seq == 5, "older input sequence should be ignored");
    requireNear(input.dx, 1.0f, 0.0001f, "newest dx should be preserved");
}

void test_movement_clamps_and_marks_dirty() {
    Config config;
    config.map_width = 10.0f;
    config.map_height = 10.0f;

    World world;
    auto entity = world.createPlayer("alpha", "Alpha", 1, 9.0f, 9.0f, nullptr);
    world.registry.remove<CDirty>(entity);

    auto& velocity = world.registry.get<CVelocity>(entity);
    velocity.dx = 5.0f;
    velocity.dy = 5.0f;

    systems::movement(world.registry, config, 1.0f);

    const auto& position = world.registry.get<CPosition>(entity);
    requireNear(position.x, 10.0f, 0.0001f, "x should clamp to map width");
    requireNear(position.y, 10.0f, 0.0001f, "y should clamp to map height");
    require(world.registry.all_of<CDirty>(entity), "movement should mark entity dirty");
}

void test_greeting_requires_range_and_marks_dirty() {
    World world;
    auto alpha = world.createPlayer("alpha", "Alpha", 1, 10.0f, 10.0f, nullptr);
    auto beta = world.createPlayer("beta", "Beta", 2, 50.0f, 50.0f, nullptr);
    auto gamma = world.createPlayer("gamma", "Gamma", 3, 500.0f, 500.0f, nullptr);

    world.registry.remove<CDirty>(alpha);
    world.registry.remove<CDirty>(beta);

    require(world.startGreeting("alpha", "beta", 2.0f), "nearby players should greet");
    require(!world.startGreeting("alpha", "gamma", 2.0f), "distant players should not greet");
    require(world.registry.all_of<CGreeting>(alpha), "sender should receive greeting state");
    require(world.registry.all_of<CGreeting>(beta), "target should receive greeting state");
    require(world.registry.all_of<CDirty>(alpha), "sender should be marked dirty");
    require(world.registry.all_of<CDirty>(beta), "target should be marked dirty");
}

void test_collect_removed_sessions() {
    World world;
    auto entity = world.createPlayer("alpha", "Alpha", 1, 0.0f, 0.0f, nullptr);
    world.registry.emplace<CMarkedForRemoval>(entity);

    std::vector<std::string> removed;
    world.collectRemovedSessions(removed);

    require(removed.size() == 1, "one removed session should be collected");
    require(removed[0] == "alpha", "removed session id should match avatar");
}

}

void run_world_systems_tests() {
    test_rejects_stale_input_sequence();
    test_movement_clamps_and_marks_dirty();
    test_greeting_requires_range_and_marks_dirty();
    test_collect_removed_sessions();
}
