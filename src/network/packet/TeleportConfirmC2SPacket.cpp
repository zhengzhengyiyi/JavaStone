#include "network/packet/TeleportConfirmC2SPacket.h"
#include "network/PacketByteBuf.h"

namespace network::packet::c2s::play {

void TeleportConfirmC2SPacket::read(PacketByteBuf& buf) {
    teleportId = buf.readVarInt();
}

void TeleportConfirmC2SPacket::write(PacketByteBuf& buf) const {
    buf.writeVarInt(teleportId);
}

} // namespace network::packet::c2s::play