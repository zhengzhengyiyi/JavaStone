#include "network/packet/InventoryS2CPacket.h"
#include "network/ItemStackIO.h"
#include "network/PacketByteBuf.h"

namespace network::packet::s2c::play {

void InventoryS2CPacket::read(PacketByteBuf& buf) {
    syncId = buf.readUnsignedByte();
    const int count = buf.readShort();
    slots.clear();
    slots.reserve(static_cast<std::size_t>(count));
    for (int i = 0; i < count; ++i) {
        const int slot = buf.readShort();
        inventory::ItemStack stack;
        stack.item = buf.readVarInt();
        stack.count = buf.readByte();
        stack.damage = buf.readVarInt();
        stack.customName = buf.readString(32767);
        readStackEnchants(buf, stack);
        slots.emplace_back(slot, stack);
    }
}

void InventoryS2CPacket::write(PacketByteBuf& buf) const {
    buf.writeByte(syncId);
    buf.writeShort(static_cast<std::int16_t>(slots.size()));
    for (const auto& entry : slots) {
        buf.writeShort(static_cast<std::int16_t>(entry.first));
        buf.writeVarInt(entry.second.item);
        buf.writeByte(static_cast<std::int8_t>(entry.second.count));
        buf.writeVarInt(entry.second.damage);
        buf.writeString(entry.second.customName, 32767);
        writeStackEnchants(buf, entry.second);
    }
}

} // namespace network::packet::s2c::play
