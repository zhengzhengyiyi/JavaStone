#pragma once

#include "network/Packet.h"

#include <cstdint>
#include <string>

namespace network::packet::s2c::play {

// Private C++ extension: entity emote — triggers a client-side reaction
// animation. "no" plays Java's villager sayNo() head-roll when a trade
// is refused (empty offer list).
class EntityEmoteS2CPacket final : public Packet {
public:
    std::int32_t entityId = 0;
    std::string emote;

    void read(PacketByteBuf& buf) override;
    void write(PacketByteBuf& buf) const override;
    int getId() const override { return 0x8F; }
};

} // namespace network::packet::s2c::play
