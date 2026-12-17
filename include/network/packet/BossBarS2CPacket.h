#pragma once

#include "network/Packet.h"

#include <cstdint>
#include <string>

namespace network::packet::s2c::play {

// Java BossBarS2CPacket (ClientboundBossBarPacket). Single packet carrying
// add/remove/progress/name/color updates for one boss bar, identified by
// a stable int64 uuid.
class BossBarS2CPacket final : public Packet {
public:
    // Java BossBarPacket.Action ordinals.
    enum Action : std::uint8_t {
        ADD = 0,
        REMOVE = 1,
        UPDATE_PROGRESS = 2,
        UPDATE_NAME = 3,
        UPDATE_COLOR = 4,
        UPDATE_STYLE = 5,
        UPDATE_PROPERTIES = 6
    };

    // Java BossBar.Color ordinals.
    enum Color : std::uint8_t {
        PINK = 0,
        BLUE = 1,
        RED = 2,
        GREEN = 3,
        YELLOW = 4,
        PURPLE = 5,
        WHITE = 6
    };

    // Java BossBar.Style ordinals.
    enum Style : std::uint8_t {
        PROGRESS = 0,      // smooth bar (Ender Dragon, Wither)
        NOTCHED_6 = 1,
        NOTCHED_10 = 2,
        NOTCHED_12 = 3,
        NOTCHED_20 = 4
    };

    std::int64_t uuid = 0;
    std::uint8_t action = ADD;
    std::string title;
    float health = 1.0f;      // 0..1 for ADD / UPDATE_PROGRESS
    std::uint8_t color = PINK;
    std::uint8_t style = PROGRESS;
    // Java BossBarManager.ServerBossBarInfo flags byte: bit0 darkenSky,
    // bit1 dragonMusic (END_BOSS music), bit2 thickenFog. Sent on ADD and
    // UPDATE_PROPERTIES; the client stores it (fog/music systems are
    // stubs, but the flags must round-trip for Java parity).
    std::uint8_t flags = 0;

    void read(PacketByteBuf& buf) override;
    void write(PacketByteBuf& buf) const override;
    int getId() const override { return 0x5D; }
};

} // namespace network::packet::s2c::play
