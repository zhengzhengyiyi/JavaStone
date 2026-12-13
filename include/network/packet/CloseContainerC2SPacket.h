#pragma once

#include "network/Packet.h"

namespace network::packet::c2s::play {

/**
 * Close Container packet (client to server)
 * Private extension: tells the server the chest GUI was closed.
 */
class CloseContainerC2SPacket final : public Packet {
public:
    // Screen-handler sync id carried into Java GuiCloseC2SPacket (0x0A).
    // The vanilla server ignores it, but it is echoed for parity.
    int syncId = 0;

    int getId() const override { return 0x81; }
    void read(PacketByteBuf&) override {}
    void write(PacketByteBuf&) const override {}
};

} // namespace network::packet::c2s::play
