#include "network/packet/SetInventorySlotC2SPacket.h"
#include "network/ItemStackIO.h"
#include "network/PacketByteBuf.h"

namespace network::packet::c2s::play {

void SetInventorySlotC2SPacket::read(PacketByteBuf& buf) {
    slot = buf.readVarInt();
    stack.item = buf.readVarInt();
    stack.count = buf.readVarInt();
    stack.damage = buf.readVarInt();
    stack.customName = buf.readString(32767);
    readStackEnchants(buf, stack);
}

void SetInventorySlotC2SPacket::write(PacketByteBuf& buf) const {
    buf.writeVarInt(slot);
    buf.writeVarInt(stack.item);
    buf.writeVarInt(stack.count);
    buf.writeVarInt(stack.damage);
    buf.writeString(stack.customName, 32767);
    writeStackEnchants(buf, stack);
}

} // namespace network::packet::c2s::play
