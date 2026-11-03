#pragma once

#include "network/Packet.h"

#include <cstdint>

namespace network::packet::c2s::play {

/**
 * Player Action packet (client to server)
 * Following Java's PlayerActionC2SPacket
 * Used for block breaking, dropping items, etc.
 */
class PlayerActionC2SPacket : public Packet {
public:
    enum class Action {
        START_DESTROY_BLOCK = 0,
        ABORT_DESTROY_BLOCK = 1,
        STOP_DESTROY_BLOCK = 2,
        DROP_ALL_ITEMS = 3,
        DROP_ITEM = 4,
        RELEASE_USE_ITEM = 5,
        SWAP_HELD_ITEMS = 6
    };

    Action action = Action::START_DESTROY_BLOCK;
    int blockX = 0;
    int blockY = 0;
    int blockZ = 0;
    int direction = 0; // Direction enum

    int getId() const override { return 0x1A; }
    void read(PacketByteBuf& buf) override;
    void write(PacketByteBuf& buf) const override;
};

} // namespace network::packet::c2s::play
