#pragma once

#include "network/Packet.h"

#include <string>

namespace network::packet::c2s::login {

/**
 * Client-to-server login hello packet
 * Mirrors net.minecraft.network.packet.c2s.login.LoginHelloC2SPacket
 */
class LoginHelloC2SPacket final : public Packet {
public:
    std::string playerName;

    void read(PacketByteBuf& buf) override;
    void write(PacketByteBuf& buf) const override;
    int getId() const override { return 0x00; }
};

} // namespace network::packet::c2s::login
