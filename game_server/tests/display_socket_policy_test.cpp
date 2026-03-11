#include "test_utils.hpp"

#include "../src/net/socket_policy.hpp"

void run_display_socket_policy_tests() {
    require(shouldProcessClientMessage(SocketRole::Player, MsgType::Input),
            "player socket should accept input messages");
    require(shouldProcessClientMessage(SocketRole::Player, MsgType::Interact),
            "player socket should accept interact messages");
    require(shouldProcessClientMessage(SocketRole::Player, MsgType::Ping),
            "player socket should accept ping messages");

    require(!shouldProcessClientMessage(SocketRole::Player, MsgType::Snapshot),
            "player socket should reject server snapshot messages from clients");
    require(!shouldProcessClientMessage(SocketRole::Player, MsgType::Delta),
            "player socket should reject server delta messages from clients");

    require(shouldProcessClientMessage(SocketRole::Display, MsgType::Ping),
            "display socket should accept ping messages");
    require(!shouldProcessClientMessage(SocketRole::Display, MsgType::Input),
            "display socket should reject gameplay input messages");
    require(!shouldProcessClientMessage(SocketRole::Display, MsgType::Interact),
            "display socket should reject interaction messages");
}
