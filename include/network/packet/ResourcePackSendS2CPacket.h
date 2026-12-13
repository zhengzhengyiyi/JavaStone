#pragma once

#include "network/Packet.h"

#include <string>

namespace network::packet::s2c::play {

// Java ResourcePackSendS2CPacket (clientbound 0x36).
class ResourcePackSendS2CPacket final : public Packet {
public:
    std::string url;
    std::string hash;

    int getId() const override { return 0x36; }
    void read(PacketByteBuf& buf) override;
    void write(PacketByteBuf& buf) const override;
};

} // namespace network::packet::s2c::play
