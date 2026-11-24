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
    // world::Dimension ordinal carried by Java translators; the local codec
    // does not serialize this field.
    std::int32_t dimension = 0;
    bool reducedDebugInfo = false;
    bool enableRespawnScreen = true;

    // Spawn position the client should place the player at on join. (This is
    // part of our simplified C++<->C++ protocol; the real Java protocol sends
    // spawn via separate packets, but we only need two ends of this code to
    // agree.)
    double spawnX = 0.0;
    double spawnY = 80.0;
    double spawnZ = 0.0;
    float spawnYaw = 0.0f;
    float spawnPitch = 0.0f;
    std::string levelName;

    void read(PacketByteBuf& buf) override;
    void write(PacketByteBuf& buf) const override;
    int getId() const override { return 0x25; }
};

} // namespace network::packet::s2c::play
