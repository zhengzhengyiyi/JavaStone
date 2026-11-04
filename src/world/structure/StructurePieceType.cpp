#include "world/structure/StructurePieceType.h"
#include "nbt/CompoundTag.h"

namespace world::structure {
namespace StructurePieceTypes {

std::shared_ptr<StructurePieceType> MINESHAFT_CORRIDOR =
    std::make_shared<StructurePieceType>("mineshaft_corridor", [](StructureManager*, std::shared_ptr<nbt::CompoundTag>) { return nullptr; });
std::shared_ptr<StructurePieceType> MINESHAFT_CROSSING =
    std::make_shared<StructurePieceType>("mineshaft_crossing", [](StructureManager*, std::shared_ptr<nbt::CompoundTag>) { return nullptr; });
std::shared_ptr<StructurePieceType> MINESHAFT_ROOM =
    std::make_shared<StructurePieceType>("mineshaft_room", [](StructureManager*, std::shared_ptr<nbt::CompoundTag>) { return nullptr; });
std::shared_ptr<StructurePieceType> MINESHAFT_STAIRS =
    std::make_shared<StructurePieceType>("mineshaft_stairs", [](StructureManager*, std::shared_ptr<nbt::CompoundTag>) { return nullptr; });
std::shared_ptr<StructurePieceType> PILLAGER_OUTPOST =
    std::make_shared<StructurePieceType>("pillager_outpost", [](StructureManager*, std::shared_ptr<nbt::CompoundTag>) { return nullptr; });
std::shared_ptr<StructurePieceType> VILLAGE =
    std::make_shared<StructurePieceType>("village", [](StructureManager*, std::shared_ptr<nbt::CompoundTag>) { return nullptr; });
std::shared_ptr<StructurePieceType> NETHER_FORTRESS_BRIDGE_CROSSING =
    std::make_shared<StructurePieceType>("nether_fortress_bridge_crossing", [](StructureManager*, std::shared_ptr<nbt::CompoundTag>) { return nullptr; });
std::shared_ptr<StructurePieceType> NETHER_FORTRESS_BRIDGE_END =
    std::make_shared<StructurePieceType>("nether_fortress_bridge_end", [](StructureManager*, std::shared_ptr<nbt::CompoundTag>) { return nullptr; });
std::shared_ptr<StructurePieceType> NETHER_FORTRESS_BRIDGE =
    std::make_shared<StructurePieceType>("nether_fortress_bridge", [](StructureManager*, std::shared_ptr<nbt::CompoundTag>) { return nullptr; });
std::shared_ptr<StructurePieceType> NETHER_FORTRESS_CORRIDOR_STAIRS =
    std::make_shared<StructurePieceType>("nether_fortress_corridor_stairs", [](StructureManager*, std::shared_ptr<nbt::CompoundTag>) { return nullptr; });
std::shared_ptr<StructurePieceType> NETHER_FORTRESS_CORRIDOR_BALCONY =
    std::make_shared<StructurePieceType>("nether_fortress_corridor_balcony", [](StructureManager*, std::shared_ptr<nbt::CompoundTag>) { return nullptr; });
std::shared_ptr<StructurePieceType> NETHER_FORTRESS_CORRIDOR_EXIT =
    std::make_shared<StructurePieceType>("nether_fortress_corridor_exit", [](StructureManager*, std::shared_ptr<nbt::CompoundTag>) { return nullptr; });
std::shared_ptr<StructurePieceType> NETHER_FORTRESS_CORRIDOR_CROSSING =
    std::make_shared<StructurePieceType>("nether_fortress_corridor_crossing", [](StructureManager*, std::shared_ptr<nbt::CompoundTag>) { return nullptr; });
std::shared_ptr<StructurePieceType> NETHER_FORTRESS_CORRIDOR_LEFT_TURN =
    std::make_shared<StructurePieceType>("nether_fortress_corridor_left_turn", [](StructureManager*, std::shared_ptr<nbt::CompoundTag>) { return nullptr; });
std::shared_ptr<StructurePieceType> NETHER_FORTRESS_SMALL_CORRIDOR =
    std::make_shared<StructurePieceType>("nether_fortress_small_corridor", [](StructureManager*, std::shared_ptr<nbt::CompoundTag>) { return nullptr; });
std::shared_ptr<StructurePieceType> NETHER_FORTRESS_CORRIDOR_RIGHT_TURN =
    std::make_shared<StructurePieceType>("nether_fortress_corridor_right_turn", [](StructureManager*, std::shared_ptr<nbt::CompoundTag>) { return nullptr; });
std::shared_ptr<StructurePieceType> NETHER_FORTRESS_CORRIDOR_NETHER_WARTS_ROOM =
    std::make_shared<StructurePieceType>("nether_fortress_corridor_nether_warts_room", [](StructureManager*, std::shared_ptr<nbt::CompoundTag>) { return nullptr; });
std::shared_ptr<StructurePieceType> NETHER_FORTRESS_BRIDGE_PLATFORM =
    std::make_shared<StructurePieceType>("nether_fortress_bridge_platform", [](StructureManager*, std::shared_ptr<nbt::CompoundTag>) { return nullptr; });
std::shared_ptr<StructurePieceType> NETHER_FORTRESS_BRIDGE_SMALL_CROSSING =
    std::make_shared<StructurePieceType>("nether_fortress_bridge_small_crossing", [](StructureManager*, std::shared_ptr<nbt::CompoundTag>) { return nullptr; });
std::shared_ptr<StructurePieceType> NETHER_FORTRESS_BRIDGE_STAIRS =
    std::make_shared<StructurePieceType>("nether_fortress_bridge_stairs", [](StructureManager*, std::shared_ptr<nbt::CompoundTag>) { return nullptr; });
std::shared_ptr<StructurePieceType> NETHER_FORTRESS_START =
    std::make_shared<StructurePieceType>("nether_fortress_start", [](StructureManager*, std::shared_ptr<nbt::CompoundTag>) { return nullptr; });
std::shared_ptr<StructurePieceType> STRONGHOLD_CHEST_CORRIDOR =
    std::make_shared<StructurePieceType>("stronghold_chest_corridor", [](StructureManager*, std::shared_ptr<nbt::CompoundTag>) { return nullptr; });
std::shared_ptr<StructurePieceType> STRONGHOLD_SMALL_CORRIDOR =
    std::make_shared<StructurePieceType>("stronghold_small_corridor", [](StructureManager*, std::shared_ptr<nbt::CompoundTag>) { return nullptr; });
std::shared_ptr<StructurePieceType> STRONGHOLD_FIVE_WAY_CROSSING =
    std::make_shared<StructurePieceType>("stronghold_five_way_crossing", [](StructureManager*, std::shared_ptr<nbt::CompoundTag>) { return nullptr; });
std::shared_ptr<StructurePieceType> STRONGHOLD_LEFT_TURN =
    std::make_shared<StructurePieceType>("stronghold_left_turn", [](StructureManager*, std::shared_ptr<nbt::CompoundTag>) { return nullptr; });
std::shared_ptr<StructurePieceType> STRONGHOLD_LIBRARY =
    std::make_shared<StructurePieceType>("stronghold_library", [](StructureManager*, std::shared_ptr<nbt::CompoundTag>) { return nullptr; });
std::shared_ptr<StructurePieceType> STRONGHOLD_PORTAL_ROOM =
    std::make_shared<StructurePieceType>("stronghold_portal_room", [](StructureManager*, std::shared_ptr<nbt::CompoundTag>) { return nullptr; });
std::shared_ptr<StructurePieceType> STRONGHOLD_PRISON_HALL =
    std::make_shared<StructurePieceType>("stronghold_prison_hall", [](StructureManager*, std::shared_ptr<nbt::CompoundTag>) { return nullptr; });
std::shared_ptr<StructurePieceType> STRONGHOLD_RIGHT_TURN =
    std::make_shared<StructurePieceType>("stronghold_right_turn", [](StructureManager*, std::shared_ptr<nbt::CompoundTag>) { return nullptr; });
std::shared_ptr<StructurePieceType> STRONGHOLD_SQUARE_ROOM =
    std::make_shared<StructurePieceType>("stronghold_square_room", [](StructureManager*, std::shared_ptr<nbt::CompoundTag>) { return nullptr; });
std::shared_ptr<StructurePieceType> STRONGHOLD_SPIRAL_STAIRCASE =
    std::make_shared<StructurePieceType>("stronghold_spiral_staircase", [](StructureManager*, std::shared_ptr<nbt::CompoundTag>) { return nullptr; });
std::shared_ptr<StructurePieceType> STRONGHOLD_START =
    std::make_shared<StructurePieceType>("stronghold_start", [](StructureManager*, std::shared_ptr<nbt::CompoundTag>) { return nullptr; });
std::shared_ptr<StructurePieceType> STRONGHOLD_CORRIDOR =
    std::make_shared<StructurePieceType>("stronghold_corridor", [](StructureManager*, std::shared_ptr<nbt::CompoundTag>) { return nullptr; });
std::shared_ptr<StructurePieceType> STRONGHOLD_STAIRS =
    std::make_shared<StructurePieceType>("stronghold_stairs", [](StructureManager*, std::shared_ptr<nbt::CompoundTag>) { return nullptr; });
std::shared_ptr<StructurePieceType> JUNGLE_TEMPLE =
    std::make_shared<StructurePieceType>("jungle_temple", [](StructureManager*, std::shared_ptr<nbt::CompoundTag>) { return nullptr; });
std::shared_ptr<StructurePieceType> OCEAN_TEMPLE =
    std::make_shared<StructurePieceType>("ocean_temple", [](StructureManager*, std::shared_ptr<nbt::CompoundTag>) { return nullptr; });
std::shared_ptr<StructurePieceType> IGLOO =
    std::make_shared<StructurePieceType>("igloo", [](StructureManager*, std::shared_ptr<nbt::CompoundTag>) { return nullptr; });
std::shared_ptr<StructurePieceType> SWAMP_HUT =
    std::make_shared<StructurePieceType>("swamp_hut", [](StructureManager*, std::shared_ptr<nbt::CompoundTag>) { return nullptr; });
std::shared_ptr<StructurePieceType> DESERT_TEMPLE =
    std::make_shared<StructurePieceType>("desert_temple", [](StructureManager*, std::shared_ptr<nbt::CompoundTag>) { return nullptr; });
std::shared_ptr<StructurePieceType> OCEAN_MONUMENT_BASE =
    std::make_shared<StructurePieceType>("ocean_monument_base", [](StructureManager*, std::shared_ptr<nbt::CompoundTag>) { return nullptr; });
std::shared_ptr<StructurePieceType> OCEAN_MONUMENT_CORE_ROOM =
    std::make_shared<StructurePieceType>("ocean_monument_core_room", [](StructureManager*, std::shared_ptr<nbt::CompoundTag>) { return nullptr; });
std::shared_ptr<StructurePieceType> OCEAN_MONUMENT_DOUBLE_X_ROOM =
    std::make_shared<StructurePieceType>("ocean_monument_double_x_room", [](StructureManager*, std::shared_ptr<nbt::CompoundTag>) { return nullptr; });
std::shared_ptr<StructurePieceType> OCEAN_MONUMENT_DOUBLE_X_Y_ROOM =
    std::make_shared<StructurePieceType>("ocean_monument_double_x_y_room", [](StructureManager*, std::shared_ptr<nbt::CompoundTag>) { return nullptr; });
std::shared_ptr<StructurePieceType> OCEAN_MONUMENT_DOUBLE_Y_ROOM =
    std::make_shared<StructurePieceType>("ocean_monument_double_y_room", [](StructureManager*, std::shared_ptr<nbt::CompoundTag>) { return nullptr; });
std::shared_ptr<StructurePieceType> OCEAN_MONUMENT_DOUBLE_Y_Z_ROOM =
    std::make_shared<StructurePieceType>("ocean_monument_double_y_z_room", [](StructureManager*, std::shared_ptr<nbt::CompoundTag>) { return nullptr; });
std::shared_ptr<StructurePieceType> OCEAN_MONUMENT_DOUBLE_Z_ROOM =
    std::make_shared<StructurePieceType>("ocean_monument_double_z_room", [](StructureManager*, std::shared_ptr<nbt::CompoundTag>) { return nullptr; });
std::shared_ptr<StructurePieceType> OCEAN_MONUMENT_ENTRY_ROOM =
    std::make_shared<StructurePieceType>("ocean_monument_entry_room", [](StructureManager*, std::shared_ptr<nbt::CompoundTag>) { return nullptr; });
std::shared_ptr<StructurePieceType> OCEAN_MONUMENT_PENTHOUSE =
    std::make_shared<StructurePieceType>("ocean_monument_penthouse", [](StructureManager*, std::shared_ptr<nbt::CompoundTag>) { return nullptr; });
std::shared_ptr<StructurePieceType> OCEAN_MONUMENT_SIMPLE_ROOM =
    std::make_shared<StructurePieceType>("ocean_monument_simple_room", [](StructureManager*, std::shared_ptr<nbt::CompoundTag>) { return nullptr; });
std::shared_ptr<StructurePieceType> OCEAN_MONUMENT_SIMPLE_TOP_ROOM =
    std::make_shared<StructurePieceType>("ocean_monument_simple_top_room", [](StructureManager*, std::shared_ptr<nbt::CompoundTag>) { return nullptr; });
std::shared_ptr<StructurePieceType> OCEAN_MONUMENT_WING_ROOM =
    std::make_shared<StructurePieceType>("ocean_monument_wing_room", [](StructureManager*, std::shared_ptr<nbt::CompoundTag>) { return nullptr; });
std::shared_ptr<StructurePieceType> END_CITY =
    std::make_shared<StructurePieceType>("end_city", [](StructureManager*, std::shared_ptr<nbt::CompoundTag>) { return nullptr; });
std::shared_ptr<StructurePieceType> WOODLAND_MANSION =
    std::make_shared<StructurePieceType>("woodland_mansion", [](StructureManager*, std::shared_ptr<nbt::CompoundTag>) { return nullptr; });
std::shared_ptr<StructurePieceType> BURIED_TREASURE =
    std::make_shared<StructurePieceType>("buried_treasure", [](StructureManager*, std::shared_ptr<nbt::CompoundTag>) { return nullptr; });
std::shared_ptr<StructurePieceType> SHIPWRECK =
    std::make_shared<StructurePieceType>("shipwreck", [](StructureManager*, std::shared_ptr<nbt::CompoundTag>) { return nullptr; });

void initialize() {}

} // namespace StructurePieceTypes
} // namespace world::structure
