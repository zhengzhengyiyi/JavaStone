#pragma once

#include "network/Packet.h"

#include <string>

namespace network::packet {

/**
 * Disconnect packet carrying a text reason. Used by the Java translator for
 * both login and play disconnects; incoming packets do not use getId().
 */
class DisconnectS2CPacket final : public Packet {
public:
    std::string reason;

    void read(PacketByteBuf& buf) override;
    void write(PacketByteBuf& buf) const override;
    int getId() const override { return 0x1A; }
};

} // namespace network::packet
