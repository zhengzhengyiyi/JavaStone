#pragma once

#include "stat/Stats.h"

#include <map>
#include <memory>
#include <string>

namespace stat {

class Stat;

/**
 * A registry of Stat objects over one value id space. Mirrors
 * net.minecraft.stat.StatType<T>; Java is generic over the backing Registry
 * (BLOCK/ITEM/ENTITY_TYPE/CUSTOM_STAT) — we carry the registry kind as a tag
 * since our value ids are namespaced strings either way.
 */
class StatType {
public:
    // registryKind: "block" | "item" | "entity_type" | "custom_stat".
    StatType(std::string id, std::string registryKind);

    const std::string& id() const { return id_; }
    const std::string& registryKind() const { return registryKind_; }

    // Java StatType.hasStat / getOrCreateStat(key, formatter).
    bool hasStat(const std::string& valueId) const;
    Stat& getOrCreateStat(const std::string& valueId, Format formatter = Format::Default);

    // Java StatType implements Iterable<Stat>: all created stats in
    // creation order is not guaranteed by std::map; callers needing order
    // (StatsScreen) use the dedicated lists instead.
    const std::map<std::string, Stat>& stats() const { return stats_; }

private:
    std::string id_;
    std::string registryKind_;
    std::map<std::string, Stat> stats_; // valueId -> Stat
};

// The eight item/block/entity stat types plus CUSTOM, mirroring
// net.minecraft.stat.Stats fields (registration order).
StatType& minedType();
StatType& craftedType();
StatType& usedType();
StatType& brokenType();
StatType& pickedUpType();
StatType& droppedType();
StatType& killedType();
StatType& killedByType();
StatType& customType();

// Resolve a stat type by its id ("mined", "crafted", ... "custom").
// Returns nullptr for unknown ids.
StatType* statTypeById(const std::string& id);

// Resolve (or create) the Stat for "typeId:valueId" — the typed equivalent of
// StatHandler::get/add/set. Returns nullptr for unknown type ids.
Stat* statFor(const std::string& typeId, const std::string& valueId,
              Format formatter = Format::Default);

} // namespace stat
