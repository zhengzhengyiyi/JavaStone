#pragma once

#include "network/Packet.h"

#include <cstdint>
#include <string>

namespace network::packet::s2c::play {

/**
 * Remote player spawn (server to client)
 * Emitted by the Java translator for Java PlayerSpawnS2CPacket (0x05).
 * Private protocol id — never sent to a Java server.
 */
class RemotePlayerSpawnS2CPacket : public Packet {
public:
    int entityId = 0;
    std::string uuidHex; // 32-char hex — matches PlayerListS2CPacket entries
    double x = 0;
    double y = 0;
    double z = 0;
    float yaw = 0;   // degrees
    float pitch = 0; // degrees
    int dimension = 0; // world::Dimension ordinal

    int getId() const override { return 0x7D; }
    void read(PacketByteBuf& buf) override;
    void write(PacketByteBuf& buf) const override;
};

} // namespace network::packet::s2c::play
