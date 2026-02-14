# Technical Design Document: Metaverse Game Server

## Table of Contents

1. [System Overview](#1-system-overview)
2. [Game Server Architecture (C++)](#2-game-server-architecture-c)
3. [Integration Plan: FastAPI ↔ C++ Game Server](#3-integration-plan-fastapi--c-game-server)
4. [Communication Protocol](#4-communication-protocol)
5. [Deployment Strategy](#5-deployment-strategy)
6. [Library Selection](#6-library-selection)

---

## 1. System Overview

### High-Level Architecture

```
┌─────────────┐     ┌─────────────┐
│ User Phone  │     │ Media Wall  │
│  (Mobile)   │     │  (Display)  │
│ TS/Pixi.js  │     │ TS/Pixi.js  │
└──────┬──────┘     └──────┬──────┘
       │ HTTPS/WSS         │ WSS
       │                   │
┌──────┴───────────────────┴──────┐
│          Nginx (Reverse Proxy)  │
│   :443 → routes by path         │
└──────┬───────────────────┬──────┘
       │                   │
  /api/*  /auth/*     /ws/game
       │                   │
┌──────▼──────┐    ┌───────▼───────┐
│  FastAPI    │    │  C++ Game     │
│  Web Server │    │  Server       │
│  :8000      │    │  :9001        │
└──────┬──────┘    └───────┬───────┘
       │                   │
       └────────┬──────────┘
                │
         ┌──────▼──────┐
         │    Redis     │
         │  :6379       │
         │ Cache/PubSub │
         └─────────────┘
```

### Data Flow Summary

| Flow                 | Path                                      | Protocol      |
| -------------------- | ----------------------------------------- | ------------- |
| User joins (scan QR) | Phone → Nginx → FastAPI                   | HTTPS         |
| Session creation     | FastAPI → Redis                           | TCP           |
| Avatar creation      | FastAPI → Redis → Game Server             | Redis Pub/Sub |
| Real-time controls   | Phone → Nginx → Game Server               | WebSocket     |
| Game state broadcast | Game Server → Nginx → Media Wall + Phones | WebSocket     |
| Session validation   | Game Server → Redis                       | TCP           |

---

## 2. Game Server Architecture (C++)

### 2.1 Core Design: Fixed-Timestep Game Loop

The game server runs a deterministic fixed-timestep loop decoupled from network I/O. uWebSockets runs on the same event loop, with game ticks driven by a timer.

```
┌──────────────────────────────────────────────┐
│              uWS Event Loop                  │
│                                              │
│  ┌──────────┐  ┌──────────┐  ┌────────────┐  │
│  │ WebSocket│  │  Timer   │  │   Redis    │  │
│  │ Events   │  │ (50ms)   │  │  Subscriber│  │
│  └────┬─────┘  └────┬─────┘  └─────┬──────┘  │
│       │              │              │        │
│       ▼              ▼              ▼        │
│  ┌─────────────────────────────────────────┐ │
│  │           Input Queue                   │ │
│  └────────────────┬────────────────────────┘ │
│                   │                          │
│                   ▼ (each tick)              │
│  ┌────────────────────────────────────────┐  │
│  │  1. Process Inputs                     │  │
│  │  2. Update Game State (physics, logic) │  │
│  │  3. Detect Interactions                │  │
│  │  4. Build & Broadcast State Snapshot   │  │
│  └────────────────────────────────────────┘  │
└──────────────────────────────────────────────┘
```

**Tick Rate:** 20 ticks/second (50ms interval)

- Sufficient for avatar movement and interactions
- Low bandwidth overhead
- Client-side interpolation smooths rendering at 60fps

### 2.2 Module Structure

```
game_server/
├── CMakeLists.txt
├── src/
│   ├── main.cpp                 # Entry point, uWS setup
│   ├── core/
│   │   ├── game_loop.hpp/cpp    # Fixed-timestep tick logic
│   │   ├── world.hpp/cpp        # World state container
│   │   └── types.hpp            # Common types (Vec2, EntityId)
│   ├── ecs/
│   │   ├── components.hpp       # Position, Velocity, Avatar, etc.
│   │   └── systems.hpp/cpp      # Movement, Interaction, Cleanup
│   ├── net/
│   │   ├── ws_server.hpp/cpp    # WebSocket connection management
│   │   ├── protocol.hpp/cpp     # Message serialization/parsing
│   │   └── session.hpp/cpp      # Session validation (via Redis)
│   ├── redis/
│   │   ├── redis_client.hpp/cpp # Redis connection wrapper
│   │   └── pubsub.hpp/cpp       # Pub/Sub handler
│   └── util/
│       ├── logger.hpp/cpp       # Logging
│       └── config.hpp/cpp       # Configuration (env-based)
├── include/                     # Third-party headers
│   └── ...
├── tests/
│   └── ...
└── Dockerfile
```

### 2.3 Entity Component System (EnTT)

Using EnTT for lightweight ECS. This keeps entity management clean and extensible for future features (NPCs, objects).

**Components:**

```cpp
struct Position { float x, y; };
struct Velocity { float dx, dy; };
struct Avatar {
    std::string session_id;
    std::string display_name;
    uint32_t sprite_id;
};
struct Interactable {
    float radius;   // interaction range
};
struct Greeting {
    std::string target_session_id;
    float timer;    // animation/cooldown duration
};
```

**Systems (executed each tick in order):**

| System              | Responsibility                                       |
| ------------------- | ---------------------------------------------------- |
| `InputSystem`       | Drain input queue, apply velocity from joystick data |
| `MovementSystem`    | Apply velocity to position, clamp to map bounds      |
| `InteractionSystem` | Check proximity, trigger greetings                   |
| `CleanupSystem`     | Remove expired greetings, disconnected avatars       |
| `BroadcastSystem`   | Serialize world state, send to all clients           |

### 2.4 State Management

```
┌──────────────────────────────────────┐
│         In-Memory (Hot State)        │
│  EnTT Registry:                      │
│    - All entity positions/velocities │
│    - Active interactions             │
│    - Connected session mappings      │
├──────────────────────────────────────┤
│         Redis (Warm State)           │
│  Sessions:     session:{id} → data   │
│  Avatars:      avatar:{id} → config  │
│  World Config: world:config → JSON   │
├──────────────────────────────────────┤
│     Redis (Pub/Sub Channels)         │
│  gs:player_join   - new player added │
│  gs:player_leave  - player removed   │
│  gs:admin_cmd     - admin commands   │
│  ws:log           - game → webserver │
└──────────────────────────────────────┘
```

**Snapshots:** Every 5 seconds, the game server writes a compressed world snapshot to Redis (`world:snapshot`). On restart, it reloads from this snapshot for fast recovery.

### 2.5 Connection Lifecycle

```
1. User scans QR → Browser opens → POST /api/join
2. FastAPI creates session, stores in Redis, returns:
   { session_id, ws_token, game_ws_url }
3. User client connects: ws://host/ws/game?token=<ws_token>
4. Nginx routes /ws/game → Game Server :9001
5. Game Server .upgrade handler:
   a. Extract token from query string
   b. Validate token against Redis (one-time use)
   c. Load avatar config from Redis
   d. Accept WebSocket, create entity in ECS
   e. Subscribe client to "world" topic
   f. Send initial state snapshot to new client
6. On each tick: broadcast delta/full state to "world" topic
7. On disconnect: mark entity for cleanup, publish gs:player_leave
```

---

## 3. Integration Plan: FastAPI ↔ C++ Game Server

### Option A: Independent Processes + Redis Pub/Sub (Recommended)

```
┌─────────────┐   Redis Pub/Sub    ┌──────────────┐
│   FastAPI    │◄─────────────────►│  C++ Game    │
│   :8000      │   Redis Keys R/W  │  Server :9001│
└─────────────┘                    └──────────────┘
      │                                   │
      └──────────── Redis ────────────────┘
```

FastAPI and the Game Server run as **separate processes in separate containers**, communicating exclusively through Redis.

**Communication patterns:**

- **FastAPI → Game Server:** Publish to `gs:player_join` channel with avatar data when a new session is created.
- **Game Server → FastAPI:** Publish to `ws:log` channel for logging/analytics events.
- **Shared data:** Both read/write Redis keys for sessions (`session:{id}`) and avatars (`avatar:{id}`).
- **WebSocket traffic:** Clients connect directly to the Game Server (via Nginx). FastAPI is NOT in the real-time data path.

| Criterion                  | Assessment                                                                                                           |
| -------------------------- | -------------------------------------------------------------------------------------------------------------------- |
| **Performance**            | Excellent. No relay bottleneck. Game server handles WebSockets natively. Redis Pub/Sub latency is <1ms on localhost. |
| **Development Difficulty** | Low-Medium. Each component is independently developed and tested. Well-defined message contract via Redis.           |
| **Deployment Complexity**  | Low. Standard Docker Compose with 4 containers (Nginx, FastAPI, Game Server, Redis).                                 |
| **Fault Isolation**        | Excellent. A crash in C++ doesn't take down the web server. Each can restart independently.                          |
| **Debugging**              | Good. Can monitor Redis channels, attach debuggers to each process independently.                                    |

### Option B: C++ as Python Extension (pybind11)

```
┌──────────────────────────────┐
│         FastAPI Process      │
│  ┌────────────┐              │
│  │ Python     │   pybind11   │
│  │ Web Routes ├─────────────►│
│  └────────────┘  ┌──────────┐│
│                  │C++ Game  ││
│                  │Engine Lib││
│                  └──────────┘│
└──────────────────────────────┘
```

The C++ game engine is compiled as a shared library (`.so`) and loaded into the FastAPI process via pybind11 bindings.

| Criterion                  | Assessment                                                                                                                                                                                        |
| -------------------------- | ------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| **Performance**            | Mixed. Direct function calls avoid serialization, but Python GIL contention is a major concern. The game loop must run in a separate thread, and all cross-boundary calls require GIL management. |
| **Development Difficulty** | High. pybind11 bindings are tedious to maintain. Debugging mixed Python/C++ is painful. Memory management across the boundary is error-prone.                                                     |
| **Deployment Complexity**  | Medium. Single container but complex build (Python + C++ compilation, matching ABI).                                                                                                              |
| **Fault Isolation**        | Poor. Segfault in C++ kills the entire FastAPI process. No independent restarts.                                                                                                                  |
| **Debugging**              | Poor. Mixed-language stack traces. Hard to profile.                                                                                                                                               |

### Option C: C++ Game Server with Embedded HTTP (Hybrid)

```
┌──────────────┐  HTTP (internal)  ┌──────────────┐
│   FastAPI    │◄─────────────────►│  C++ Game    │
│   :8000      │   Redis Pub/Sub   │  Server :9001│
└─────────────┘                    │  (uWS HTTP + │
                                   │   WebSocket) │
                                   └──────────────┘
```

Same as Option A, but the Game Server also exposes a small internal HTTP API (using uWebSockets' built-in HTTP) for synchronous queries (e.g., "get player count", "get world state for admin dashboard").

| Criterion                  | Assessment                                                                                       |
| -------------------------- | ------------------------------------------------------------------------------------------------ |
| **Performance**            | Excellent. Same as Option A, with bonus of direct HTTP for admin queries.                        |
| **Development Difficulty** | Low-Medium. Marginally more work than A to add HTTP routes.                                      |
| **Deployment Complexity**  | Low. Same as Option A.                                                                           |
| **Added Value**            | FastAPI can query game state synchronously for admin/monitoring endpoints without polling Redis. |

### Comparison Matrix

|                       | Option A (Redis) | Option B (pybind11) | Option C (Hybrid) |
| --------------------- | :--------------: | :-----------------: | :---------------: |
| Runtime Performance   |      ★★★★★       |        ★★★☆☆        |       ★★★★★       |
| Development Speed     |      ★★★★☆       |        ★★☆☆☆        |       ★★★★☆       |
| Deployment Simplicity |      ★★★★★       |        ★★★☆☆        |       ★★★★★       |
| Fault Isolation       |      ★★★★★       |        ★☆☆☆☆        |       ★★★★★       |
| Debugging Experience  |      ★★★★☆       |        ★★☆☆☆        |       ★★★★☆       |
| Future Extensibility  |      ★★★★★       |        ★★★☆☆        |       ★★★★★       |
| **Overall**           | **Recommended**  |   Not recommended   | Good alternative  |

**Recommendation:** Option A or C. Option B introduces significant complexity with no meaningful benefit for this use case. The real-time path (WebSocket) should be handled directly by the C++ server regardless — making FastAPI a relay would add latency and complexity.

---

## 4. Communication Protocol

### 4.1 Client → Game Server (WebSocket Messages)

All messages are JSON. Binary (MessagePack) can be adopted later if bandwidth becomes an issue.

```jsonc
// Joystick input (sent at ~15Hz from client, throttled)
{
  "t": "input",
  "seq": 1042,           // sequence number for ordering
  "dx": 0.7,             // normalized joystick X [-1, 1]
  "dy": -0.3             // normalized joystick Y [-1, 1]
}

// Interaction request
{
  "t": "interact",
  "action": "greet",
  "target": "abc123"     // target session_id (optional, nearest if omitted)
}

// Ping (keepalive)
{
  "t": "ping",
  "ts": 1700000000000
}
```

### 4.2 Game Server → Clients (WebSocket Messages)

```jsonc
// Full state snapshot (sent on join, then every ~5s as correction)
{
  "t": "snapshot",
  "tick": 48210,
  "players": {
    "session_a": { "x": 120.5, "y": 340.2, "sprite": 3, "name": "Alice", "state": "idle" },
    "session_b": { "x": 500.0, "y": 200.1, "sprite": 1, "name": "Bob", "state": "greeting" }
  }
}

// Delta update (sent every tick, only changed entities)
{
  "t": "delta",
  "tick": 48211,
  "u": {                                    // updated
    "session_a": { "x": 121.2, "y": 340.0 }
  },
  "e": {                                    // events
    "greet": [{ "from": "session_a", "to": "session_b" }]
  },
  "r": ["session_c"]                        // removed
}

// Pong
{
  "t": "pong",
  "ts": 1700000000000,
  "st": 1700000000005    // server time
}
```

### 4.3 Redis Pub/Sub Messages (FastAPI ↔ Game Server)

```jsonc
// Channel: gs:player_join
{
  "session_id": "abc123",
  "display_name": "Alice",
  "sprite_id": 3,
  "spawn_x": 100.0,      // optional, random if omitted
  "spawn_y": 200.0
}

// Channel: gs:player_leave
{
  "session_id": "abc123",
  "reason": "timeout"
}

// Channel: ws:log
{
  "event": "player_joined",
  "session_id": "abc123",
  "player_count": 42,
  "timestamp": 1700000000
}
```

### 4.4 Redis Key Schema

```
session:{session_id}        → Hash { token, created_at, last_seen, ip }
                              TTL: 4 hours

avatar:{session_id}         → Hash { display_name, sprite_id, color }
                              TTL: 4 hours

ws_token:{token}            → String session_id
                              TTL: 30 seconds (one-time use for WS upgrade)

world:config                → Hash { map_width, map_height, max_players, tick_rate }
                              No TTL

world:snapshot              → String (JSON blob of last full state)
                              TTL: 60 seconds (refreshed every 5s)

stats:player_count          → String (integer)
                              TTL: 10 seconds (refreshed each tick)
```

---

## 5. Deployment Strategy

### 5.1 Docker Compose

```yaml
# docker-compose.yml
version: "3.8"

services:
  nginx:
    image: nginx:alpine
    ports:
      - "80:80"
      - "443:443"
    volumes:
      - ./nginx/nginx.conf:/etc/nginx/nginx.conf:ro
      - ./nginx/certs:/etc/nginx/certs:ro
      - ./clients/dist:/usr/share/nginx/html:ro # built client files
    depends_on:
      - fastapi
      - gameserver
    restart: unless-stopped

  redis:
    image: redis:7-alpine
    command: redis-server --maxmemory 256mb --maxmemory-policy allkeys-lru
    volumes:
      - redis_data:/data
    restart: unless-stopped
    # No port exposure — internal network only

  fastapi:
    build:
      context: ./web_server
      dockerfile: Dockerfile
    environment:
      - REDIS_URL=redis://redis:6379
      - GAME_WS_URL=ws://gameserver:9001
      - SECRET_KEY=${SECRET_KEY}
    depends_on:
      - redis
    restart: unless-stopped

  gameserver:
    build:
      context: ./game_server
      dockerfile: Dockerfile
    environment:
      - REDIS_URL=redis://redis:6379
      - TICK_RATE=20
      - MAX_PLAYERS=200
      - MAP_WIDTH=2000
      - MAP_HEIGHT=1500
    depends_on:
      - redis
    restart: unless-stopped

volumes:
  redis_data:
```

### 5.2 Nginx Configuration

```nginx
upstream fastapi {
    server fastapi:8000;
}

upstream gameserver {
    server gameserver:9001;
}

server {
    listen 80;
    server_name _;

    # Static client files
    location / {
        root /usr/share/nginx/html;
        try_files $uri $uri/ /index.html;
    }

    # FastAPI REST endpoints
    location /api/ {
        proxy_pass http://fastapi;
        proxy_set_header Host $host;
        proxy_set_header X-Real-IP $remote_addr;
    }

    # Game WebSocket — direct to C++ server
    location /ws/game {
        proxy_pass http://gameserver;
        proxy_http_version 1.1;
        proxy_set_header Upgrade $http_upgrade;
        proxy_set_header Connection "upgrade";
        proxy_set_header Host $host;
        proxy_set_header X-Real-IP $remote_addr;
        proxy_read_timeout 3600s;
        proxy_send_timeout 3600s;
    }
}
```

### 5.3 Game Server Dockerfile

```dockerfile
# Multi-stage build
FROM ubuntu:22.04 AS builder

RUN apt-get update && apt-get install -y \
    g++ cmake make git \
    libssl-dev zlib1g-dev \
    && rm -rf /var/lib/apt/lists/*

WORKDIR /build

# Dependencies
RUN git clone --depth 1 https://github.com/uNetworking/uWebSockets.git && \
    cd uWebSockets && git submodule update --init --depth 1
RUN git clone --depth 1 https://github.com/nlohmann/json.git
RUN git clone --depth 1 https://github.com/skypjack/entt.git
RUN git clone --depth 1 https://github.com/sewenew/redis-plus-plus.git && \
    cd redis-plus-plus && mkdir build && cd build && \
    cmake -DCMAKE_BUILD_TYPE=Release .. && make -j$(nproc) && make install
RUN git clone --depth 1 https://github.com/redis/hiredis.git && \
    cd hiredis && make -j$(nproc) && make install

# Build game server
COPY . /build/game_server
WORKDIR /build/game_server
RUN mkdir build && cd build && \
    cmake -DCMAKE_BUILD_TYPE=Release .. && \
    make -j$(nproc)

# Runtime
FROM ubuntu:22.04
RUN apt-get update && apt-get install -y libssl3 && rm -rf /var/lib/apt/lists/*
COPY --from=builder /build/game_server/build/game_server /usr/local/bin/
COPY --from=builder /usr/local/lib/libredis++* /usr/local/lib/
COPY --from=builder /usr/local/lib/libhiredis* /usr/local/lib/
RUN ldconfig

EXPOSE 9001
CMD ["game_server"]
```

### 5.4 Directory Structure (Full Project)

```
project_root/
├── docker-compose.yml
├── nginx/
│   ├── nginx.conf
│   └── certs/
├── game_server/          # C++17
│   ├── CMakeLists.txt
│   ├── Dockerfile
│   ├── src/
│   └── tests/
├── web_server/           # FastAPI
│   ├── Dockerfile
│   ├── requirements.txt
│   ├── app/
│   │   ├── main.py
│   │   ├── routes/
│   │   ├── models/
│   │   └── services/
│   └── tests/
├── clients/
│   ├── phone/            # Mobile controller UI
│   │   ├── src/
│   │   └── package.json
│   └── wall/             # Media Wall renderer
│       ├── src/
│       └── package.json
└── docs/
    └── TECHNICAL_DESIGN.md
```

---

## 6. Library Selection

### C++ Game Server Libraries

| Library             | Purpose                 | Why This One                                                                                                             |
| ------------------- | ----------------------- | ------------------------------------------------------------------------------------------------------------------------ |
| **uWebSockets**     | WebSocket + HTTP server | Fastest C++ WS library. Built-in pub/sub topics. Single-threaded event loop ideal for game servers. Actively maintained. |
| **nlohmann/json**   | JSON serialization      | Developer-friendly API, header-only, excellent C++17 support. Performance is sufficient for 20 tick/s with <200 players. |
| **EnTT**            | Entity Component System | Header-only, very fast, well-documented. Keeps game logic clean and extensible. Industry standard for C++ ECS.           |
| **redis-plus-plus** | Redis client            | Modern C++17 wrapper over hiredis. Supports sync/async, pub/sub, pipelines.                                              |
| **hiredis**         | Redis C client (dep)    | Required by redis-plus-plus. Battle-tested.                                                                              |

### Future Optimization Path

If performance becomes a concern at >200 players:

1. Replace nlohmann/json with **rapidjson** or **simdjson** for parsing
2. Switch client protocol to **MessagePack** (msgpack-c) for smaller payloads
3. Add spatial hashing to limit broadcast scope (only send nearby entities)
4. Multi-thread with one uWS event loop per core, sharding by map region

---

## Appendix: Sequence Diagrams

### A. Player Join Flow

```
Phone           Nginx          FastAPI         Redis          GameServer
  │                │               │              │               │
  │──GET /─────────►               │              │               │
  │◄──QR Page──────│               │              │               │
  │                │               │              │               │
  │──POST /api/join►───────────────►              │               │
  │                │               │──SET session──►               │
  │                │               │──SET avatar───►               │
  │                │               │──SET ws_token─►               │
  │                │               │──PUB gs:join──►───────────────►
  │◄──{session_id, │               │              │               │
  │    ws_url,     │               │              │               │
  │    token}──────│               │              │               │
  │                │               │              │               │
  │──WS /ws/game?token=xxx────────────────────────────────────────►
  │                │               │              │◄──GET ws_token─┤
  │                │               │              │──session_id───►│
  │                │               │              │◄──DEL ws_token─┤
  │◄─────────────────────────────────── WS Upgrade ───────────────┤
  │◄─────────────────────────────────── snapshot ─────────────────┤
  │                │               │              │               │
```

### B. Game Tick Cycle

```
GameServer (every 50ms)
  │
  ├─ 1. Drain input queue
  │     └─ Apply joystick → Velocity components
  │
  ├─ 2. Run MovementSystem
  │     └─ Position += Velocity * dt, clamp to bounds
  │
  ├─ 3. Run InteractionSystem
  │     └─ Check proximity, process greet requests
  │
  ├─ 4. Run CleanupSystem
  │     └─ Expire greetings, remove disconnected entities
  │
  ├─ 5. Run BroadcastSystem
  │     ├─ Compute delta from last broadcast
  │     ├─ Serialize to JSON
  │     └─ Publish to "world" topic (uWS pub/sub)
  │
  └─ 6. (Every 5s) Snapshot to Redis
```
