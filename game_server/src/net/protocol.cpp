#include "protocol.hpp"

namespace protocol {

// ── Helpers ──────────────────────────────────────────────────────────

static nlohmann::json decodePayload(std::string_view data) {
    if (data.size() < 2) return nlohmann::json();
    auto begin = reinterpret_cast<const uint8_t*>(data.data() + 1);
    auto end   = begin + (data.size() - 1);
    return nlohmann::json::from_msgpack(begin, end, true, false);
}

static std::string packMessage(MsgType type, const nlohmann::json& j) {
    auto packed = nlohmann::json::to_msgpack(j);
    std::string result;
    result.reserve(1 + packed.size());
    result.push_back(static_cast<char>(type));
    result.append(reinterpret_cast<const char*>(packed.data()), packed.size());
    return result;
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
    try {
        auto j = decodePayload(data);
        if (j.is_null()) return std::nullopt;
        return InputMsg{
            j.value("s",  uint32_t(0)),
            j.value("dx", 0.0f),
            j.value("dy", 0.0f)
        };
    } catch (...) {
        return std::nullopt;
    }
}

std::optional<InteractMsg> parseInteract(std::string_view data) {
    try {
        auto j = decodePayload(data);
        if (j.is_null()) return std::nullopt;
        return InteractMsg{
            j.value("a", std::string{}),
            j.value("t", std::string{})
        };
    } catch (...) {
        return std::nullopt;
    }
}

std::optional<PingMsg> parsePing(std::string_view data) {
    try {
        auto j = decodePayload(data);
        if (j.is_null()) return std::nullopt;
        return PingMsg{j.value("ts", uint64_t(0))};
    } catch (...) {
        return std::nullopt;
    }
}

// ── Building ─────────────────────────────────────────────────────────

std::string buildSnapshot(const WorldSnapshot& snapshot) {
    nlohmann::json j;
    j["t"] = snapshot.tick;

    nlohmann::json players = nlohmann::json::object();
    for (const auto& p : snapshot.players) {
        players[p.session_id] = {
            {"x",  p.x},
            {"y",  p.y},
            {"sp", p.sprite_id},
            {"n",  p.display_name},
            {"st", static_cast<uint8_t>(p.state)}
        };
    }
    j["p"] = players;

    return packMessage(MsgType::Snapshot, j);
}

std::string buildPong(uint64_t client_ts, uint64_t server_ts) {
    nlohmann::json j;
    j["ts"] = client_ts;
    j["st"] = server_ts;
    return packMessage(MsgType::Pong, j);
}

std::string buildEvent(const std::string& type, const nlohmann::json& data) {
    nlohmann::json j;
    j["type"] = type;
    j["data"] = data;
    return packMessage(MsgType::Event, j);
}

} // namespace protocol
