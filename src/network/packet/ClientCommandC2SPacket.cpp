#include "network/packet/ClientCommandC2SPacket.h"
#include "network/PacketByteBuf.h"

namespace network::packet::c2s::play {

void ClientCommandC2SPacket::read(PacketByteBuf& buf) {
    entityId = buf.readVarInt();
    mode = static_cast<Mode>(buf.readVarInt());
    mountJumpHeight = buf.readVarInt();
}

void ClientCommandC2SPacket::write(PacketByteBuf& buf) const {
    buf.writeVarInt(entityId);
    buf.writeVarInt(static_cast<std::int32_t>(mode));
    buf.writeVarInt(mountJumpHeight);
}

} // namespace network::packet::c2s::play