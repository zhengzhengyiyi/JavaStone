#include "network/packet/ClickWindowC2SPacket.h"
#include "network/PacketByteBuf.h"

namespace network::packet::c2s::play {

void ClickWindowC2SPacket::write(PacketByteBuf& buf) const {
    buf.writeByte(static_cast<std::int8_t>(syncId));
    buf.writeShort(static_cast<std::int16_t>(slot));
    buf.writeByte(static_cast<std::int8_t>(button));
    buf.writeShort(transactionId);
    buf.writeVarInt(static_cast<std::int32_t>(actionType));
    buf.writeVarInt(stack.item);
    buf.writeByte(static_cast<std::int8_t>(stack.count));
    buf.writeVarInt(stack.damage);
}

} // namespace network::packet::c2s::play
