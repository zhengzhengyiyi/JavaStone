#pragma once

#include "network/Packet.h"

namespace network::packet::s2c::play {

class GameStateChangeS2CPacket final : public Packet {
public:
    std::uint8_t reason = 0;
    float value = 0.0f;

    void read(PacketByteBuf& buf) override;
    void write(PacketByteBuf& buf) const override;
    int getId() const override { return 0x1E; }
};

} // namespace network::packet::s2c::play