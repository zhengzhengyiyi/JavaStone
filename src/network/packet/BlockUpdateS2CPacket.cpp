#include "network/packet/BlockUpdateS2CPacket.h"
#include "network/PacketByteBuf.h"
#include "util/math/BlockPos.h"

namespace network::packet::s2c::play {

void BlockUpdateS2CPacket::read(PacketByteBuf& buf) {
    const Math::BlockPos pos = Math::BlockPos::fromLong(buf.readLong());
    blockX = pos.getX();
    blockY = pos.getY();
    blockZ = pos.getZ();
    blockState = buf.readVarInt();
}

void BlockUpdateS2CPacket::write(PacketByteBuf& buf) const {
    buf.writeLong(Math::BlockPos::asLong(blockX, blockY, blockZ));
    buf.writeVarInt(blockState);
}

} // namespace network::packet::s2c::play
