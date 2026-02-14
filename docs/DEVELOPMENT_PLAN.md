# Development Plan: C++ Game Server

## Phase 1: Core Foundation (Current)
### ECS Structure
Using **EnTT** (header-only, C++17) for Entity Component System.

**Components:**
| Component | Fields | Purpose |
|-----------|--------|---------|
| `CPosition` | `float x, y` | World position |
| `CVelocity` | `float dx, dy` | Current velocity |
| `CAvatar` | `session_id, display_name, sprite_id` | Player identity |
| `CNetSession` | `void* ws` | WebSocket handle (opaque) |
| `CInput` | `float dx, dy; uint32_t last_seq` | Latest joystick state |
| `CGreeting` | `SessionId target; float remaining` | Active greeting |
| `CMarkedForRemoval` | (tag) | Pending deletion |

**Systems (executed each tick in order):**
1. `applyInput` — Map joystick input to velocity
2. `movement` — Integrate velocity, clamp to map bounds
3. `greetingTimer` — Decrement greeting durations, remove expired
4. `processInteractions` — Handle queued greeting requests
5. `cleanup` — Destroy entities marked for removal

### Game Loop
- Fixed 50ms tick (20Hz), driven by uWS `us_timer_t`
- Single-threaded: uWS event loop handles both network I/O and game ticks
- Redis subscriber runs on a separate thread, pushes events via mutex-protected queue

### Binary Protocol (MessagePack)
Wire format: `[1 byte MsgType][msgpack-encoded payload]`

**Client → Server:**
```
INPUT (0x01):    { s: seq, dx: float, dy: float }
INTERACT (0x02): { a: action, t: target_session_id }
PING (0x03):     { ts: timestamp_ms }
```

**Server → Client:**
```
SNAPSHOT (0x80): { t: tick, p: { session_id: {x,y,sp,n,st}, ... } }
PONG (0x82):     { ts: client_ts, st: server_ts }
EVENT (0x83):    { type: string, data: {...} }
```

### API Contracts

**WebSocket Upgrade:**
```
GET /ws/game?token=<one-time-token>
→ 101 Upgrade (success) | 401 Unauthorized | 503 Server Full
```

**Redis Pub/Sub Messages:**
```json
// gs:player_join
{ "session_id": "abc", "display_name": "Alice", "sprite_id": 3, "spawn_x": 100, "spawn_y": 200 }

// gs:player_leave
{ "session_id": "abc" }

// ws:log
{ "event": "player_joined", "session_id": "abc", "player_count": 42, "timestamp": 1700000000 }
```

## Phase 2: FastAPI Web Server
- POST `/api/join` — Create session + avatar, store in Redis, return ws_token
- GET `/api/status` — Player count, server health
- Session management with browser cookies
- QR code generation for join URL

## Phase 3: Clients
- **Phone client:** Joystick (nipple.js), interaction buttons, WebSocket to game server
- **Wall client:** Pixi.js renderer, subscribes to world state, interpolates at 60fps

## Phase 4: Polish
- Spatial hashing for interaction radius checks
- Delta compression (only send changed entities)
- NPC system, random interactive objects
- Admin dashboard

## Dependencies
| Library | Version | Type | Purpose |
|---------|---------|------|---------|
| uWebSockets | v20.64.0 | C (compiled) | WebSocket + HTTP server |
| uSockets | v0.8.8 | C (compiled) | Network layer for uWS |
| EnTT | v3.13.2 | Header-only | Entity Component System |
| nlohmann/json | v3.11.3 | Header-only | JSON + MessagePack serialization |
| hiredis | v1.2.0 | C (compiled) | Redis client (low-level) |
| redis-plus-plus | 1.3.12 | C++ (compiled) | Redis client (high-level wrapper) |
