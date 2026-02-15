#pragma once

#include "../core/types.hpp"
#include <nlohmann/json.hpp>

#include <string>
#include <string_view>
#include <optional>
#include <cstdint>

// ── Message type IDs ─────────────────────────────────────────────────

enum class MsgType : uint8_t {
    // Client -> Server
    Input    = 0x01,
    Interact = 0x02,
    Ping     = 0x03,

    // Server -> Client
    Snapshot = 0x80,
    Delta    = 0x81,
    Pong     = 0x82,
    Event    = 0x83,
};

// ── Parsed client messages ───────────────────────────────────────────

struct InputMsg {
    uint32_t seq;
    float dx, dy;
};

struct InteractMsg {
    std::string action;
    std::string target;
};

struct PingMsg {
    uint64_t timestamp;
};

// ── Protocol functions ───────────────────────────────────────────────

namespace protocol {

// Inspect message type from raw binary data
std::optional<MsgType> getType(std::string_view data);

// Parse client messages (returns nullopt on malformed data)
std::optional<InputMsg>    parseInput(std::string_view data);
std::optional<InteractMsg> parseInteract(std::string_view data);
std::optional<PingMsg>     parsePing(std::string_view data);

// Parse input into existing msg object (A4: zero-copy reuse)
bool parseInputInto(std::string_view data, InputMsg& out);

// Build server messages (returns binary string: [type][protobuf])
std::string buildSnapshot(const WorldSnapshot& snapshot);
std::string buildPong(uint64_t client_ts, uint64_t server_ts);
std::string buildEvent(const std::string& type, const nlohmann::json& data);

// In-place variant — writes into existing buffer (A1+A3: reuses capacity)
void buildSnapshotInto(const WorldSnapshot& snapshot, std::string& out);

// Delta compression (A2): only changed + removed entities
void buildDeltaInto(Tick tick,
                    const std::vector<PlayerSnapshot>& updated,
                    const std::vector<std::string>& removed,
                    std::string& out);

} // namespace protocol
