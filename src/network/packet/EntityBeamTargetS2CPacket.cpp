#include "network/packet/EntityBeamTargetS2CPacket.h"
#include "network/PacketByteBuf.h"

namespace network::packet::s2c::play {

void EntityBeamTargetS2CPacket::read(PacketByteBuf& buf) {
    entityId = buf.readInt();
    has = buf.readByte() != 0;
    if (has) {
        x = buf.readInt();
        y = buf.readInt();
        z = buf.readInt();
    }
}

void EntityBeamTargetS2CPacket::write(PacketByteBuf& buf) const {
    buf.writeInt(entityId);
    buf.writeByte(has ? 1 : 0);
    if (has) {
        buf.writeInt(x);
        buf.writeInt(y);
        buf.writeInt(z);
    }
}

} // namespace network::packet::s2c::play
