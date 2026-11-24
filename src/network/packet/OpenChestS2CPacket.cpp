#include "network/packet/OpenChestS2CPacket.h"
#include "network/PacketByteBuf.h"

namespace network::packet::s2c::play {

void OpenChestS2CPacket::read(PacketByteBuf& buf) {
    blockX = buf.readVarInt();
    blockY = buf.readVarInt();
    blockZ = buf.readVarInt();
    syncId = buf.readVarInt();
    containerSlots = buf.readVarInt();
    title = buf.readString(256);
    items.clear();
    items.reserve(27);
    for (int i = 0; i < 27; ++i) {
        inventory::ItemStack stack;
        stack.item = buf.readVarInt();
        stack.count = buf.readVarInt();
        stack.damage = buf.readVarInt();
        items.push_back(stack);
    }
}

void OpenChestS2CPacket::write(PacketByteBuf& buf) const {
    buf.writeVarInt(blockX);
    buf.writeVarInt(blockY);
    buf.writeVarInt(blockZ);
    buf.writeVarInt(syncId);
    buf.writeVarInt(containerSlots);
    buf.writeString(title, 256);
    for (int i = 0; i < 27; ++i) {
        const inventory::ItemStack& stack =
            i < static_cast<int>(items.size()) ? items[i] : inventory::ItemStack();
        buf.writeVarInt(stack.item);
        buf.writeVarInt(stack.count);
        buf.writeVarInt(stack.damage);
    }
}

} // namespace network::packet::s2c::play
