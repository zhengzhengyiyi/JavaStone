#include "network/packet/RequestCommandCompletionsC2SPacket.h"
#include "network/PacketByteBuf.h"

namespace network::packet::c2s::play {

void RequestCommandCompletionsC2SPacket::read(PacketByteBuf& buf) {
    completionId = buf.readVarInt();
    partialCommand = buf.readString(32500);
}

void RequestCommandCompletionsC2SPacket::write(PacketByteBuf& buf) const {
    buf.writeVarInt(completionId);
    buf.writeString(partialCommand, 32500);
}

} // namespace network::packet::c2s::play
