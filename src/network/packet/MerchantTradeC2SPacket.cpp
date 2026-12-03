#include "network/packet/MerchantTradeC2SPacket.h"
#include "network/PacketByteBuf.h"

namespace network::packet::c2s::play {

void MerchantTradeC2SPacket::read(PacketByteBuf& buf) {
    entityId = buf.readVarInt();
    offerIndex = buf.readVarInt();
}

void MerchantTradeC2SPacket::write(PacketByteBuf& buf) const {
    buf.writeVarInt(entityId);
    buf.writeVarInt(offerIndex);
}

} // namespace network::packet::c2s::play
