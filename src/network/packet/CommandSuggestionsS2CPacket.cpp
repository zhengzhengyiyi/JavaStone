#include "network/packet/CommandSuggestionsS2CPacket.h"
#include "network/PacketByteBuf.h"

#include <stdexcept>

namespace network::packet::s2c::play {

void CommandSuggestionsS2CPacket::read(PacketByteBuf& buf) {
    completionId = buf.readVarInt();
    start = buf.readVarInt();
    length = buf.readVarInt();
    const std::int32_t count = buf.readVarInt();
    if (count < 0 || count > 4096) throw std::runtime_error("Command suggestions too large");
    suggestions.clear();
    suggestions.reserve(static_cast<std::size_t>(count));
    for (std::int32_t i = 0; i < count; ++i) {
        suggestions.push_back(buf.readString(32767));
        if (buf.readBoolean()) {
            // Java sends an optional Text tooltip; consume and drop it.
            buf.readString(262144);
        }
    }
}

void CommandSuggestionsS2CPacket::write(PacketByteBuf& buf) const {
    buf.writeVarInt(completionId);
    buf.writeVarInt(start);
    buf.writeVarInt(length);
    buf.writeVarInt(static_cast<std::int32_t>(suggestions.size()));
    for (const std::string& suggestion : suggestions) {
        buf.writeString(suggestion, 32767);
        buf.writeBoolean(false);
    }
}

} // namespace network::packet::s2c::play
