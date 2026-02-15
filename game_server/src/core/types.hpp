#pragma once

#include <string>
#include <string_view>
#include <vector>
#include <cstdint>
#include <cmath>

using SessionId = std::string;
using Tick = uint32_t;

// B1: Compact 64-bit key for internal lookups (avoids string hashing/comparison)
using SessionKey = uint64_t;

inline SessionKey toSessionKey(std::string_view s) {
    // FNV-1a 64-bit hash
    uint64_t h = 14695981039346656037ULL;
    for (unsigned char c : s) {
        h ^= c;
        h *= 1099511628211ULL;
    }
    return h;
}

struct Vec2 {
    float x = 0.0f;
    float y = 0.0f;

    float length() const { return std::sqrt(x * x + y * y); }

    Vec2 normalized() const {
        float len = length();
        if (len < 0.0001f) return {0.0f, 0.0f};
        return {x / len, y / len};
    }
};

enum class PlayerState : uint8_t {
    Idle     = 0,
    Moving   = 1,
    Greeting = 2
};

// Plain data for network serialization (decoupled from ECS internals)
struct PlayerSnapshot {
    SessionId session_id;
    float x, y;
    uint32_t sprite_id;
    std::string display_name;
    PlayerState state;
};

struct WorldSnapshot {
    Tick tick;
    std::vector<PlayerSnapshot> players;
};
