#include "network/packet/ConfirmGuiActionS2CPacket.h"
#include "network/PacketByteBuf.h"

namespace network::packet::s2c::play {

void ConfirmGuiActionS2CPacket::read(PacketByteBuf& buf) {
    syncId = buf.readUnsignedByte();
    actionId = buf.readShort();
    accepted = buf.readBoolean();
}

void ConfirmGuiActionS2CPacket::write(PacketByteBuf& buf) const {
    buf.writeUnsignedByte(static_cast<std::uint8_t>(syncId));
    buf.writeShort(actionId);
    buf.writeBoolean(accepted);
}

} // namespace network::packet::s2c::play
