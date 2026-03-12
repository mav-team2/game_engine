#include "redis_store.hpp"
#include "../core/logger.hpp"

#include <sw/redis++/redis++.h>

RedisStore::RedisStore(const std::string& uri) {
    try {
        redis_ = std::make_unique<sw::redis::Redis>(uri);
        redis_->ping();
        LOG_INFO("Connected to Redis: " + uri);
    } catch (const sw::redis::Error& e) {
        LOG_ERROR(std::string("Redis connection failed: ") + e.what());
        throw;
    }
}

RedisStore::~RedisStore() = default;

std::optional<std::string> RedisStore::consumeToken(const std::string& token) {
    return consumeTokenByPrefix("ws_token:", token);
}

std::optional<std::string> RedisStore::consumeDisplayToken(const std::string& token) {
    return consumeTokenByPrefix("display_ws_token:", token);
}

std::optional<std::string> RedisStore::consumeTokenByPrefix(const std::string& prefix,
                                                            const std::string& token) {
    try {
        std::string key = prefix + token;
        static constexpr const char* consume_script =
            "local val = redis.call('GET', KEYS[1]) "
            "if not val then return false end "
            "redis.call('DEL', KEYS[1]) "
            "return val";

        return redis_->eval<std::optional<std::string>>(consume_script, {key}, {});
    } catch (const sw::redis::Error& e) {
        LOG_ERROR(std::string("Redis consumeTokenByPrefix error: ") + e.what());
    }
    return std::nullopt;
}

std::optional<nlohmann::json> RedisStore::getAvatar(const std::string& session_id) {
    try {
        std::string key = "avatar:" + session_id;
        std::unordered_map<std::string, std::string> fields;
        redis_->hgetall(key, std::inserter(fields, fields.end()));

        if (fields.empty()) return std::nullopt;

        nlohmann::json j;
        for (const auto& [k, v] : fields) {
            j[k] = v;
        }
        return j;
    } catch (const sw::redis::Error& e) {
        LOG_ERROR(std::string("Redis getAvatar error: ") + e.what());
    }
    return std::nullopt;
}

void RedisStore::updatePlayerCount(int count) {
    try {
        redis_->setex("stats:player_count", 10, std::to_string(count));
    } catch (const sw::redis::Error& e) {
        LOG_WARN(std::string("Failed to update player count: ") + e.what());
    }
}

void RedisStore::saveSnapshot(const std::string& snapshot_data) {
    try {
        redis_->setex("world:snapshot", 60, snapshot_data);
    } catch (const sw::redis::Error& e) {
        LOG_WARN(std::string("Failed to save snapshot: ") + e.what());
    }
}

void RedisStore::publish(const std::string& channel, const std::string& message) {
    try {
        redis_->publish(channel, message);
    } catch (const sw::redis::Error& e) {
        LOG_WARN(std::string("Failed to publish to ") + channel + ": " + e.what());
    }
}

void RedisStore::subscribe(const std::vector<std::string>& channels,
                            MessageHandler handler) {
    try {
        auto sub = redis_->subscriber();

        sub.on_message([handler](std::string channel, std::string msg) {
            handler(channel, msg);
        });

        for (const auto& ch : channels) {
            sub.subscribe(ch);
        }

        LOG_INFO("Redis subscriber listening on " +
                 std::to_string(channels.size()) + " channel(s)");

        while (true) {
            try {
                sub.consume();
            } catch (const sw::redis::TimeoutError&) {
                continue;
            } catch (const sw::redis::Error& e) {
                LOG_ERROR(std::string("Redis subscriber error: ") + e.what());
                break;
            }
        }
    } catch (const sw::redis::Error& e) {
        LOG_ERROR(std::string("Failed to create subscriber: ") + e.what());
    }
}
