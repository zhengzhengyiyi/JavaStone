#include "network/packet/ExperienceBarUpdateS2CPacket.h"
#include "network/PacketByteBuf.h"

namespace network::packet::s2c::play {

void ExperienceBarUpdateS2CPacket::read(PacketByteBuf& buf) {
    // Java wire order: float progress, varint totalExperience, varint level.
    barProgress = buf.readFloat();
    totalExperience = buf.readVarInt();
    experienceLevel = buf.readVarInt();
}

void ExperienceBarUpdateS2CPacket::write(PacketByteBuf& buf) const {
    buf.writeFloat(barProgress);
    buf.writeVarInt(totalExperience);
    buf.writeVarInt(experienceLevel);
}

} // namespace network::packet::s2c::play
