#include "network/packet/PlayerActionC2SPacket.h"
#include "network/PacketByteBuf.h"
#include "util/math/BlockPos.h"

namespace network::packet::c2s::play {

void PlayerActionC2SPacket::read(PacketByteBuf& buf) {
    action = static_cast<Action>(buf.readVarInt());
    const Math::BlockPos pos = Math::BlockPos::fromLong(buf.readLong());
    blockX = pos.getX();
    blockY = pos.getY();
    blockZ = pos.getZ();
    direction = buf.readUnsignedByte();
}

void PlayerActionC2SPacket::write(PacketByteBuf& buf) const {
    buf.writeVarInt(static_cast<int>(action));
    buf.writeLong(Math::BlockPos::asLong(blockX, blockY, blockZ));
    buf.writeUnsignedByte(static_cast<std::uint8_t>(direction));
}

} // namespace network::packet::c2s::play
