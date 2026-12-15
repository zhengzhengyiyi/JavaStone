#include "network/packet/PlayerAbilitiesS2CPacket.h"
#include "network/PacketByteBuf.h"

namespace network::packet::s2c::play {

void PlayerAbilitiesS2CPacket::read(PacketByteBuf& buf) {
    const std::int8_t flags = buf.readByte();
    invulnerable = (flags & 1) != 0;
    flying = (flags & 2) != 0;
    allowFlying = (flags & 4) != 0;
    creativeMode = (flags & 8) != 0;
    flySpeed = buf.readFloat();
    walkSpeed = buf.readFloat();
}

void PlayerAbilitiesS2CPacket::write(PacketByteBuf& buf) const {
    std::int8_t flags = 0;
    if (invulnerable) flags |= 1;
    if (flying) flags |= 2;
    if (allowFlying) flags |= 4;
    if (creativeMode) flags |= 8;
    buf.writeByte(flags);
    buf.writeFloat(flySpeed);
    buf.writeFloat(walkSpeed);
}

} // namespace network::packet::s2c::play
