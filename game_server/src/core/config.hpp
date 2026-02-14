#pragma once

#include <string>
#include <cstdlib>

struct Config {
    std::string redis_url    = "tcp://127.0.0.1:6379";
    int         port         = 9001;
    int         tick_rate    = 20;
    int         max_players  = 200;
    float       map_width    = 2000.0f;
    float       map_height   = 1500.0f;
    float       player_speed = 200.0f;  // pixels per second
    float       interact_radius  = 80.0f;
    float       greeting_duration = 2.0f;  // seconds

    static Config fromEnv() {
        Config c;
        if (auto* v = std::getenv("REDIS_URL"))          c.redis_url    = v;
        if (auto* v = std::getenv("PORT"))               c.port         = std::stoi(v);
        if (auto* v = std::getenv("TICK_RATE"))           c.tick_rate    = std::stoi(v);
        if (auto* v = std::getenv("MAX_PLAYERS"))         c.max_players  = std::stoi(v);
        if (auto* v = std::getenv("MAP_WIDTH"))           c.map_width    = std::stof(v);
        if (auto* v = std::getenv("MAP_HEIGHT"))          c.map_height   = std::stof(v);
        if (auto* v = std::getenv("PLAYER_SPEED"))        c.player_speed = std::stof(v);
        if (auto* v = std::getenv("INTERACTION_RADIUS"))  c.interact_radius = std::stof(v);
        return c;
    }

    float tickInterval()   const { return 1.0f / static_cast<float>(tick_rate); }
    int   tickIntervalMs() const { return 1000 / tick_rate; }
};
