#include "network/packet/EntityDespawnS2CPacket.h"
#include "network/PacketByteBuf.h"

namespace network::packet::s2c::play {

void EntityDespawnS2CPacket::read(PacketByteBuf& buf) {
    entityId = buf.readVarInt();
}

void EntityDespawnS2CPacket::write(PacketByteBuf& buf) const {
    buf.writeVarInt(entityId);
}

} // namespace network::packet::s2c::play
