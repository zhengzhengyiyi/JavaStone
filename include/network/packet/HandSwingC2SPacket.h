#pragma once

#include "network/Packet.h"

#include <cstdint>

namespace network::packet::c2s::play {

// Java HandSwingC2SPacket (serverbound 0x2A): sent on every arm swing —
// attacking, using an item, and starting to dig.
class HandSwingC2SPacket final : public Packet {
public:
    std::int32_t hand = 0; // Hand enum: 0 = main hand, 1 = off hand

    int getId() const override { return 0x2A; }
    void read(PacketByteBuf& buf) override;
    void write(PacketByteBuf& buf) const override;
};

} // namespace network::packet::c2s::play
