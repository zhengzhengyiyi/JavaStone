#include "network/packet/GameJoinS2CPacket.h"
#include "network/PacketByteBuf.h"

namespace network::packet::s2c::play {

void GameJoinS2CPacket::read(PacketByteBuf& buf) {
    entityId = buf.readInt();
    gameMode = buf.readUnsignedByte();
    dimensionType = buf.readString(256);
    worldSeed = buf.readLong();
    maxPlayers = buf.readUnsignedByte();
    levelType = buf.readString(256);
    viewDistance = buf.readVarInt();
    reducedDebugInfo = buf.readBoolean();
    enableRespawnScreen = buf.readBoolean();
    spawnX = buf.readDouble();
    spawnY = buf.readDouble();
    spawnZ = buf.readDouble();
    spawnYaw = buf.readFloat();
    spawnPitch = buf.readFloat();
    levelName = buf.readString(128);
}

void GameJoinS2CPacket::write(PacketByteBuf& buf) const {
    buf.writeInt(entityId);
    buf.writeUnsignedByte(gameMode);
    buf.writeString(dimensionType, 256);
    buf.writeLong(worldSeed);
    buf.writeUnsignedByte(maxPlayers);
    buf.writeString(levelType, 256);
    buf.writeVarInt(viewDistance);
    buf.writeBoolean(reducedDebugInfo);
    buf.writeBoolean(enableRespawnScreen);
    buf.writeDouble(spawnX);
    buf.writeDouble(spawnY);
    buf.writeDouble(spawnZ);
    buf.writeFloat(spawnYaw);
    buf.writeFloat(spawnPitch);
    buf.writeString(levelName, 128);
}

} // namespace network::packet::s2c::play
