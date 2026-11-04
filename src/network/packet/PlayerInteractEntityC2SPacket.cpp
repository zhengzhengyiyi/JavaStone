#include "network/packet/PlayerInteractEntityC2SPacket.h"
#include "network/PacketByteBuf.h"

#include <stdexcept>

namespace network::packet::c2s::play {

void PlayerInteractEntityC2SPacket::read(PacketByteBuf& buf) {
    entityId = buf.readVarInt();
    const auto rawType = buf.readVarInt();
    if (rawType > static_cast<std::uint8_t>(InteractionType::INTERACT_AT)) {
        throw std::runtime_error("Invalid entity interaction type");
    }
    type = static_cast<InteractionType>(rawType);
}

void PlayerInteractEntityC2SPacket::write(PacketByteBuf& buf) const {
    buf.writeVarInt(entityId);
    buf.writeVarInt(static_cast<std::int32_t>(type));
}

} // namespace network::packet::c2s::play