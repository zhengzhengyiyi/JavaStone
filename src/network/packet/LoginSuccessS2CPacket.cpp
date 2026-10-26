#include "network/packet/LoginSuccessS2CPacket.h"
#include "network/PacketByteBuf.h"

namespace network::packet::s2c::login {

void LoginSuccessS2CPacket::read(PacketByteBuf& buf) {
    playerId = buf.readString(36);
    playerName = buf.readString(16);
}

void LoginSuccessS2CPacket::write(PacketByteBuf& buf) const {
    buf.writeString(playerId, 36);
    buf.writeString(playerName, 16);
}

} // namespace network::packet::s2c::login
