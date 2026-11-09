#pragma once

#include "network/Packet.h"

#include <cstdint>

namespace network::packet::c2s::play {

class ClientCommandC2SPacket final : public Packet {
public:
    enum class Mode {
        START_SNEAKING,
        STOP_SNEAKING,
        STOP_SLEEPING,
        START_SPRINTING,
        STOP_SPRINTING,
        START_RIDING_JUMP,
        STOP_RIDING_JUMP,
        OPEN_INVENTORY,
        START_FALL_FLYING,
        PERFORM_RESPAWN
    };

    std::int32_t entityId = 1;
    Mode mode = Mode::START_SNEAKING;
    std::int32_t mountJumpHeight = 0;

    int getId() const override { return 0x1B; }
    void read(PacketByteBuf& buf) override;
    void write(PacketByteBuf& buf) const override;
};

} // namespace network::packet::c2s::play