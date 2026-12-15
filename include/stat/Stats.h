#pragma once

#include <cstdint>
#include <filesystem>
#include <map>
#include <string>
#include <vector>

namespace stat {

// Java StatFormatter kinds (net.minecraft.stat.StatFormatter).
enum class Format { Default, DivideByTen, Distance, Time };

// One CUSTOM-stat registry entry, in Java Stats.java declaration order —
// the order the General tab lists them and CUSTOM_STAT raw ids follow.
struct CustomStat {
    const char* id;       // namespaced, e.g. "minecraft:jump"
    Format format;
};

// Java Stats.java CUSTOM registration order.
const std::vector<CustomStat>& customStats();

// Formats a raw stat value like Java's StatFormatter (DEFAULT groups with
// thousands separators, DIVIDE_BY_TEN shows value*0.1 with 2 decimals,
// DISTANCE converts cm→m→km, TIME converts ticks→s→m→h→d→y).
std::string formatValue(Format format, int value);

// StatHandler mirrors Java's net.minecraft.stat.StatHandler: a flat map of
// "type:value" -> count where type is one of mined/crafted/used/broken/
// picked_up/dropped/killed/killed_by/custom and value is the namespaced
// block/item/entity identifier (or custom stat id for "custom").
class StatHandler {
public:
    int get(const std::string& type, const std::string& value) const;
    void add(const std::string& type, const std::string& value, int delta = 1);
    // Server-authoritative values from StatisticsS2CPacket replace the
    // locally recorded count (Java's StatHandler.setStat). Virtual so
    // ServerStatHandler can mark the stat dirty for the next sendStats.
    virtual void set(const std::string& type, const std::string& value, int count);
    int getCustom(const std::string& id) const;   // "minecraft:jump"
    void addCustom(const std::string& id, int delta = 1);

    // All recorded stats as "type:value" -> count (for the stats screen).
    const std::map<std::string, int>& entries() const { return stats_; }

    // Java persists stats to stats/<player>.json; the JSON nests counts by
    // stat type name. dataVersion is our own format marker.
    void load(const std::filesystem::path& path);
    void save(const std::filesystem::path& path) const;

private:
    static std::string key(const std::string& type, const std::string& value) {
        return type + ":" + value;
    }
    std::map<std::string, int> stats_;
};

// The client's single stat handler (Java's ClientStatHandler on
// MinecraftClient), shared by the recorder hooks and StatsScreen.
StatHandler& handler();

inline void record(const std::string& type, const std::string& value, int delta = 1) {
    handler().add(type, value, delta);
}
inline void recordCustom(const char* id, int delta = 1) {
    handler().addCustom(id, delta);
}

} // namespace stat
