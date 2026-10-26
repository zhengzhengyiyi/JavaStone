#pragma once

#include <cstdint>
#include <cstddef>
#include <filesystem>
#include <string>
#include <vector>

namespace block {

enum class BlockId : std::uint16_t {
    AIR = 0,
    BEDROCK = 1,
    STONE = 2,
    DIRT = 3,
    GRASS_BLOCK = 4,
    WATER = 5,
    GRANITE = 6,
    DIORITE = 7,
    ANDESITE = 8,
    COARSE_DIRT = 9,
    PODZOL = 10,
    SAND = 11,
    GRAVEL = 12,
    RED_SAND = 13,
    SANDSTONE = 14,
    SNOW_BLOCK = 15,
    MYCELIUM = 16,
    ICE = 17,
    CLAY = 18
};

struct BlockDefinition {
    BlockId id;
    std::string name;
    bool solid;
    bool fluid;
    bool naturalStone;
    bool naturalDirt;
};

class Blocks {
public:
    // Loads every blockstate asset as a runtime block definition. The first 19
    // IDs stay fixed for world-generation compatibility; remaining names are
    // assigned in sorted resource-name order.
    static void initialize(const std::filesystem::path& blockstatesDirectory);
    static const std::vector<BlockDefinition>& all();
    static std::size_t count();
    static bool contains(const std::string& name);
    static BlockId getId(const std::string& name);
    static const BlockDefinition& get(BlockId id);
    static const BlockDefinition& fromRawId(std::uint16_t id);
    static const BlockDefinition& fromName(const std::string& name);
    static std::string getName(BlockId id);
    static bool isOpaque(BlockId id);
    static bool isNaturalStone(BlockId id);
    static bool isNaturalDirt(BlockId id);
};

}