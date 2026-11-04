#pragma once

#include "network/Packet.h"

#include <cstdint>

namespace network::packet::c2s::play {

class PlayerInteractEntityC2SPacket final : public Packet {
public:
    enum class InteractionType : std::uint8_t { INTERACT = 0, ATTACK = 1, INTERACT_AT = 2 };

    std::int32_t entityId = 0;
    InteractionType type = InteractionType::ATTACK;

    void read(PacketByteBuf& buf) override;
    void write(PacketByteBuf& buf) const override;
    int getId() const override { return 0x0E; }
};

} // namespace network::packet::c2s::play