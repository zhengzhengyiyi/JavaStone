#pragma once

#include "network/Packet.h"

#include <cstdint>
#include <string>

namespace network::packet::s2c::play {

/**
 * Server-to-client game join packet
 * Mirrors net.minecraft.network.packet.s2c.play.GameJoinS2CPacket
 */
class GameJoinS2CPacket final : public Packet {
public:
    std::int32_t entityId = 0;
    std::int32_t gameMode = 0;
    std::int64_t worldSeed = 0;
    std::string dimensionType;
    std::int8_t maxPlayers = 0;
    std::string levelType;
    std::int32_t viewDistance = 2;
    bool reducedDebugInfo = false;
    bool enableRespawnScreen = true;

    void read(PacketByteBuf& buf) override;
    void write(PacketByteBuf& buf) const override;
    int getId() const override { return 0x26; }
};

} // namespace network::packet::s2c::play
