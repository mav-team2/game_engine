# Metaverse Game Server - Project Context

## Overview

Web-based multiplayer metaverse game on a Media Wall. Users join via QR code on mobile phones (controller), avatars rendered on a large display.

## Architecture Decision: Option A (Independent Processes + Redis)

- **C++ Game Server** (port 9001): Handles WebSocket connections directly, game loop, ECS state management
- **FastAPI Web Server** (port 8000): Session/auth, avatar creation, REST API
- **Redis** (port 6379): Shared state (sessions, avatars), Pub/Sub for cross-service events
- **Nginx**: Reverse proxy routing `/api/*` → FastAPI, `/ws/game` → Game Server

## Tech Stack

- **Game Server:** C++17, uWebSockets, EnTT (ECS), protobuf, nlohmann/json (Redis JSON only), redis-plus-plus
- **Web Server:** FastAPI (Python)
- **Clients:** TypeScript, Pixi.js
- **Infra:** Docker Compose, single on-premise server

## Key Design Patterns

- **ECS** (Entity Component System) via EnTT for game entities
- **Fixed-timestep game loop** at 20 ticks/sec (50ms), driven by uWS timer
- **Binary protocol**: Protocol Buffers over WebSocket (`[1 byte MsgType][protobuf payload]`)
- **Proto schema**: `game_server/proto/messages.proto` — compiled via `protoc` to C++ (server) and TypeScript (clients)
- Clients connect WebSocket **directly to C++ game server** (not relayed through FastAPI)
- Redis Pub/Sub for FastAPI → Game Server events (player_join, player_leave)

## Project Structure

```
game_server/     - C++17 game engine (this is the primary focus)
web_server/      - FastAPI backend
clients/phone/   - Mobile controller UI
clients/wall/    - Media Wall renderer
nginx/           - Reverse proxy config
docs/            - Design documents
```

## Build

```bash
# Docker (primary)
docker compose up --build

# Local C++ build (requires deps installed)
cd game_server && cmake -B build && cmake --build build
```

## Redis Key Schema

- `session:{id}` → Hash (TTL 4h)
- `avatar:{id}` → Hash (TTL 4h)
- `ws_token:{token}` → String session_id (TTL 30s, one-time)
- `world:snapshot` → JSON blob (TTL 60s)
- `stats:player_count` → integer (TTL 10s)

## Redis Pub/Sub Channels

- `gs:player_join` - FastAPI → Game Server
- `gs:player_leave` - FastAPI → Game Server
- `ws:log` - Game Server → FastAPI
