#pragma once

#include <chrono>
#include <mutex>
#include <unordered_map>

namespace client {

// Java ClientItemCooldownManager (per-player in vanilla; this client has a
// single player). Entries are keyed by item id and store a wall-clock end
// time — the server sends CooldownUpdateS2CPacket(item, ticks) and the
// client derives progress from elapsed real time, like Java's
// CooldownInfo(Util.getMeasuringTimeMs(), duration). Written from the
// network thread, read from the render thread — guarded by a mutex.
class ItemCooldowns {
public:
    // durationTicks <= 0 clears the entry (Java sends cooldown 0).
    static void set(int itemId, int durationTicks);
    static void clear(int itemId);
    // Java getCooldownProgress: 1.0 just started -> 0.0 expired.
    static float progress(int itemId);
    static void clearAll();

private:
    struct Entry {
        std::chrono::steady_clock::time_point end;
        std::chrono::steady_clock::duration duration{std::chrono::milliseconds(0)};
    };
    static std::unordered_map<int, Entry>& entries();
    static std::mutex& mutex();
};

} // namespace client
