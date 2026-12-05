#include "network/packet/CraftingResultS2CPacket.h"
#include "network/ItemStackIO.h"
#include "network/PacketByteBuf.h"

namespace network::packet::s2c::play {

void CraftingResultS2CPacket::read(PacketByteBuf& buf) {
    result.item = buf.readVarInt();
    result.count = buf.readVarInt();
    result.damage = buf.readVarInt();
    result.customName = buf.readString(32767);
    readStackEnchants(buf, result);
}

void CraftingResultS2CPacket::write(PacketByteBuf& buf) const {
    buf.writeVarInt(result.item);
    buf.writeVarInt(result.count);
    buf.writeVarInt(result.damage);
    buf.writeString(result.customName, 32767);
    writeStackEnchants(buf, result);
}

} // namespace network::packet::s2c::play
