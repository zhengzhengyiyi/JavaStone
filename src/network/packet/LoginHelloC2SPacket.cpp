#include "network/packet/LoginHelloC2SPacket.h"
#include "network/PacketByteBuf.h"

namespace network::packet::c2s::login {

void LoginHelloC2SPacket::read(PacketByteBuf& buf) {
    playerName = buf.readString(16);
}

void LoginHelloC2SPacket::write(PacketByteBuf& buf) const {
    buf.writeString(playerName, 16);
}

} // namespace network::packet::c2s::login
