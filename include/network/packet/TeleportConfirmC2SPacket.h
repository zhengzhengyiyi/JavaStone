#pragma once

#include "network/Packet.h"

#include <cstdint>

namespace network::packet::c2s::play {

class TeleportConfirmC2SPacket final : public Packet {
public:
    std::int32_t teleportId = 0;

    int getId() const override { return 0x00; }
    void read(PacketByteBuf& buf) override;
    void write(PacketByteBuf& buf) const override;
};

} // namespace network::packet::c2s::play