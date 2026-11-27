#pragma once

#include "network/Packet.h"

namespace network::packet::c2s::play {

// Java UpdateSignC2SPacket (serverbound 0x29): sign text editor submission.
class UpdateSignC2SPacket final : public Packet {
public:
    long blockPosLong = 0;
    std::string line0;
    std::string line1;
    std::string line2;
    std::string line3;

    int getId() const override { return 0x29; }
    void read(PacketByteBuf& buf) override;
    void write(PacketByteBuf& buf) const override;
};

} // namespace network::packet::c2s::play
