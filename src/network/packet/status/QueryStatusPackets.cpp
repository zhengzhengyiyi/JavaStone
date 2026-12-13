#include "network/packet/status/QueryStatusPackets.h"
#include "network/PacketByteBuf.h"

namespace network::packet::c2s::status {

void QueryPingC2SPacket::read(PacketByteBuf& buf) {
    payload = buf.readLong();
}

void QueryPingC2SPacket::write(PacketByteBuf& buf) const {
    buf.writeLong(payload);
}

} // namespace network::packet::c2s::status

namespace network::packet::s2c::status {

void QueryResponseS2CPacket::read(PacketByteBuf& buf) {
    json = buf.readString(262144);
}

void QueryResponseS2CPacket::write(PacketByteBuf& buf) const {
    buf.writeString(json, 262144);
}

void QueryPongS2CPacket::read(PacketByteBuf& buf) {
    payload = buf.readLong();
}

void QueryPongS2CPacket::write(PacketByteBuf& buf) const {
    buf.writeLong(payload);
}

} // namespace network::packet::s2c::status
