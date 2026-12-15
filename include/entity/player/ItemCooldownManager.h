#pragma once

#include <unordered_map>

namespace entity::player {

/**
 * Java net.minecraft.entity.player.ItemCooldownManager: per-item tick
 * based cooldowns. Entries expire in update(); onCooldownUpdate hooks let
 * subclasses (ServerItemCooldownManager) notify listeners — Java sends
 * CooldownUpdateS2CPacket on set and on expiry.
 */
class ItemCooldownManager {
public:
    // Java isCoolingDown / getCooldownProgress.
    bool isCoolingDown(int itemId) const;
    float getCooldownProgress(int itemId, float partialTicks) const;

    // Java update(): ++tick, drop expired entries via onCooldownUpdate.
    void update();

    // Java set(item, duration): (re)starts a cooldown of duration ticks.
    void set(int itemId, int durationTicks);
    // Java remove(item) — client-side clear.
    void remove(int itemId);

protected:
    // Java onCooldownUpdate(item, duration) / onCooldownUpdate(item).
    virtual void onCooldownUpdate(int itemId, int durationTicks) {}
    virtual void onCooldownUpdate(int itemId) {}

private:
    struct Entry {
        int startTick;
        int endTick;
    };
    std::unordered_map<int, Entry> entries_;
    int tick_ = 0;
};

} // namespace entity::player
