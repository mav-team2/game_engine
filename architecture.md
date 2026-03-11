# Game Engine Architecture

## Runtime Role

`game_engine/` contains the authoritative multiplayer server for the SKKU game. It accepts WebSocket connections, runs the fixed-timestep simulation, and broadcasts world updates to connected clients.

## Core Runtime Flow

- `game_engine/game_server/src/main.cpp` boots config, Redis access, the game loop, the WebSocket endpoint, and the `/health` route.
- A background Redis subscriber listens for `gs:player_join` and `gs:player_leave` and converts those messages into queued game events.
- The uWebSockets timer drives the game loop at 20 Hz.
- Each tick updates world state, builds either a full snapshot or delta payload, and publishes it to subscribed clients.

## Main Subsystems

- `game_engine/game_server/src/game/`
  - owns `GameLoop` and `World`
  - applies queued inputs, interactions, and external events
- `game_engine/game_server/src/ecs/`
  - defines entity data and systems that mutate world state
- `game_engine/game_server/src/net/`
  - maps raw frames to `MsgType`
  - parses input, interaction, and ping messages
  - serializes snapshots, deltas, pong messages, and events
- `game_engine/game_server/src/store/redis_store.*`
  - consumes one-time tokens
  - loads avatar data
  - publishes server-side events and writes periodic stats

## Integration Boundaries

- `web_server/` creates sessions, avatars, and one-time tokens in Redis.
- This server validates those tokens during WebSocket upgrade and uses Redis avatar data when a player connects.
- Redis Pub/Sub bridges HTTP-side lifecycle events into the running simulation.
- TypeScript clients depend on the same protobuf schema and MsgType framing contract.

## Verification Focus

- For networking changes, verify upgrade auth, frame parsing, and outgoing message construction together.
- For gameplay changes, verify tick-driven state updates and broadcast timing together.
- For Redis changes, verify key compatibility and Pub/Sub message shape against the FastAPI contract.
- For build changes, verify both local CMake and containerized build paths when possible.
