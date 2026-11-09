#include "network/packet/PlayerInteractItemC2SPacket.h"
#include "network/PacketByteBuf.h"

namespace network::packet::c2s::play {

void PlayerInteractItemC2SPacket::read(PacketByteBuf& buf) {
    hand = buf.readVarInt();
}

void PlayerInteractItemC2SPacket::write(PacketByteBuf& buf) const {
    buf.writeVarInt(hand);
}

} // namespace network::packet::c2s::play
