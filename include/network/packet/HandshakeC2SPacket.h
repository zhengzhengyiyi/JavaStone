#pragma once

#include "network/Packet.h"
#include "network/NetworkState.h"
#include "network/ProtocolVersion.h"

#include <cstdint>
#include <string>

namespace network::packet::c2s::handshake {

inline constexpr std::int32_t JAVA_REFERENCE_PROTOCOL_VERSION =
    MINECRAFT_PROTOCOL_VERSION;

/**
 * Client-to-server handshake packet
 * Mirrors net.minecraft.network.packet.c2s.handshake.HandshakeC2SPacket
 */
class HandshakeC2SPacket final : public Packet {
public:
    std::int32_t protocolVersion = 0;
    std::string address;
    std::uint16_t port = 0;
    NetworkState nextState = NetworkState::HANDSHAKING;

    void read(PacketByteBuf& buf) override;
    void write(PacketByteBuf& buf) const override;
    int getId() const override { return 0x00; }
};

} // namespace network::packet::c2s::handshake
