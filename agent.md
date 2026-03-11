# Game Engine Agent Guide

## Scope

- Work in this project for the C++ game server, simulation loop, binary protocol handling, and Redis-backed server coordination.
- Keep real-time gameplay authority here rather than in `web_server/` or the frontend clients.
- Prefer focused changes inside `game_server/` and treat `docs/` as the design source of truth for larger architecture work.

## Important Paths

- `game_engine/game_server/src/main.cpp` - process entrypoint, uWebSockets app, health endpoint, timer tick, and Redis subscription wiring.
- `game_engine/game_server/src/game/` - world state and fixed-timestep game loop.
- `game_engine/game_server/src/net/` - message type definitions, parsing, and snapshot or delta serialization.
- `game_engine/game_server/src/store/redis_store.*` - Redis token validation, avatar lookup, stats writes, publish, and subscribe behavior.
- `game_engine/game_server/src/ecs/` - ECS components and systems.
- `game_engine/game_server/proto/messages.proto` - canonical game transport schema for server and clients.
- `game_engine/docs/` - technical design, development plan, optimization notes, and build guidance.

## Service Contract

- This service owns the authoritative world state and the 20 Hz game tick.
- Clients connect directly to this server over WebSocket and exchange protobuf-framed binary messages.
- `web_server/` is responsible for HTTP flows and Redis-backed session creation, while this service consumes Redis state and Pub/Sub events.
- Redis key shapes and channel names are shared contracts and should remain compatible with the FastAPI side.

## Workflow

- Use `game_engine/game_server/CMakeLists.txt` and the Docker build as the baseline build definitions.
- Keep protocol, Redis, and game-loop changes tightly aligned because they interact on the hot path.
- When changing connection lifecycle behavior, review token consumption, avatar loading, entity creation, and disconnect logging together.
- When changing snapshot or delta logic, verify both message building and downstream client compatibility.

## Git Boundary

- `game_engine/` is already an independent Git repository.
- Keep commits scoped to this directory and do not mix them with root, backend, or frontend work.
- Do not treat this repo as part of the deploy or streaming Git scope.
