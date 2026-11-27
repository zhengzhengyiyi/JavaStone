#pragma once

#include "network/Packet.h"

#include <cstdint>
#include <string>
#include <vector>

namespace network::packet::s2c::play {

/**
 * Player List packet (server to client).
 * Mirrors net.minecraft.network.packet.s2c.play.PlayerListS2CPacket —
 * carries player names, game modes, latency and skin texture properties.
 * Emitted by the Java translator for Java packet id 0x33.
 */
class PlayerListS2CPacket final : public Packet {
public:
    struct Entry {
        std::string uuidHex;   // 32-char hex, no dashes (matches PlayerSpawn uuid)
        std::string name;      // profile name (empty for non-ADD actions)
        std::string skinUrl;   // textures.minecraft.net URL when provided
        int gameMode = -1;
        int latency = 0;
    };

    int action = 0; // 0=ADD_PLAYER 1=UPDATE_GAME_MODE 2=UPDATE_LATENCY 3=UPDATE_DISPLAY_NAME 4=REMOVE_PLAYER
    std::vector<Entry> entries;

    void read(PacketByteBuf& buf) override;
    void write(PacketByteBuf& buf) const override;
    int getId() const override { return 0x80; }
};

} // namespace network::packet::s2c::play
