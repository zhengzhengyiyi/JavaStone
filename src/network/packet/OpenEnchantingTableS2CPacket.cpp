#include "network/packet/OpenEnchantingTableS2CPacket.h"
#include "network/ItemStackIO.h"
#include "network/PacketByteBuf.h"

namespace network::packet::s2c::play {

namespace {
void writeStack(PacketByteBuf& buf, const inventory::ItemStack& stack) {
    buf.writeVarInt(stack.item);
    buf.writeVarInt(stack.count);
    buf.writeVarInt(stack.damage);
    buf.writeString(stack.customName, 32767);
    writeStackEnchants(buf, stack);
}
void readStack(PacketByteBuf& buf, inventory::ItemStack& stack) {
    stack.item = buf.readVarInt();
    stack.count = buf.readVarInt();
    stack.damage = buf.readVarInt();
    stack.customName = buf.readString(32767);
    readStackEnchants(buf, stack);
}
} // namespace

void OpenEnchantingTableS2CPacket::read(PacketByteBuf& buf) {
    blockX = buf.readVarInt();
    blockY = buf.readVarInt();
    blockZ = buf.readVarInt();
    readStack(buf, item);
    readStack(buf, lapis);
    for (auto& offer : offers) {
        offer.power = buf.readVarInt();
        offer.enchId = buf.readVarInt();
        offer.enchLevel = buf.readVarInt();
    }
    playerXpLevel = buf.readVarInt();
}

void OpenEnchantingTableS2CPacket::write(PacketByteBuf& buf) const {
    buf.writeVarInt(blockX);
    buf.writeVarInt(blockY);
    buf.writeVarInt(blockZ);
    writeStack(buf, item);
    writeStack(buf, lapis);
    for (const auto& offer : offers) {
        buf.writeVarInt(offer.power);
        buf.writeVarInt(offer.enchId);
        buf.writeVarInt(offer.enchLevel);
    }
    buf.writeVarInt(playerXpLevel);
}

} // namespace network::packet::s2c::play
