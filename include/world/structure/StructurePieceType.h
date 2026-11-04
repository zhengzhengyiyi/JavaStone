#pragma once

#include "nbt/CompoundTag.h"

#include <functional>
#include <memory>
#include <string>

namespace world::structure {

class StructureManager;
class StructurePiece;

class StructurePieceType {
private:
    std::string id;
    std::function<std::shared_ptr<StructurePiece>(StructureManager*, std::shared_ptr<nbt::CompoundTag>)> loader;

public:
    StructurePieceType(const std::string& id,
                      std::function<std::shared_ptr<StructurePiece>(StructureManager*, std::shared_ptr<nbt::CompoundTag>)> loader)
        : id(id), loader(loader) {}

    std::shared_ptr<StructurePiece> load(StructureManager* var1, std::shared_ptr<nbt::CompoundTag> var2) {
        return loader(var1, var2);
    }

    const std::string& getId() const { return id; }
};

// Registry for structure piece types
class StructurePieceTypeRegistry {
private:
    static std::vector<std::shared_ptr<StructurePieceType>> types;

public:
    static std::shared_ptr<StructurePieceType> registerType(const std::string& id,
        std::function<std::shared_ptr<StructurePiece>(StructureManager*, std::shared_ptr<nbt::CompoundTag>)> loader);
    static std::shared_ptr<StructurePieceType> getById(const std::string& id);
};

// Predefined structure piece types (will be initialized by generators)
namespace StructurePieceTypes {
    extern std::shared_ptr<StructurePieceType> MINESHAFT_CORRIDOR;
    extern std::shared_ptr<StructurePieceType> MINESHAFT_CROSSING;
    extern std::shared_ptr<StructurePieceType> MINESHAFT_ROOM;
    extern std::shared_ptr<StructurePieceType> MINESHAFT_STAIRS;
    extern std::shared_ptr<StructurePieceType> PILLAGER_OUTPOST;
    extern std::shared_ptr<StructurePieceType> VILLAGE;
    extern std::shared_ptr<StructurePieceType> NETHER_FORTRESS_BRIDGE_CROSSING;
    extern std::shared_ptr<StructurePieceType> NETHER_FORTRESS_BRIDGE_END;
    extern std::shared_ptr<StructurePieceType> NETHER_FORTRESS_BRIDGE;
    extern std::shared_ptr<StructurePieceType> NETHER_FORTRESS_CORRIDOR_STAIRS;
    extern std::shared_ptr<StructurePieceType> NETHER_FORTRESS_CORRIDOR_BALCONY;
    extern std::shared_ptr<StructurePieceType> NETHER_FORTRESS_CORRIDOR_EXIT;
    extern std::shared_ptr<StructurePieceType> NETHER_FORTRESS_CORRIDOR_CROSSING;
    extern std::shared_ptr<StructurePieceType> NETHER_FORTRESS_CORRIDOR_LEFT_TURN;
    extern std::shared_ptr<StructurePieceType> NETHER_FORTRESS_SMALL_CORRIDOR;
    extern std::shared_ptr<StructurePieceType> NETHER_FORTRESS_CORRIDOR_RIGHT_TURN;
    extern std::shared_ptr<StructurePieceType> NETHER_FORTRESS_CORRIDOR_NETHER_WARTS_ROOM;
    extern std::shared_ptr<StructurePieceType> NETHER_FORTRESS_BRIDGE_PLATFORM;
    extern std::shared_ptr<StructurePieceType> NETHER_FORTRESS_BRIDGE_SMALL_CROSSING;
    extern std::shared_ptr<StructurePieceType> NETHER_FORTRESS_BRIDGE_STAIRS;
    extern std::shared_ptr<StructurePieceType> NETHER_FORTRESS_START;
    extern std::shared_ptr<StructurePieceType> STRONGHOLD_CHEST_CORRIDOR;
    extern std::shared_ptr<StructurePieceType> STRONGHOLD_SMALL_CORRIDOR;
    extern std::shared_ptr<StructurePieceType> STRONGHOLD_FIVE_WAY_CROSSING;
    extern std::shared_ptr<StructurePieceType> STRONGHOLD_LEFT_TURN;
    extern std::shared_ptr<StructurePieceType> STRONGHOLD_LIBRARY;
    extern std::shared_ptr<StructurePieceType> STRONGHOLD_PORTAL_ROOM;
    extern std::shared_ptr<StructurePieceType> STRONGHOLD_PRISON_HALL;
    extern std::shared_ptr<StructurePieceType> STRONGHOLD_RIGHT_TURN;
    extern std::shared_ptr<StructurePieceType> STRONGHOLD_SQUARE_ROOM;
    extern std::shared_ptr<StructurePieceType> STRONGHOLD_SPIRAL_STAIRCASE;
    extern std::shared_ptr<StructurePieceType> STRONGHOLD_START;
    extern std::shared_ptr<StructurePieceType> STRONGHOLD_CORRIDOR;
    extern std::shared_ptr<StructurePieceType> STRONGHOLD_STAIRS;
    extern std::shared_ptr<StructurePieceType> JUNGLE_TEMPLE;
    extern std::shared_ptr<StructurePieceType> OCEAN_TEMPLE;
    extern std::shared_ptr<StructurePieceType> IGLOO;
    extern std::shared_ptr<StructurePieceType> SWAMP_HUT;
    extern std::shared_ptr<StructurePieceType> DESERT_TEMPLE;
    extern std::shared_ptr<StructurePieceType> OCEAN_MONUMENT_BASE;
    extern std::shared_ptr<StructurePieceType> OCEAN_MONUMENT_CORE_ROOM;
    extern std::shared_ptr<StructurePieceType> OCEAN_MONUMENT_DOUBLE_X_ROOM;
    extern std::shared_ptr<StructurePieceType> OCEAN_MONUMENT_DOUBLE_X_Y_ROOM;
    extern std::shared_ptr<StructurePieceType> OCEAN_MONUMENT_DOUBLE_Y_ROOM;
    extern std::shared_ptr<StructurePieceType> OCEAN_MONUMENT_DOUBLE_Y_Z_ROOM;
    extern std::shared_ptr<StructurePieceType> OCEAN_MONUMENT_DOUBLE_Z_ROOM;
    extern std::shared_ptr<StructurePieceType> OCEAN_MONUMENT_ENTRY_ROOM;
    extern std::shared_ptr<StructurePieceType> OCEAN_MONUMENT_PENTHOUSE;
    extern std::shared_ptr<StructurePieceType> OCEAN_MONUMENT_SIMPLE_ROOM;
    extern std::shared_ptr<StructurePieceType> OCEAN_MONUMENT_SIMPLE_TOP_ROOM;
    extern std::shared_ptr<StructurePieceType> OCEAN_MONUMENT_WING_ROOM;
    extern std::shared_ptr<StructurePieceType> END_CITY;
    extern std::shared_ptr<StructurePieceType> WOODLAND_MANSION;
    extern std::shared_ptr<StructurePieceType> BURIED_TREASURE;
    extern std::shared_ptr<StructurePieceType> SHIPWRECK;

    void initialize();
}

} // namespace world::structure
