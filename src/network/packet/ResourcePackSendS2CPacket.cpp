#include "network/packet/ResourcePackSendS2CPacket.h"
#include "network/PacketByteBuf.h"

namespace network::packet::s2c::play {

void ResourcePackSendS2CPacket::read(PacketByteBuf& buf) {
    url = buf.readString(32767);
    hash = buf.readString(40);
}

void ResourcePackSendS2CPacket::write(PacketByteBuf& buf) const {
    buf.writeString(url, 32767);
    buf.writeString(hash, 40);
}

} // namespace network::packet::s2c::play
