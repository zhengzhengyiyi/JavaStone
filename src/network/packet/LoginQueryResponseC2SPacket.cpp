#include "network/packet/LoginQueryResponseC2SPacket.h"
#include "network/PacketByteBuf.h"

namespace network::packet::c2s::login {

void LoginQueryResponseC2SPacket::read(PacketByteBuf& buf) {
    queryId = buf.readVarInt();
    (void)buf.readBoolean();
}

void LoginQueryResponseC2SPacket::write(PacketByteBuf& buf) const {
    buf.writeVarInt(queryId);
    buf.writeBoolean(false);
}

} // namespace network::packet::c2s::login
