#pragma once

#include "network/Packet.h"

#include <cstdint>
#include <vector>

namespace network::packet::s2c::play {

// Java MapUpdateS2CPacket (clientbound 0x26). Carries a rectangular region of
// map color bytes; the client pastes it into the 128x128 map state at
// (startX, startZ). Map icons are parsed and discarded (not rendered yet).
class MapUpdateS2CPacket final : public Packet {
public:
    int mapId = 0;
    int scale = 0;
    bool showIcons = false;
    bool locked = false;
    int width = 0;
    int height = 0;
    int startX = 0;
    int startZ = 0;
    std::vector<std::uint8_t> colors;

    int getId() const override { return 0x26; }
    void read(PacketByteBuf& buf) override;
    void write(PacketByteBuf& buf) const override;
};

} // namespace network::packet::s2c::play
