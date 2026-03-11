#include "socket_policy.hpp"

bool shouldProcessClientMessage(SocketRole role, MsgType type) {
    if (role == SocketRole::Display) {
        return type == MsgType::Ping;
    }

    switch (type) {
        case MsgType::Input:
        case MsgType::Interact:
        case MsgType::Ping:
            return true;
        default:
            return false;
    }
}
