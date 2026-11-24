#include "network/packet/CraftingResultS2CPacket.h"
#include "network/PacketByteBuf.h"

namespace network::packet::s2c::play {

void CraftingResultS2CPacket::read(PacketByteBuf& buf) {
    result.item = buf.readVarInt();
    result.count = buf.readVarInt();
    result.damage = buf.readVarInt();
}

void CraftingResultS2CPacket::write(PacketByteBuf& buf) const {
    buf.writeVarInt(result.item);
    buf.writeVarInt(result.count);
    buf.writeVarInt(result.damage);
}

} // namespace network::packet::s2c::play
