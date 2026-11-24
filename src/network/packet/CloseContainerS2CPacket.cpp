#include "network/packet/CloseContainerS2CPacket.h"
#include "network/PacketByteBuf.h"

namespace network::packet::s2c::play {

void CloseContainerS2CPacket::read(PacketByteBuf& buf) {
    syncId = buf.readVarInt();
}

void CloseContainerS2CPacket::write(PacketByteBuf& buf) const {
    buf.writeVarInt(syncId);
}

} // namespace network::packet::s2c::play
