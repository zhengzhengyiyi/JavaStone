#pragma once

#include "network/Packet.h"

#include <string>

namespace network::packet::s2c::login {

/**
 * Server-to-client login success packet
 * Mirrors net.minecraft.network.packet.s2c.login.LoginSuccessS2CPacket
 */
class LoginSuccessS2CPacket final : public Packet {
public:
    std::string playerId;
    std::string playerName;

    void read(PacketByteBuf& buf) override;
    void write(PacketByteBuf& buf) const override;
    int getId() const override { return 0x02; }
};

} // namespace network::packet::s2c::login
