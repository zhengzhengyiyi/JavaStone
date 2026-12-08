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
        PERFORM_RESPAWN,
        // Java moved respawn AND stats requests to ClientStatusC2SPacket
        // (0x04): PERFORM_RESPAWN=0, REQUEST_STATS=1. Private-protocol only
        // uses the sneak/sprint/fly modes; REQUEST_STATS is translated to
        // the Java packet by JavaClientTranslator.
        REQUEST_STATS,
        // Private protocol (no Java equivalent — vanilla computes wall
        // damage server-side): client reports a fall-flying horizontal
        // collision. mountJumpHeight carries damage*1000 as VarInt.
        ELYTRA_WALL_HIT
    };

    std::int32_t entityId = 1;
    Mode mode = Mode::START_SNEAKING;
    std::int32_t mountJumpHeight = 0;

    int getId() const override { return 0x1B; }
    void read(PacketByteBuf& buf) override;
    void write(PacketByteBuf& buf) const override;
};

} // namespace network::packet::c2s::play