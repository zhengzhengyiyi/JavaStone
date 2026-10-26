#include "network/packet/HandshakeC2SPacket.h"
#include "network/PacketByteBuf.h"
#include "network/NetworkState.h"

namespace network::packet::c2s::handshake {

void HandshakeC2SPacket::read(PacketByteBuf& buf) {
    protocolVersion = buf.readVarInt();
    address = buf.readString(255);
    port = buf.readUnsignedShort();
    int nextStateId = buf.readVarInt();
    if (auto state = NetworkStateRegistry::byId(nextStateId)) {
        nextState = *state;
    }
}

void HandshakeC2SPacket::write(PacketByteBuf& buf) const {
    buf.writeVarInt(protocolVersion);
    buf.writeString(address, 255);
    buf.writeUnsignedShort(port);
    buf.writeVarInt(static_cast<int>(nextState));
}

} // namespace network::packet::c2s::handshake
