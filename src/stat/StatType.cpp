#include "stat/StatType.h"

#include "stat/Stat.h"

namespace stat {

StatType::StatType(std::string id, std::string registryKind)
    : id_(std::move(id)), registryKind_(std::move(registryKind)) {}

bool StatType::hasStat(const std::string& valueId) const {
    return stats_.find(valueId) != stats_.end();
}

Stat& StatType::getOrCreateStat(const std::string& valueId, Format formatter) {
    // Java computeIfAbsent: first formatter wins for a given value.
    auto [it, inserted] = stats_.try_emplace(valueId, this, valueId, formatter);
    return it->second;
}

namespace {

StatType gMined("mined", "block");
StatType gCrafted("crafted", "item");
StatType gUsed("used", "item");
StatType gBroken("broken", "item");
StatType gPickedUp("picked_up", "item");
StatType gDropped("dropped", "item");
StatType gKilled("killed", "entity_type");
StatType gKilledBy("killed_by", "entity_type");
StatType gCustom("custom", "custom_stat");

const StatType* const kAllTypes[] = {
    &gMined, &gCrafted, &gUsed, &gBroken, &gPickedUp,
    &gDropped, &gKilled, &gKilledBy, &gCustom,
};

} // namespace

StatType& minedType() { return gMined; }
StatType& craftedType() { return gCrafted; }
StatType& usedType() { return gUsed; }
StatType& brokenType() { return gBroken; }
StatType& pickedUpType() { return gPickedUp; }
StatType& droppedType() { return gDropped; }
StatType& killedType() { return gKilled; }
StatType& killedByType() { return gKilledBy; }
StatType& customType() { return gCustom; }

StatType* statTypeById(const std::string& id) {
    for (const StatType* type : kAllTypes) {
        if (type->id() == id) return const_cast<StatType*>(type);
    }
    return nullptr;
}

Stat* statFor(const std::string& typeId, const std::string& valueId,
              Format formatter) {
    StatType* type = statTypeById(typeId);
    if (!type) return nullptr;
    return &type->getOrCreateStat(valueId, formatter);
}

} // namespace stat
