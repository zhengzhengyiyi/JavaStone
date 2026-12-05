#include "network/packet/EnchantItemC2SPacket.h"
#include "network/PacketByteBuf.h"

namespace network::packet::c2s::play {

void EnchantItemC2SPacket::read(PacketByteBuf& buf) {
    buttonIndex = buf.readVarInt();
}

void EnchantItemC2SPacket::write(PacketByteBuf& buf) const {
    buf.writeVarInt(buttonIndex);
}

} // namespace network::packet::c2s::play
