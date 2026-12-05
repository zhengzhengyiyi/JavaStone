#include "network/packet/OpenChestS2CPacket.h"
#include "network/ItemStackIO.h"
#include "network/PacketByteBuf.h"

namespace network::packet::s2c::play {

void OpenChestS2CPacket::read(PacketByteBuf& buf) {
    blockX = buf.readVarInt();
    blockY = buf.readVarInt();
    blockZ = buf.readVarInt();
    syncId = buf.readVarInt();
    containerSlots = buf.readVarInt();
    containerType = buf.readVarInt();
    if (containerSlots < 0) containerSlots = 0;
    if (containerSlots > 64) containerSlots = 64;
    title = buf.readString(256);
    items.clear();
    items.reserve(containerSlots);
    for (int i = 0; i < containerSlots; ++i) {
        inventory::ItemStack stack;
        stack.item = buf.readVarInt();
        stack.count = buf.readVarInt();
        stack.damage = buf.readVarInt();
        stack.customName = buf.readString(32767);
        readStackEnchants(buf, stack);
        items.push_back(stack);
    }
}

void OpenChestS2CPacket::write(PacketByteBuf& buf) const {
    buf.writeVarInt(blockX);
    buf.writeVarInt(blockY);
    buf.writeVarInt(blockZ);
    buf.writeVarInt(syncId);
    buf.writeVarInt(containerSlots);
    buf.writeVarInt(containerType);
    buf.writeString(title, 256);
    for (int i = 0; i < containerSlots; ++i) {
        const inventory::ItemStack& stack =
            i < static_cast<int>(items.size()) ? items[i] : inventory::ItemStack();
        buf.writeVarInt(stack.item);
        buf.writeVarInt(stack.count);
        buf.writeVarInt(stack.damage);
        buf.writeString(stack.customName, 32767);
        writeStackEnchants(buf, stack);
    }
}

} // namespace network::packet::s2c::play
