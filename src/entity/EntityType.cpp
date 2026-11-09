#include "entity/EntityType.h"

#include <cctype>
#include <utility>

namespace entity {

namespace {

std::string displayNameFor(const std::string& identifier) {
    std::string name = identifier.substr(identifier.find(':') + 1);
    bool capitalize = true;
    for (char& c : name) {
        if (c == '_') {
            c = ' ';
            capitalize = true;
        } else if (capitalize) {
            c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
            capitalize = false;
        }
    }
    return name;
}

} // namespace

util::Registry<EntityTypeDefinition>& EntityTypes::registry() {
    static util::Registry<EntityTypeDefinition> reg = [] {
        util::Registry<EntityTypeDefinition> r;
        // Register in PassiveAnimalKind order so rawId == kind value.
        r.registerObject("minecraft:cow",   {"minecraft:cow",   PassiveAnimalKind::COW,   "Cow"});
        r.registerObject("minecraft:sheep", {"minecraft:sheep", PassiveAnimalKind::SHEEP, "Sheep"});
        r.registerObject("minecraft:pig",   {"minecraft:pig",   PassiveAnimalKind::PIG,   "Pig"});
        // Java EntityType.ITEM — non-living dropped item entity.
        r.registerObject("minecraft:item",  {"minecraft:item",  PassiveAnimalKind::COW,   "Item",
                                             EntityTypeDefinition::Category::Item});
        return r;
    }();
    return reg;
}

void EntityTypes::initialize() {
    (void)registry(); // force lazy registration
}

EntityTypeDefinition& EntityTypes::registerType(EntityTypeDefinition def) {
    if (def.displayName.empty()) def.displayName = displayNameFor(def.identifier);
    return registry().registerObject(def.identifier, std::move(def));
}

const EntityTypeDefinition* EntityTypes::byKind(PassiveAnimalKind kind) {
    return registry().value(static_cast<int>(kind));
}

const EntityTypeDefinition* EntityTypes::byId(int rawId) {
    return registry().value(rawId);
}

const EntityTypeDefinition* EntityTypes::byIdentifier(std::string_view identifier) {
    std::string needle(identifier);
    constexpr std::string_view prefix = "minecraft:";
    if (needle.rfind(prefix, 0) != 0) needle = std::string(prefix) + needle;
    return registry().value(needle);
}

int EntityTypes::idForKind(PassiveAnimalKind kind) {
    return static_cast<int>(kind);
}

PassiveAnimalKind EntityTypes::kindForId(int rawId) {
    if (const EntityTypeDefinition* def = byId(rawId)) return def->kind;
    return PassiveAnimalKind::COW;
}

int EntityTypes::itemEntityTypeId() {
    return registry().getId("minecraft:item");
}

bool EntityTypes::isItemEntityType(int rawId) {
    const EntityTypeDefinition* def = byId(rawId);
    return def && def->category == EntityTypeDefinition::Category::Item;
}

std::size_t EntityTypes::count() {
    return registry().size();
}

} // namespace entity
