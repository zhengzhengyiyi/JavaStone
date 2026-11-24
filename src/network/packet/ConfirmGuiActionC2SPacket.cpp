#include "network/packet/ConfirmGuiActionC2SPacket.h"
#include "network/PacketByteBuf.h"

namespace network::packet::c2s::play {

void ConfirmGuiActionC2SPacket::write(PacketByteBuf& buf) const {
    buf.writeByte(static_cast<std::int8_t>(windowId));
    buf.writeShort(actionId);
    buf.writeByte(static_cast<std::int8_t>(accepted ? 1 : 0));
}

} // namespace network::packet::c2s::play
