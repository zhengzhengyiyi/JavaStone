#pragma once

#include "network/Packet.h"

namespace network::packet::s2c::play {

// Java OpenWrittenBookS2CPacket (1.14.4 id 0x0D equivalent — private id
// 0x91 here): the server tells the client to open the read-only
// BookScreen for the written_book in the given hand. Sent by
// ServerPlayerEntity.openEditBookScreen after WrittenBookItem.use.
class OpenWrittenBookS2CPacket final : public Packet {
public:
    int hand = 0; // 0 = main hand, 1 = off hand

    void read(PacketByteBuf& buf) override;
    void write(PacketByteBuf& buf) const override;
    int getId() const override { return 0x91; }
};

} // namespace network::packet::s2c::play
