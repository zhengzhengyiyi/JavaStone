#include "network/packet/EntityEquipmentS2CPacket.h"
#include "network/PacketByteBuf.h"

namespace network::packet::s2c::play {

void EntityEquipmentS2CPacket::read(PacketByteBuf& buf) {
    entityId = buf.readVarInt();
    slot = buf.readVarInt();
    stack.item = buf.readVarInt();
    stack.count = buf.readByte();
    stack.damage = buf.readByte();
    tintColor = buf.readVarInt() - 1; // stored +1 so -1 survives varInt
}

void EntityEquipmentS2CPacket::write(PacketByteBuf& buf) const {
    buf.writeVarInt(entityId);
    buf.writeVarInt(slot);
    buf.writeVarInt(stack.item);
    buf.writeByte(static_cast<std::int8_t>(stack.count));
    buf.writeByte(static_cast<std::int8_t>(stack.damage));
    buf.writeVarInt(tintColor + 1); // +1 so -1 (untinted) survives varInt
}

} // namespace network::packet::s2c::play
