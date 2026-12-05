#include "network/packet/ContainerSlotUpdateS2CPacket.h"
#include "network/ItemStackIO.h"
#include "network/PacketByteBuf.h"

namespace network::packet::s2c::play {

void ContainerSlotUpdateS2CPacket::read(PacketByteBuf& buf) {
    // Private protocol: syncId != 0 routes this to the open container
    // screen. ItemStack fields: item, count, damage, customName.
    syncId = buf.readByte();
    slot = buf.readShort();
    stack.item = buf.readVarInt();
    stack.count = buf.readByte();
    stack.damage = buf.readVarInt();
    stack.customName = buf.readString(32767);
    readStackEnchants(buf, stack);
}

void ContainerSlotUpdateS2CPacket::write(PacketByteBuf& buf) const {
    buf.writeByte(syncId);
    buf.writeShort(slot);
    buf.writeVarInt(stack.item);
    buf.writeByte(static_cast<std::int8_t>(stack.count));
    buf.writeVarInt(stack.damage);
    buf.writeString(stack.customName, 32767);
    writeStackEnchants(buf, stack);
}

} // namespace network::packet::s2c::play
