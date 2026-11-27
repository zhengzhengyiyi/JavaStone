#include "network/packet/HandSwingC2SPacket.h"
#include "network/PacketByteBuf.h"

namespace network::packet::c2s::play {

void HandSwingC2SPacket::read(PacketByteBuf& buf) {
    hand = buf.readVarInt();
}

void HandSwingC2SPacket::write(PacketByteBuf& buf) const {
    buf.writeVarInt(hand);
}

} // namespace network::packet::c2s::play
