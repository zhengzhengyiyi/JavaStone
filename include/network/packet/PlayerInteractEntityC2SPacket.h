#pragma once

#include "network/Packet.h"

#include <cstdint>

namespace network::packet::c2s::play {

class PlayerInteractEntityC2SPacket final : public Packet {
public:
    enum class InteractionType : std::uint8_t { INTERACT = 0, ATTACK = 1, INTERACT_AT = 2 };

    std::int32_t entityId = 0;
    InteractionType type = InteractionType::ATTACK;
    // Java 1.14.4 fields used only by the remote-protocol translator.
    std::int32_t hand = 0; // MAIN_HAND = 0, OFF_HAND = 1
    float hitPosX = 0.0f;
    float hitPosY = 0.0f;
    float hitPosZ = 0.0f;
    // Java PlayerInteractEntityC2SPacket.playerSneaking — the server uses
    // it to skip the sneak-activation check on interacted blocks.
    bool sneaking = false;

    void read(PacketByteBuf& buf) override;
    void write(PacketByteBuf& buf) const override;
    int getId() const override { return 0x0E; }
};

} // namespace network::packet::c2s::play