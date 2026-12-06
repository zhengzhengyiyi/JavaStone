#pragma once

#include "network/Packet.h"

#include <cstdint>
#include <vector>

namespace network::packet::s2c::play {

// Private C++ extension: full status-effect list sync (Java
// ClientboundUpdateMobEffectPacket equivalent, but bulk — the integrated
// server has a single player so the whole list is sent on every change).
// Wire format: VarInt count, then per entry: effect id byte (Java raw
// id), amplifier byte, duration int (ticks, -1 = infinite), maxDuration
// int (ticks, for HUD fade).
class StatusEffectsS2CPacket final : public Packet {
public:
    struct Entry {
        std::uint8_t id = 0;
        std::uint8_t amplifier = 0;
        std::int32_t durationTicks = 0;
        std::int32_t maxDurationTicks = 0;
    };

    std::vector<Entry> effects;
    // Java LivingEntity.absorptionAmount (golden hearts) — carried here
    // because the real HealthUpdateS2CPacket (0x48) must stay wire-exact.
    float absorptionHearts = 0.0f;
    // Java Entity.fireTicks — >0 while the player is burning (drives the
    // client fire overlay). Counted down locally between updates.
    int fireTicks = 0;
    // Java LivingEntity.isUsingItem/getActiveHand/getItemUseTimeLeft —
    // drives the first-person eat/drink arm transform. useHand: -1 none,
    // 0 main hand, 1 off hand; useTicksLeft counts down client-side.
    int useHand = -1;
    int useTicksLeft = 0;

    void read(PacketByteBuf& buf) override;
    void write(PacketByteBuf& buf) const override;
    int getId() const override { return 0x92; }
};

} // namespace network::packet::s2c::play
