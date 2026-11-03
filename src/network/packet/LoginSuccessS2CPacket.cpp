#include "network/packet/LoginSuccessS2CPacket.h"
#include "network/PacketByteBuf.h"

namespace network::packet::s2c::login {

void LoginSuccessS2CPacket::read(PacketByteBuf& buf) {
    playerId = buf.readString(256);
    playerName = buf.readString(256);
}

void LoginSuccessS2CPacket::write(PacketByteBuf& buf) const {
    buf.writeString(playerId, 256);
    buf.writeString(playerName, 256);
}

} // namespace network::packet::s2c::login
