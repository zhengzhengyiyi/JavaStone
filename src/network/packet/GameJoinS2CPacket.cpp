#include "network/packet/GameJoinS2CPacket.h"
#include "network/PacketByteBuf.h"

namespace network::packet::s2c::play {

void GameJoinS2CPacket::read(PacketByteBuf& buf) {
    entityId = buf.readInt();
    gameMode = buf.readUnsignedByte();
    dimensionType = buf.readString(16);
    worldSeed = buf.readLong();
    maxPlayers = buf.readUnsignedByte();
    levelType = buf.readString(16);
    viewDistance = buf.readVarInt();
    reducedDebugInfo = buf.readBoolean();
    enableRespawnScreen = buf.readBoolean();
}

void GameJoinS2CPacket::write(PacketByteBuf& buf) const {
    buf.writeInt(entityId);
    buf.writeUnsignedByte(gameMode);
    buf.writeString(dimensionType, 16);
    buf.writeLong(worldSeed);
    buf.writeUnsignedByte(maxPlayers);
    buf.writeString(levelType, 16);
    buf.writeVarInt(viewDistance);
    buf.writeBoolean(reducedDebugInfo);
    buf.writeBoolean(enableRespawnScreen);
}

} // namespace network::packet::s2c::play
