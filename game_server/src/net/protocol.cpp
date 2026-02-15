#include "protocol.hpp"
#include "messages.pb.h"

namespace protocol {

// ── Helpers ──────────────────────────────────────────────────────────

// Payload starts at byte 1 (byte 0 is MsgType)
static inline const uint8_t* payloadPtr(std::string_view data) {
    return reinterpret_cast<const uint8_t*>(data.data() + 1);
}

static inline size_t payloadSize(std::string_view data) {
    return data.size() - 1;
}

// Write [MsgType byte][serialized protobuf] into output buffer
static void packInto(MsgType type,
                     const google::protobuf::MessageLite& msg,
                     std::string& out) {
    size_t msg_size = msg.ByteSizeLong();
    out.resize(1 + msg_size);
    out[0] = static_cast<char>(type);
    msg.SerializeWithCachedSizesToArray(
        reinterpret_cast<uint8_t*>(&out[1]));
}

static std::string pack(MsgType type,
                         const google::protobuf::MessageLite& msg) {
    std::string result;
    packInto(type, msg, result);
    return result;
}

// Map internal PlayerState enum → protobuf enum
static game::PlayerStateEnum toProtoState(PlayerState s) {
    switch (s) {
        case PlayerState::Moving:   return game::WALKING;
        case PlayerState::Greeting: return game::GREETING;
        default:                    return game::IDLE;
    }
}

// Fill a protobuf PlayerState from a PlayerSnapshot
static void fillPlayerState(game::PlayerState* ps, const PlayerSnapshot& p) {
    ps->set_session_id(p.session_id);
    ps->set_x(p.x);
    ps->set_y(p.y);
    ps->set_sprite_id(p.sprite_id);
    ps->set_display_name(p.display_name);
    ps->set_state(toProtoState(p.state));
}

// ── Parsing ──────────────────────────────────────────────────────────

std::optional<MsgType> getType(std::string_view data) {
    if (data.empty()) return std::nullopt;
    auto byte = static_cast<uint8_t>(data[0]);
    switch (byte) {
        case 0x01: case 0x02: case 0x03:
        case 0x80: case 0x81: case 0x82: case 0x83:
            return static_cast<MsgType>(byte);
        default:
            return std::nullopt;
    }
}

std::optional<InputMsg> parseInput(std::string_view data) {
    if (data.size() < 2) return std::nullopt;
    game::InputMessage pb;
    if (!pb.ParseFromArray(payloadPtr(data), static_cast<int>(payloadSize(data)))) {
        return std::nullopt;
    }
    return InputMsg{pb.seq(), pb.dx(), pb.dy()};
}

bool parseInputInto(std::string_view data, InputMsg& out) {
    if (data.size() < 2) return false;
    game::InputMessage pb;
    if (!pb.ParseFromArray(payloadPtr(data), static_cast<int>(payloadSize(data)))) {
        return false;
    }
    out.seq = pb.seq();
    out.dx  = pb.dx();
    out.dy  = pb.dy();
    return true;
}

std::optional<InteractMsg> parseInteract(std::string_view data) {
    if (data.size() < 2) return std::nullopt;
    game::InteractMessage pb;
    if (!pb.ParseFromArray(payloadPtr(data), static_cast<int>(payloadSize(data)))) {
        return std::nullopt;
    }
    return InteractMsg{pb.action(), pb.target()};
}

std::optional<PingMsg> parsePing(std::string_view data) {
    if (data.size() < 2) return std::nullopt;
    game::PingMessage pb;
    if (!pb.ParseFromArray(payloadPtr(data), static_cast<int>(payloadSize(data)))) {
        return std::nullopt;
    }
    return PingMsg{pb.timestamp()};
}

// ── Building ─────────────────────────────────────────────────────────

std::string buildSnapshot(const WorldSnapshot& snapshot) {
    std::string out;
    buildSnapshotInto(snapshot, out);
    return out;
}

void buildSnapshotInto(const WorldSnapshot& snapshot, std::string& out) {
    game::WorldSnapshot pb;
    pb.set_tick(snapshot.tick);

    // Reserve space for players to avoid repeated reallocation
    pb.mutable_players()->Reserve(static_cast<int>(snapshot.players.size()));

    for (const auto& p : snapshot.players) {
        fillPlayerState(pb.add_players(), p);
    }

    packInto(MsgType::Snapshot, pb, out);
}

void buildDeltaInto(Tick tick,
                    const std::vector<PlayerSnapshot>& updated,
                    const std::vector<std::string>& removed,
                    std::string& out) {
    game::DeltaUpdate pb;
    pb.set_tick(tick);

    pb.mutable_updated()->Reserve(static_cast<int>(updated.size()));
    for (const auto& p : updated) {
        fillPlayerState(pb.add_updated(), p);
    }

    pb.mutable_removed()->Reserve(static_cast<int>(removed.size()));
    for (const auto& sid : removed) {
        pb.add_removed(sid);
    }

    packInto(MsgType::Delta, pb, out);
}

std::string buildPong(uint64_t client_ts, uint64_t server_ts) {
    game::PongMessage pb;
    pb.set_client_ts(client_ts);
    pb.set_server_ts(server_ts);
    return pack(MsgType::Pong, pb);
}

std::string buildEvent(const std::string& type, const nlohmann::json& data) {
    game::EventMessage pb;
    pb.set_type(type);
    // Serialize the JSON data to a binary string (stored as bytes in protobuf)
    auto dumped = data.dump();
    pb.set_data(dumped.data(), dumped.size());
    return pack(MsgType::Event, pb);
}

} // namespace protocol
