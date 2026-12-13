#pragma once

#include "network/Packet.h"

#include <cstdint>

namespace network::packet::c2s::login {

class LoginQueryResponseC2SPacket final : public Packet {
public:
    std::int32_t queryId = 0;

    void read(PacketByteBuf& buf) override;
    void write(PacketByteBuf& buf) const override;
    int getId() const override { return 0x02; }
};

} // namespace network::packet::c2s::login
