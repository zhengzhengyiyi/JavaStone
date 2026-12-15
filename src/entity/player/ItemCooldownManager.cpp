#include "entity/player/ItemCooldownManager.h"

#include <algorithm>

namespace entity::player {

bool ItemCooldownManager::isCoolingDown(int itemId) const {
    return getCooldownProgress(itemId, 0.0f) > 0.0f;
}

float ItemCooldownManager::getCooldownProgress(int itemId,
                                               float partialTicks) const {
    const auto it = entries_.find(itemId);
    if (it == entries_.end()) return 0.0f;
    const Entry& entry = it->second;
    const float f = static_cast<float>(entry.endTick - entry.startTick);
    const float g =
        static_cast<float>(entry.endTick) - (static_cast<float>(tick_) + partialTicks);
    return std::clamp(g / f, 0.0f, 1.0f);
}

void ItemCooldownManager::update() {
    ++tick_;
    for (auto it = entries_.begin(); it != entries_.end();) {
        if (it->second.endTick > tick_) {
            ++it;
            continue;
        }
        const int itemId = it->first;
        it = entries_.erase(it);
        onCooldownUpdate(itemId);
    }
}

void ItemCooldownManager::set(int itemId, int durationTicks) {
    entries_[itemId] = Entry{tick_, tick_ + durationTicks};
    onCooldownUpdate(itemId, durationTicks);
}

void ItemCooldownManager::remove(int itemId) {
    entries_.erase(itemId);
    onCooldownUpdate(itemId);
}

} // namespace entity::player
