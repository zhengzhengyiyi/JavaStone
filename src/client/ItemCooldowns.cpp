#include "client/ItemCooldowns.h"

#include <algorithm>

namespace client {

std::unordered_map<int, ItemCooldowns::Entry>& ItemCooldowns::entries() {
    static std::unordered_map<int, Entry> map;
    return map;
}

std::mutex& ItemCooldowns::mutex() {
    static std::mutex m;
    return m;
}

void ItemCooldowns::set(int itemId, int durationTicks) {
    if (itemId < 0) return;
    std::lock_guard<std::mutex> lock(mutex());
    if (durationTicks <= 0) {
        entries().erase(itemId);
        return;
    }
    const auto duration = std::chrono::milliseconds(durationTicks * 50);
    entries()[itemId] = {std::chrono::steady_clock::now() + duration, duration};
}

void ItemCooldowns::clear(int itemId) {
    std::lock_guard<std::mutex> lock(mutex());
    entries().erase(itemId);
}

float ItemCooldowns::progress(int itemId) {
    std::lock_guard<std::mutex> lock(mutex());
    auto& map = entries();
    const auto it = map.find(itemId);
    if (it == map.end()) return 0.0f;
    const auto remaining =
        std::chrono::duration_cast<std::chrono::milliseconds>(
            it->second.end - std::chrono::steady_clock::now());
    if (remaining.count() <= 0) {
        map.erase(it);
        return 0.0f;
    }
    const double total =
        static_cast<double>(it->second.duration.count());
    if (total <= 0.0) return 0.0f;
    return static_cast<float>(
        std::clamp(static_cast<double>(remaining.count()) / total, 0.0, 1.0));
}

void ItemCooldowns::clearAll() {
    std::lock_guard<std::mutex> lock(mutex());
    entries().clear();
}

} // namespace client
