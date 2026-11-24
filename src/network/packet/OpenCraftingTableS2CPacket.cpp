#include "network/packet/OpenCraftingTableS2CPacket.h"
#include "network/PacketByteBuf.h"

namespace network::packet::s2c::play {

namespace {
void readStack(PacketByteBuf& buf, inventory::ItemStack& stack) {
    stack.item = buf.readVarInt();
    stack.count = buf.readVarInt();
    stack.damage = buf.readVarInt();
}
void writeStack(PacketByteBuf& buf, const inventory::ItemStack& stack) {
    buf.writeVarInt(stack.item);
    buf.writeVarInt(stack.count);
    buf.writeVarInt(stack.damage);
}
} // namespace

void OpenCraftingTableS2CPacket::read(PacketByteBuf& buf) {
    blockX = buf.readVarInt();
    blockY = buf.readVarInt();
    blockZ = buf.readVarInt();
    for (auto& stack : grid) readStack(buf, stack);
    readStack(buf, result);
}

void OpenCraftingTableS2CPacket::write(PacketByteBuf& buf) const {
    buf.writeVarInt(blockX);
    buf.writeVarInt(blockY);
    buf.writeVarInt(blockZ);
    for (const auto& stack : grid) writeStack(buf, stack);
    writeStack(buf, result);
}

} // namespace network::packet::s2c::play
