#include "client/StatusEffects.h"

#include <algorithm>

namespace client {

std::vector<StatusEffects::Entry>& StatusEffects::entries() {
    static std::vector<Entry> list;
    return list;
}

std::mutex& StatusEffects::mutex() {
    static std::mutex m;
    return m;
}

void StatusEffects::set(const std::vector<Entry>& effects,
                        float absorptionHearts, int fireTicksIn,
                        int useHandIn, int useTicksLeftIn) {
    std::lock_guard<std::mutex> lock(mutex());
    entries() = effects;
    absorption_() = absorptionHearts;
    fireTicks_() = fireTicksIn;
    useHand_() = useHandIn;
    useTicksLeft_() = useTicksLeftIn;
}

void StatusEffects::clear() {
    std::lock_guard<std::mutex> lock(mutex());
    entries().clear();
    absorption_() = 0.0f;
    fireTicks_() = 0;
    useHand_() = -1;
    useTicksLeft_() = 0;
}

void StatusEffects::tick() {
    std::lock_guard<std::mutex> lock(mutex());
    if (fireTicks_() > 0) --fireTicks_();
    if (useTicksLeft_() > 0 && --useTicksLeft_() <= 0) useHand_() = -1;
    auto& list = entries();
    for (auto it = list.begin(); it != list.end();) {
        if (it->durationTicks > 0 && --it->durationTicks <= 0)
            it = list.erase(it);
        else
            ++it;
    }
}

bool StatusEffects::has(effect::Id id) {
    std::lock_guard<std::mutex> lock(mutex());
    for (const auto& e : entries())
        if (e.id == id) return true;
    return false;
}

int StatusEffects::amplifier(effect::Id id) {
    std::lock_guard<std::mutex> lock(mutex());
    for (const auto& e : entries())
        if (e.id == id) return e.amplifier;
    return -1;
}

float& StatusEffects::absorption_() {
    static float value = 0.0f;
    return value;
}

float StatusEffects::absorptionHearts() {
    std::lock_guard<std::mutex> lock(mutex());
    return absorption_();
}

int& StatusEffects::fireTicks_() {
    static int value = 0;
    return value;
}

int StatusEffects::fireTicks() {
    std::lock_guard<std::mutex> lock(mutex());
    return fireTicks_();
}

int& StatusEffects::useHand_() {
    static int value = -1;
    return value;
}

int& StatusEffects::useTicksLeft_() {
    static int value = 0;
    return value;
}

int StatusEffects::useHand() {
    std::lock_guard<std::mutex> lock(mutex());
    return useTicksLeft_() > 0 ? useHand_() : -1;
}

int StatusEffects::useTicksLeft() {
    std::lock_guard<std::mutex> lock(mutex());
    return useTicksLeft_();
}

std::vector<StatusEffects::Entry> StatusEffects::list() {
    std::lock_guard<std::mutex> lock(mutex());
    return entries();
}

} // namespace client
