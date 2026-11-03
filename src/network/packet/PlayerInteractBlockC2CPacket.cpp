#include "network/packet/PlayerInteractBlockC2CPacket.h"
#include "network/PacketByteBuf.h"
#include "util/math/BlockPos.h"

namespace network::packet::c2s::play {

void PlayerInteractBlockC2CPacket::read(PacketByteBuf& buf) {
    hand = buf.readVarInt();
    const Math::BlockPos pos = Math::BlockPos::fromLong(buf.readLong());
    blockX = pos.getX();
    blockY = pos.getY();
    blockZ = pos.getZ();
    face = buf.readVarInt();
    hitX = buf.readFloat();
    hitY = buf.readFloat();
    hitZ = buf.readFloat();
    insideBlock = buf.readBoolean();
}

void PlayerInteractBlockC2CPacket::write(PacketByteBuf& buf) const {
    buf.writeVarInt(hand);
    buf.writeLong(Math::BlockPos::asLong(blockX, blockY, blockZ));
    buf.writeVarInt(face);
    buf.writeFloat(hitX);
    buf.writeFloat(hitY);
    buf.writeFloat(hitZ);
    buf.writeBoolean(insideBlock);
}

} // namespace network::packet::c2s::play
