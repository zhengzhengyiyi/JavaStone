#include "network/packet/UpdateHealthS2CPacket.h"
#include "network/PacketByteBuf.h"

namespace network::packet::s2c::play {

void HealthUpdateS2CPacket::read(PacketByteBuf& buf) {
    // Following Java's HealthUpdateS2CPacket
    health = buf.readFloat();
    food = buf.readVarInt();
    saturation = buf.readFloat();
}

void HealthUpdateS2CPacket::write(PacketByteBuf& buf) const {
    // Following Java's HealthUpdateS2CPacket
    buf.writeFloat(health);
    buf.writeVarInt(food);
    buf.writeFloat(saturation);
}

} // namespace network::packet::s2c::play
