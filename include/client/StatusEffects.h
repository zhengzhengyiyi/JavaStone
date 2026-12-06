#pragma once

#include "effect/StatusEffect.h"

#include <cstdint>
#include <mutex>
#include <vector>

namespace client {

// Client-side mirror of the server's player status effects. Written by
// the network thread (StatusEffectsS2CPacket), read by the render thread
// (movement prediction, dig speed, HUD, overlays) — guarded by a mutex,
// same pattern as ItemCooldowns. Durations tick down once per client
// tick (20 TPS) so local expiry stays in sync between server updates.
class StatusEffects {
public:
    struct Entry {
        effect::Id id = effect::Id::SPEED;
        int amplifier = 0;
        int durationTicks = 0;   // -1 = infinite
        int maxDurationTicks = 0;
    };

    static void set(const std::vector<Entry>& effects, float absorptionHearts = 0.0f,
                    int fireTicks = 0, int useHand = -1, int useTicksLeft = 0);
    static void clear();
    // Decrement durations once per client tick; drop expired entries.
    static void tick();
    static bool has(effect::Id id);
    // -1 when absent, else the 0-based amplifier.
    static int amplifier(effect::Id id);
    static std::vector<Entry> list();
    // LivingEntity.getAbsorptionAmount — golden hearts buffer.
    static float absorptionHearts();
    // Entity.getFireTicks — >0 while burning (HUD fire overlay).
    static int fireTicks();
    // LivingEntity.getActiveHand/getItemUseTimeLeft — -1/0/1 for
    // none/main/off hand while a use action (eating) is in progress.
    static int useHand();
    static int useTicksLeft();

private:
    static std::vector<Entry>& entries();
    static float& absorption_();
    static int& fireTicks_();
    static int& useHand_();
    static int& useTicksLeft_();
    static std::mutex& mutex();
};

} // namespace client
