#pragma once

#include "../core/types.hpp"
#include <string>
#include <cstdint>

// ── Transform ────────────────────────────────────────────────────────

struct CPosition {
    float x = 0.0f;
    float y = 0.0f;
};

struct CVelocity {
    float dx = 0.0f;
    float dy = 0.0f;
};

// ── Identity ─────────────────────────────────────────────────────────

struct CAvatar {
    SessionId   session_id;
    std::string display_name;
    uint32_t    sprite_id = 0;
};

// ── Network ──────────────────────────────────────────────────────────
// void* to avoid coupling ECS layer to uWebSockets types

struct CNetSession {
    void* ws = nullptr;
};

// ── Player Input (latest joystick state) ─────────────────────────────

struct CInput {
    float    dx       = 0.0f;
    float    dy       = 0.0f;
    uint32_t last_seq = 0;
};

// ── Interactions ─────────────────────────────────────────────────────

struct CGreeting {
    SessionId target;
    float     remaining = 2.0f;  // seconds until greeting ends
};

// ── Tags ─────────────────────────────────────────────────────────────

struct CMarkedForRemoval {};
struct CDirty {};  // A2: marks entities whose state changed this tick
