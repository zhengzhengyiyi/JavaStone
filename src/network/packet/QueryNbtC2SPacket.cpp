#include "network/packet/QueryNbtC2SPacket.h"
#include "network/PacketByteBuf.h"

namespace network::packet::c2s::play {

void QueryBlockNbtC2SPacket::read(PacketByteBuf& buf) {
    transactionId = buf.readVarInt();
    blockPosLong = buf.readLong();
}

void QueryBlockNbtC2SPacket::write(PacketByteBuf& buf) const {
    buf.writeVarInt(transactionId);
    buf.writeLong(blockPosLong);
}

void QueryEntityNbtC2SPacket::read(PacketByteBuf& buf) {
    transactionId = buf.readVarInt();
    entityId = buf.readVarInt();
}

void QueryEntityNbtC2SPacket::write(PacketByteBuf& buf) const {
    buf.writeVarInt(transactionId);
    buf.writeVarInt(entityId);
}

void ButtonClickC2SPacket::read(PacketByteBuf& buf) {
    syncId = buf.readByte();
    buttonId = buf.readByte();
}

void ButtonClickC2SPacket::write(PacketByteBuf& buf) const {
    buf.writeByte(static_cast<std::int8_t>(syncId));
    buf.writeByte(static_cast<std::int8_t>(buttonId));
}

void SpectatorTeleportC2SPacket::read(PacketByteBuf& buf) {
    buf.readBytes(uuid, 16);
}

void SpectatorTeleportC2SPacket::write(PacketByteBuf& buf) const {
    buf.writeBytes(uuid, 16);
}

} // namespace network::packet::c2s::play
