#include "test_utils.hpp"

#include "../src/net/protocol.hpp"
#include "messages.pb.h"

#include <nlohmann/json.hpp>

namespace {

std::string packClientMessage(MsgType type, const google::protobuf::MessageLite& message) {
    std::string buffer;
    buffer.resize(1 + message.ByteSizeLong());
    buffer[0] = static_cast<char>(type);
    message.SerializeWithCachedSizesToArray(reinterpret_cast<uint8_t*>(&buffer[1]));
    return buffer;
}

void test_parse_input_variants() {
    game::InputMessage input;
    input.set_seq(9);
    input.set_dx(0.5f);
    input.set_dy(-0.25f);

    auto buffer = packClientMessage(MsgType::Input, input);
    auto parsed = protocol::parseInput(buffer);
    require(parsed.has_value(), "parseInput should decode a valid message");
    require(parsed->seq == 9, "sequence number should round-trip");
    requireNear(parsed->dx, 0.5f, 0.0001f, "dx should round-trip");
    requireNear(parsed->dy, -0.25f, 0.0001f, "dy should round-trip");

    InputMsg reusable{};
    require(protocol::parseInputInto(buffer, reusable), "parseInputInto should succeed");
    require(reusable.seq == 9, "reusable parse target should be updated");
}

void test_build_snapshot_and_delta_frames() {
    WorldSnapshot worldSnapshot{42, {{"alpha", 10.0f, 20.0f, 7, "Alpha", PlayerState::Moving}}};
    auto snapshotFrame = protocol::buildSnapshot(worldSnapshot);

    auto type = protocol::getType(snapshotFrame);
    require(type && *type == MsgType::Snapshot, "snapshot frame should use snapshot type byte");

    game::WorldSnapshot snapshotPb;
    require(
        snapshotPb.ParseFromArray(snapshotFrame.data() + 1, static_cast<int>(snapshotFrame.size() - 1)),
        "snapshot payload should parse as protobuf"
    );
    require(snapshotPb.tick() == 42, "snapshot tick should match");
    require(snapshotPb.players_size() == 1, "snapshot should contain one player");
    require(snapshotPb.players(0).session_id() == "alpha", "snapshot player id should match");

    std::string deltaFrame;
    protocol::buildDeltaInto(99, worldSnapshot.players, {"beta"}, deltaFrame);
    auto deltaType = protocol::getType(deltaFrame);
    require(deltaType && *deltaType == MsgType::Delta, "delta frame should use delta type byte");

    game::DeltaUpdate deltaPb;
    require(
        deltaPb.ParseFromArray(deltaFrame.data() + 1, static_cast<int>(deltaFrame.size() - 1)),
        "delta payload should parse as protobuf"
    );
    require(deltaPb.tick() == 99, "delta tick should match");
    require(deltaPb.updated_size() == 1, "delta should contain one updated player");
    require(deltaPb.removed_size() == 1 && deltaPb.removed(0) == "beta", "delta should contain removed session id");
}

void test_build_event_and_pong_frames() {
    auto pongFrame = protocol::buildPong(10, 20);
    auto pongType = protocol::getType(pongFrame);
    require(pongType && *pongType == MsgType::Pong, "pong frame should use pong type byte");

    game::PongMessage pongPb;
    require(
        pongPb.ParseFromArray(pongFrame.data() + 1, static_cast<int>(pongFrame.size() - 1)),
        "pong payload should parse as protobuf"
    );
    require(pongPb.client_ts() == 10, "pong client ts should match");
    require(pongPb.server_ts() == 20, "pong server ts should match");

    auto eventFrame = protocol::buildEvent("joined", nlohmann::json{{"session_id", "alpha"}});
    auto eventType = protocol::getType(eventFrame);
    require(eventType && *eventType == MsgType::Event, "event frame should use event type byte");

    game::EventMessage eventPb;
    require(
        eventPb.ParseFromArray(eventFrame.data() + 1, static_cast<int>(eventFrame.size() - 1)),
        "event payload should parse as protobuf"
    );
    require(eventPb.type() == "joined", "event type should round-trip");
    require(eventPb.data() == "{\"session_id\":\"alpha\"}", "event payload should contain JSON bytes");
}

}

void run_protocol_tests() {
    test_parse_input_variants();
    test_build_snapshot_and_delta_frames();
    test_build_event_and_pong_frames();
}
