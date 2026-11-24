#pragma once

#include "network/Packet.h"

#include <cstdint>
#include <string>

namespace network::packet::c2s::play {

/**
 * Client-to-server command completion request.
 * Mirrors net.minecraft.network.packet.c2s.play.RequestCommandCompletionsC2SPacket.
 */
class RequestCommandCompletionsC2SPacket final : public Packet {
public:
    std::int32_t completionId = 0;
    std::string partialCommand;

    void read(PacketByteBuf& buf) override;
    void write(PacketByteBuf& buf) const override;
    int getId() const override { return 0x06; }
};

} // namespace network::packet::c2s::play
