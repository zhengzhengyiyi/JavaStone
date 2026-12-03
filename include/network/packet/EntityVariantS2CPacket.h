#pragma once

#include "network/Packet.h"

#include <cstdint>
#include <string>

namespace network::packet::s2c::play {

// Private C++ extension: per-entity visual variant — currently the
// villager profession texture suffix ("armorer", "nitwit", ...; empty
// restores the default skin). Sent on spawn and whenever it changes.
class EntityVariantS2CPacket final : public Packet {
public:
    std::int32_t entityId = 0;
    std::string variant;

    void read(PacketByteBuf& buf) override;
    void write(PacketByteBuf& buf) const override;
    int getId() const override { return 0x8E; }
};

} // namespace network::packet::s2c::play
