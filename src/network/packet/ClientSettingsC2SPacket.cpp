#include "network/packet/ClientSettingsC2SPacket.h"
#include "network/PacketByteBuf.h"

namespace network::packet::c2s::play {

void ClientSettingsC2SPacket::read(PacketByteBuf& buf) {
    language = buf.readString(16);
    viewDistance = buf.readByte();
    chatVisibility = buf.readVarInt();
    chatColors = buf.readBoolean();
    playerModelBitMask = buf.readUnsignedByte();
    mainArm = buf.readVarInt();
}

void ClientSettingsC2SPacket::write(PacketByteBuf& buf) const {
    buf.writeString(language, 16);
    buf.writeByte(viewDistance);
    buf.writeVarInt(chatVisibility);
    buf.writeBoolean(chatColors);
    buf.writeUnsignedByte(playerModelBitMask);
    buf.writeVarInt(mainArm);
}

} // namespace network::packet::c2s::play