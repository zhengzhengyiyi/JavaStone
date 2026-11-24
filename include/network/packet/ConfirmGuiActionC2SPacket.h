#pragma once

#include "network/Packet.h"

#include <cstdint>

namespace network::packet::c2s::play {

/**
 * Confirm GUI action (client to server).
 * Echoed back when the server sends ConfirmGuiActionS2CPacket; the Java
 * translator encodes it as Java ConfirmGuiActionC2SPacket (0x07).
 */
class ConfirmGuiActionC2SPacket final : public Packet {
public:
    int windowId = 0;
    std::int16_t actionId = 0;
    bool accepted = false;

    int getId() const override { return 0x89; }
    void read(PacketByteBuf&) override {}
    void write(PacketByteBuf& buf) const override;
};

} // namespace network::packet::c2s::play
