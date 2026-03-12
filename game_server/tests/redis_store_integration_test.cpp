#include "test_utils.hpp"

#include <sw/redis++/redis++.h>

#include "../src/store/redis_store.hpp"

#include <cstdlib>
#include <string>

void run_redis_store_integration_tests() {
    const char* redisUrl = std::getenv("REDIS_URL");
    if (redisUrl == nullptr || std::string(redisUrl).empty()) {
        return;
    }

    sw::redis::Redis raw(redisUrl);
    raw.del("ws_token:test-token");
    raw.del("display_ws_token:test-display-token");
    raw.del("avatar:test-session");
    raw.del("stats:player_count");

    raw.set("ws_token:test-token", "test-session");
    raw.set("display_ws_token:test-display-token", "display-session");
    raw.hset("avatar:test-session", "display_name", "Alpha");
    raw.hset("avatar:test-session", "sprite_id", "7");

    RedisStore store(redisUrl);

    auto token = store.consumeToken("test-token");
    require(token.has_value() && *token == "test-session", "consumeToken should return stored session id");
    require(!raw.get("ws_token:test-token").has_value(), "consumeToken should delete the token key");
    require(!store.consumeToken("test-token").has_value(), "consumeToken should only succeed once");

    auto displayToken = store.consumeDisplayToken("test-display-token");
    require(displayToken.has_value() && *displayToken == "display-session",
            "consumeDisplayToken should return stored display session id");
    require(!raw.get("display_ws_token:test-display-token").has_value(),
            "consumeDisplayToken should delete the display token key");
    require(!store.consumeDisplayToken("test-display-token").has_value(),
            "consumeDisplayToken should only succeed once");

    auto avatar = store.getAvatar("test-session");
    require(avatar.has_value(), "getAvatar should return stored hash values");
    require((*avatar)["display_name"] == "Alpha", "avatar display name should match Redis hash");
    require((*avatar)["sprite_id"] == "7", "avatar sprite id should stay string-compatible");

    store.updatePlayerCount(11);
    auto count = raw.get("stats:player_count");
    require(count.has_value() && *count == "11", "updatePlayerCount should write the latest player count");

    raw.del("avatar:test-session");
    raw.del("stats:player_count");
}
