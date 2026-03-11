#pragma once

#include "protocol.hpp"

enum class SocketRole : uint8_t {
    Player,
    Display,
};

bool shouldProcessClientMessage(SocketRole role, MsgType type);
