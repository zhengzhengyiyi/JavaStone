#include "network/packet/SetInventorySlotC2SPacket.h"
#include "network/PacketByteBuf.h"

namespace network::packet::c2s::play {

void SetInventorySlotC2SPacket::read(PacketByteBuf& buf) {
    slot = buf.readVarInt();
    stack.item = buf.readVarInt();
    stack.count = buf.readVarInt();
    stack.damage = buf.readVarInt();
}

void SetInventorySlotC2SPacket::write(PacketByteBuf& buf) const {
    buf.writeVarInt(slot);
    buf.writeVarInt(stack.item);
    buf.writeVarInt(stack.count);
    buf.writeVarInt(stack.damage);
}

} // namespace network::packet::c2s::play
