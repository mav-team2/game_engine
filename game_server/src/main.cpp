#include "core/config.hpp"
#include "core/logger.hpp"
#include "core/types.hpp"
#include "core/version.hpp"
#include "ecs/systems.hpp"
#include "game/game_loop.hpp"
#include "game/world.hpp"
#include "net/protocol.hpp"
#include "net/socket_policy.hpp"
#include "store/redis_store.hpp"

#include <App.h>
#include <libusockets.h>

#include <nlohmann/json.hpp>
#include <chrono>
#include <thread>
#include <string>
#include <cstdlib>
#include <cstring>

// ── Per-socket user data ─────────────────────────────────────────────

struct PerSocketData {
    SessionId session_id;
    InputMsg  input_msg;   // A4: reusable parse target (avoids per-message alloc)
    SocketRole role = SocketRole::Player;
};

// ── Utilities ────────────────────────────────────────────────────────

static std::string extractQueryParam(std::string_view query, const std::string& key) {
    std::string search = key + "=";
    auto pos = query.find(search);
    if (pos == std::string_view::npos) return "";
    pos += search.size();
    auto end = query.find('&', pos);
    if (end == std::string_view::npos) end = query.size();
    return std::string(query.substr(pos, end - pos));
}

static uint64_t nowMs() {
    return static_cast<uint64_t>(
        std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::steady_clock::now().time_since_epoch()
        ).count()
    );
}

// ── Timer callback data ─────────────────────────────────────────────

struct TimerData {
    GameLoop*                game_loop;
    uWS::App*                app;
    RedisStore*              redis;
    int                      tick_count;
    WorldSnapshot            snap_buffer;      // A3: reused across ticks
    std::string              msg_buffer;       // A3: reused across ticks
    std::vector<std::string> removed_buffer;   // A2: reused across ticks

    static constexpr int kFullSnapshotInterval = 100;  // every 5s at 20Hz
};

// ── Main ─────────────────────────────────────────────────────────────

int main() {
    Config config = Config::fromEnv();

    LOG_INFO(std::string("=== Game Server v") + GAME_SERVER_VERSION + " ===");
    LOG_INFO("Port: " + std::to_string(config.port)
             + " | Tick: " + std::to_string(config.tick_rate) + "Hz"
             + " | Max players: " + std::to_string(config.max_players));

    // Initialize subsystems
    RedisStore redis(config.redis_url);
    GameLoop   game_loop(config);

    // ── Redis subscriber (background thread) ─────────────────────────
    std::thread redis_sub([&redis, &game_loop]() {
        redis.subscribe({"gs:player_join", "gs:player_leave"},
            [&game_loop](const std::string& channel, const std::string& msg) {
                try {
                    auto j = nlohmann::json::parse(msg);
                    if (channel == "gs:player_join") {
                        game_loop.queueEvent(PlayerJoinEvent{
                            j.value("session_id",    std::string{}),
                            j.value("display_name",  std::string("Player")),
                            j.value("sprite_id",     uint32_t(0)),
                            j.value("spawn_x",       0.0f),
                            j.value("spawn_y",       0.0f)
                        });
                    } else if (channel == "gs:player_leave") {
                        game_loop.queueEvent(PlayerLeaveEvent{
                            j.value("session_id", std::string{})
                        });
                    }
                } catch (const std::exception& e) {
                    LOG_WARN(std::string("Bad Redis message: ") + e.what());
                }
            });
    });
    redis_sub.detach();

    // ── uWebSockets application ──────────────────────────────────────
    uWS::App app;

    auto sendInitialSnapshot = [&game_loop](auto* ws) {
        auto snap = game_loop.world().snapshot(game_loop.currentTick());
        auto msg  = protocol::buildSnapshot(snap);
        ws->send(msg, uWS::OpCode::BINARY);
    };

    app.ws<PerSocketData>("/ws/game", {
        .compression = uWS::SHARED_COMPRESSOR,
        .maxPayloadLength = 4 * 1024,   // 4KB 메세지 페이로드 크기 제한
        .idleTimeout = 120,     // 유휴 연결 타임아웃 (초)
        .sendPingsAutomatically = true,

        // ── Upgrade (authentication) ─────────────────────────────────
        .upgrade = [&redis, &config, &game_loop](
                auto* res, auto* req, auto* context) {

            std::string token = extractQueryParam(req->getQuery(), "token");
            if (token.empty()) {
                res->writeStatus("401 Unauthorized")->end("Missing token");
                return;
            }

            if (static_cast<int>(game_loop.world().playerCount()) >= config.max_players) {
                res->writeStatus("503 Service Unavailable")->end("Server full");
                return;
            }

            auto session_id = redis.consumeToken(token);
            if (!session_id) {
                res->writeStatus("401 Unauthorized")->end("Invalid token");
                return;
            }

            // Headers must be copied before upgrade
            std::string key  (req->getHeader("sec-websocket-key"));
            std::string proto(req->getHeader("sec-websocket-protocol"));
            std::string ext  (req->getHeader("sec-websocket-extensions"));

            res->template upgrade<PerSocketData>(
                PerSocketData{std::move(*session_id), {}, SocketRole::Player},
                key, proto, ext, context
            );
        },

        // ── Connection opened ────────────────────────────────────────
        .open = [&game_loop, &redis, &sendInitialSnapshot](auto* ws) {
            auto* data = ws->getUserData();
            LOG_INFO("Connected: " + data->session_id);

            // Load avatar from Redis
            auto avatar_data = redis.getAvatar(data->session_id);
            std::string name     = "Player";
            uint32_t    sprite   = 0;
            float       spawn_x  = 100.0f + static_cast<float>(std::rand() % 800);
            float       spawn_y  = 100.0f + static_cast<float>(std::rand() % 600);

            if (avatar_data) {
                name = avatar_data->value("display_name", std::string("Player"));
                if (avatar_data->contains("sprite_id")) {
                    auto& val = (*avatar_data)["sprite_id"];
                    if (val.is_number()) {
                        sprite = val.template get<uint32_t>();
                    } else if (val.is_string()) {
                        try { sprite = static_cast<uint32_t>(std::stoul(val.template get<std::string>())); }
                        catch (...) {}
                    }
                }
            }

            // Create entity (or update if pre-spawned via Redis event)
            if (!game_loop.world().hasPlayer(data->session_id)) {
                game_loop.world().createPlayer(
                    data->session_id, name, sprite,
                    spawn_x, spawn_y, static_cast<void*>(ws));
            }

            // Subscribe to broadcast topic
            ws->subscribe("world");

            // Send initial snapshot
            sendInitialSnapshot(ws);
        },

        // ── Message received ─────────────────────────────────────────
        .message = [&game_loop](auto* ws, std::string_view message, uWS::OpCode opCode) {
            if (opCode != uWS::OpCode::BINARY || message.empty()) return;

            auto* data = ws->getUserData();
            auto type  = protocol::getType(message);
            if (!type) return;
            if (!shouldProcessClientMessage(data->role, *type)) return;

            switch (*type) {
                case MsgType::Input: {
                    // A4: parse into reusable msg object (zero-copy)
                    if (protocol::parseInputInto(message, data->input_msg)) {
                        game_loop.queueInput(
                            data->session_id,
                            data->input_msg.dx,
                            data->input_msg.dy,
                            data->input_msg.seq);
                    }
                    break;
                }
                case MsgType::Interact: {
                    auto interact = protocol::parseInteract(message);
                    if (interact) {
                        game_loop.queueInteraction(
                            data->session_id, interact->action, interact->target);
                    }
                    break;
                }
                case MsgType::Ping: {
                    auto ping = protocol::parsePing(message);
                    if (ping) {
                        auto pong = protocol::buildPong(ping->timestamp, nowMs());
                        ws->send(pong, uWS::OpCode::BINARY);
                    }
                    break;
                }
                default:
                    break;
            }
        },

        // ── Connection closed ────────────────────────────────────────
        .close = [&game_loop, &redis](auto* ws, int /*code*/, std::string_view /*msg*/) {
            auto* data = ws->getUserData();
            LOG_INFO("Disconnected: " + data->session_id);
            game_loop.world().removePlayer(data->session_id);

            // Notify FastAPI
            nlohmann::json j;
            j["event"]      = "player_left";
            j["session_id"] = data->session_id;
            j["player_count"] = static_cast<int>(game_loop.world().playerCount());
            redis.publish("ws:log", j.dump());
        }
    });

    app.ws<PerSocketData>("/ws/display", {
        .compression = uWS::SHARED_COMPRESSOR,
        .maxPayloadLength = 4 * 1024,
        .idleTimeout = 120,
        .sendPingsAutomatically = true,

        .upgrade = [&redis](auto* res, auto* req, auto* context) {
            std::string token = extractQueryParam(req->getQuery(), "display_token");
            if (token.empty()) {
                res->writeStatus("401 Unauthorized")->end("Missing display_token");
                return;
            }

            auto display_session_id = redis.consumeDisplayToken(token);
            if (!display_session_id) {
                res->writeStatus("401 Unauthorized")->end("Invalid display token");
                return;
            }

            std::string key  (req->getHeader("sec-websocket-key"));
            std::string proto(req->getHeader("sec-websocket-protocol"));
            std::string ext  (req->getHeader("sec-websocket-extensions"));

            res->template upgrade<PerSocketData>(
                PerSocketData{std::move(*display_session_id), {}, SocketRole::Display},
                key, proto, ext, context
            );
        },

        .open = [&sendInitialSnapshot](auto* ws) {
            auto* data = ws->getUserData();
            LOG_INFO("Display connected: " + data->session_id);
            ws->subscribe("world");
            sendInitialSnapshot(ws);
        },

        .message = [](auto* ws, std::string_view message, uWS::OpCode opCode) {
            if (opCode != uWS::OpCode::BINARY || message.empty()) return;

            auto* data = ws->getUserData();
            auto type = protocol::getType(message);
            if (!type || !shouldProcessClientMessage(data->role, *type)) return;

            auto ping = protocol::parsePing(message);
            if (!ping) return;

            auto pong = protocol::buildPong(ping->timestamp, nowMs());
            ws->send(pong, uWS::OpCode::BINARY);
        },

        .close = [](auto* ws, int /*code*/, std::string_view /*msg*/) {
            auto* data = ws->getUserData();
            LOG_INFO("Display disconnected: " + data->session_id);
        }
    });

    // ── Health check endpoint ────────────────────────────────────────
    app.get("/health", [&game_loop](auto* res, auto* /*req*/) {
        nlohmann::json j;
        j["status"]  = "ok";
        j["players"] = static_cast<int>(game_loop.world().playerCount());
        j["tick"]    = game_loop.currentTick();

        res->writeHeader("Content-Type", "application/json")->end(j.dump());
    });

    // ── Game tick timer ──────────────────────────────────────────────
    struct us_loop_t* loop = (struct us_loop_t*) uWS::Loop::get();
    struct us_timer_t* timer = us_create_timer(loop, 0, sizeof(TimerData));

    auto* td        = (TimerData*) us_timer_ext(timer);
    td->game_loop   = &game_loop;
    td->app         = &app;
    td->redis       = &redis;
    td->tick_count  = 0;

    us_timer_set(timer, [](struct us_timer_t* t) {
        auto* d = (TimerData*) us_timer_ext(t);

        // Run one game tick
        d->game_loop->tick();

        Tick tick = d->game_loop->currentTick();
        auto& world = d->game_loop->world();

        d->tick_count++;
        bool full_snapshot = (d->tick_count % TimerData::kFullSnapshotInterval == 0);

        if (full_snapshot) {
            // A2: Periodic full snapshot for correction (every 5s)
            world.snapshotInto(tick, d->snap_buffer);
            protocol::buildSnapshotInto(d->snap_buffer, d->msg_buffer);
        } else {
            // A2: Delta — only dirty entities + removed
            world.collectRemovedSessions(d->removed_buffer);
            world.dirtySnapshotInto(tick, d->snap_buffer);
            protocol::buildDeltaInto(tick, d->snap_buffer.players,
                                     d->removed_buffer, d->msg_buffer);
        }

        d->app->publish("world", d->msg_buffer, uWS::OpCode::BINARY);

        // A2: Clear dirty flags after broadcast
        systems::clearDirty(world.registry);

        // Periodic Redis updates (every 100 ticks = 5s at 20Hz)
        if (full_snapshot) {
            d->redis->updatePlayerCount(
                static_cast<int>(world.playerCount()));
        }
    }, config.tickIntervalMs(), config.tickIntervalMs());

    // ── Start listening ──────────────────────────────────────────────
    app.listen(config.port, [&config](auto* listen_socket) {
        if (listen_socket) {
            LOG_INFO("Listening on port " + std::to_string(config.port));
        } else {
            LOG_ERROR("Failed to listen on port " + std::to_string(config.port));
            std::exit(1);
        }
    });

    app.run();

    return 0;
}
