#pragma once

#include "network/Packet.h"

#include <cstdint>
#include <string>

namespace network::packet::c2s::play {

class ClientSettingsC2SPacket final : public Packet {
public:
    std::string language = "en_us";
    std::int8_t viewDistance = 8;
    std::int32_t chatVisibility = 0;
    bool chatColors = true;
    std::uint8_t playerModelBitMask = 0x7f;
    std::int32_t mainArm = 1;

    int getId() const override { return 0x05; }
    void read(PacketByteBuf& buf) override;
    void write(PacketByteBuf& buf) const override;
};

} // namespace network::packet::c2s::play