#include "village/PointOfInterest.h"

namespace village {

VillagerProfession professionForJobBlock(std::string_view blockName) {
    // Java PointOfInterestType registrations (VillagerProfession.java /
    // PointOfInterestType.java): each profession's workStation POI is a
    // single block type.
    if (blockName == "minecraft:blast_furnace") return VillagerProfession::Armorer;
    if (blockName == "minecraft:smoker") return VillagerProfession::Butcher;
    if (blockName == "minecraft:cartography_table") return VillagerProfession::Cartographer;
    if (blockName == "minecraft:brewing_stand") return VillagerProfession::Cleric;
    if (blockName == "minecraft:composter") return VillagerProfession::Farmer;
    if (blockName == "minecraft:barrel") return VillagerProfession::Fisherman;
    if (blockName == "minecraft:fletching_table") return VillagerProfession::Fletcher;
    if (blockName == "minecraft:cauldron") return VillagerProfession::Leatherworker;
    if (blockName == "minecraft:lectern") return VillagerProfession::Librarian;
    if (blockName == "minecraft:stonecutter") return VillagerProfession::Mason;
    if (blockName == "minecraft:loom") return VillagerProfession::Shepherd;
    if (blockName == "minecraft:smithing_table") return VillagerProfession::Toolsmith;
    if (blockName == "minecraft:grindstone") return VillagerProfession::Weaponsmith;
    return VillagerProfession::None;
}

bool isJobSiteBlock(std::string_view blockName) {
    return professionForJobBlock(blockName) != VillagerProfession::None;
}

} // namespace village
