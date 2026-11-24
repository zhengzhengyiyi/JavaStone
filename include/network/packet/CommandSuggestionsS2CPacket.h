#pragma once

#include "network/Packet.h"

#include <cstdint>
#include <string>
#include <vector>

namespace network::packet::s2c::play {

/**
 * Server-to-client command suggestions packet.
 * Mirrors net.minecraft.network.packet.s2c.play.CommandSuggestionsS2CPacket;
 * tooltips are not modeled client-side.
 */
class CommandSuggestionsS2CPacket final : public Packet {
public:
    std::int32_t completionId = 0;
    std::int32_t start = 0;
    std::int32_t length = 0;
    std::vector<std::string> suggestions;

    void read(PacketByteBuf& buf) override;
    void write(PacketByteBuf& buf) const override;
    int getId() const override { return 0x10; }
};

} // namespace network::packet::s2c::play
