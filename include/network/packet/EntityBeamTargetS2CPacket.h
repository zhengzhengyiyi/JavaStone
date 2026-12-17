#pragma once

#include "network/Packet.h"

#include <cstdint>

namespace network::packet::s2c::play {

// Private C++ extension: EndCrystalEntity.BEAM_TARGET tracked data —
// the BlockPos the crystal's beam points at during the dragon respawn
// sequence (fountain, then each spike in turn). has=false clears it,
// matching Java setBeamTarget(null).
class EntityBeamTargetS2CPacket final : public Packet {
public:
    std::int32_t entityId = 0;
    bool has = false;
    int x = 0, y = 0, z = 0;

    void read(PacketByteBuf& buf) override;
    void write(PacketByteBuf& buf) const override;
    int getId() const override { return 0x96; }
};

} // namespace network::packet::s2c::play
