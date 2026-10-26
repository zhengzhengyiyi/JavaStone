#pragma once

#include "network/Packet.h"

#include <string>

namespace network::packet::c2s::play {

/**
 * Client-to-server chat message packet (used for commands)
 * Mirrors net.minecraft.network.packet.c2s.play.ChatMessageC2SPacket
 */
class ChatMessageC2SPacket final : public Packet {
public:
    std::string chatMessage;

    void read(PacketByteBuf& buf) override;
    void write(PacketByteBuf& buf) const override;
    int getId() const override { return 0x03; }
};

} // namespace network::packet::c2s::play
