#pragma once

#include "network/Packet.h"

namespace network::packet::c2s::play {

class UpdateSelectedSlotC2SPacket final : public Packet {
public:
    int selectedSlot = 0;

    int getId() const override { return 0x21; }
    void read(PacketByteBuf& buf) override;
    void write(PacketByteBuf& buf) const override;
};

} // namespace network::packet::c2s::play