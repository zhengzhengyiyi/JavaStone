#pragma once

#include "network/Packet.h"

namespace network::packet::c2s::play {

// Private-protocol: click one of the three enchanting-table offers
// (Java EnchantingTableContainer.onButtonClick / ClickButtonC2SPacket).
class EnchantItemC2SPacket final : public Packet {
public:
    int buttonIndex = -1; // 0..2

    void read(PacketByteBuf& buf) override;
    void write(PacketByteBuf& buf) const override;
    int getId() const override { return 0x87; }
};

} // namespace network::packet::c2s::play
