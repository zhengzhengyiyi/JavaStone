#pragma once

#include "network/Packet.h"

#include <string>

namespace network::packet::s2c::play {

/**
 * Server-to-client chat message packet
 * Mirrors net.minecraft.network.packet.s2c.play.ChatMessageS2CPacket
 */
class ChatMessageS2CPacket final : public Packet {
public:
    std::string message;
    // Original Java text-component JSON, when the server sent one. Kept so
    // the client can preserve click events instead of only flattened text.
    std::string componentJson;
    std::int32_t type = 0;

    void read(PacketByteBuf& buf) override;
    void write(PacketByteBuf& buf) const override;
    int getId() const override { return 0x0E; }
    // Java GameMessageS2CPacket.isWritingErrorSkippable -> true.
    bool isWritingErrorSkippable() const override { return true; }
};

} // namespace network::packet::s2c::play
