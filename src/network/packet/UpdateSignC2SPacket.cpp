#include "network/packet/UpdateSignC2SPacket.h"
#include "network/PacketByteBuf.h"

namespace network::packet::c2s::play {

void UpdateSignC2SPacket::read(PacketByteBuf& buf) {
    blockPosLong = buf.readLong();
    line0 = buf.readString(384);
    line1 = buf.readString(384);
    line2 = buf.readString(384);
    line3 = buf.readString(384);
}

void UpdateSignC2SPacket::write(PacketByteBuf& buf) const {
    buf.writeLong(blockPosLong);
    buf.writeString(line0, 384);
    buf.writeString(line1, 384);
    buf.writeString(line2, 384);
    buf.writeString(line3, 384);
}

} // namespace network::packet::c2s::play
