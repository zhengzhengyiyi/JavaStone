#include "network/packet/CraftingCursorS2CPacket.h"
#include "network/ItemStackIO.h"
#include "network/PacketByteBuf.h"

namespace network::packet::s2c::play {

void CraftingCursorS2CPacket::read(PacketByteBuf& buf) {
    carried.item = buf.readVarInt();
    carried.count = buf.readVarInt();
    carried.damage = buf.readVarInt();
    carried.customName = buf.readString(32767);
    readStackEnchants(buf, carried);
}

void CraftingCursorS2CPacket::write(PacketByteBuf& buf) const {
    buf.writeVarInt(carried.item);
    buf.writeVarInt(carried.count);
    buf.writeVarInt(carried.damage);
    buf.writeString(carried.customName, 32767);
    writeStackEnchants(buf, carried);
}

} // namespace network::packet::s2c::play
