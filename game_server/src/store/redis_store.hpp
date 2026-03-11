#pragma once

#include <string>
#include <vector>
#include <optional>
#include <functional>
#include <memory>
#include <nlohmann/json.hpp>

// Forward-declare redis-plus-plus types to keep this header lightweight
namespace sw::redis {
    class Redis;
}

class RedisStore {
public:
    explicit RedisStore(const std::string& uri);
    ~RedisStore();

    // One-time token validation: GET + DEL atomically
    std::optional<std::string> consumeToken(const std::string& token);
    std::optional<std::string> consumeDisplayToken(const std::string& token);

    // Load avatar hash from Redis
    std::optional<nlohmann::json> getAvatar(const std::string& session_id);

    // Write stats
    void updatePlayerCount(int count);
    void saveSnapshot(const std::string& snapshot_data);

    // Publish a message to a channel
    void publish(const std::string& channel, const std::string& message);

    // Subscribe to channels (blocks the calling thread)
    using MessageHandler = std::function<void(const std::string& channel,
                                              const std::string& msg)>;
    void subscribe(const std::vector<std::string>& channels,
                   MessageHandler handler);

private:
    std::optional<std::string> consumeTokenByPrefix(const std::string& prefix,
                                                    const std::string& token);

    std::unique_ptr<sw::redis::Redis> redis_;
};
