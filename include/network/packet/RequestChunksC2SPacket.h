#pragma once

#include "network/Packet.h"

namespace network::packet::c2s::play {

class RequestChunksC2SPacket final : public Packet {
public:
    double x = 0.0;
    double z = 0.0;
    int viewDistance = 0;

    void read(PacketByteBuf& buf) override;
    void write(PacketByteBuf& buf) const override;
    int getId() const override { return 0x18; }
};

}