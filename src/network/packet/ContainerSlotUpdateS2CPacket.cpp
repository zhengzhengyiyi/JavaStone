#include "network/packet/ContainerSlotUpdateS2CPacket.h"
#include "network/PacketByteBuf.h"

namespace network::packet::s2c::play {

void ContainerSlotUpdateS2CPacket::read(PacketByteBuf& buf) {
    // Following Java's ContainerSlotUpdateS2CPacket
    syncId = buf.readByte();
    slot = buf.readShort();
    // TODO: Read ItemStack properly
    stack.item = buf.readVarInt();
    stack.count = buf.readByte();
}

void ContainerSlotUpdateS2CPacket::write(PacketByteBuf& buf) const {
    // Following Java's ContainerSlotUpdateS2CPacket
    buf.writeByte(syncId);
    buf.writeShort(slot);
    // TODO: Write ItemStack properly
    buf.writeVarInt(stack.item);
    buf.writeByte(stack.count);
}

} // namespace network::packet::s2c::play
