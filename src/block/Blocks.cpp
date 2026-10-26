#include "block/Blocks.h"

#include <algorithm>
#include <array>
#include <stdexcept>
#include <system_error>

namespace block {
namespace {

std::vector<BlockDefinition> definitions = {
    {BlockId::AIR, "minecraft:air", false, false, false, false},
    {BlockId::BEDROCK, "minecraft:bedrock", true, false, false, false},
    {BlockId::STONE, "minecraft:stone", true, false, true, false},
    {BlockId::DIRT, "minecraft:dirt", true, false, false, true},
    {BlockId::GRASS_BLOCK, "minecraft:grass_block", true, false, false, true},
    {BlockId::WATER, "minecraft:water", false, true, false, false},
    {BlockId::GRANITE, "minecraft:granite", true, false, true, false},
    {BlockId::DIORITE, "minecraft:diorite", true, false, true, false},
    {BlockId::ANDESITE, "minecraft:andesite", true, false, true, false},
    {BlockId::COARSE_DIRT, "minecraft:coarse_dirt", true, false, false, true},
    {BlockId::PODZOL, "minecraft:podzol", true, false, false, true},
    {BlockId::SAND, "minecraft:sand", true, false, false, false},
    {BlockId::GRAVEL, "minecraft:gravel", true, false, false, false},
    {BlockId::RED_SAND, "minecraft:red_sand", true, false, false, false},
    {BlockId::SANDSTONE, "minecraft:sandstone", true, false, true, false},
    {BlockId::SNOW_BLOCK, "minecraft:snow_block", true, false, false, false},
    {BlockId::MYCELIUM, "minecraft:mycelium", true, false, false, true},
    {BlockId::ICE, "minecraft:ice", true, false, false, false},
    {BlockId::CLAY, "minecraft:clay", true, false, false, false}
};

bool containsName(const std::string& name) {
    return std::any_of(definitions.begin(), definitions.end(), [&](const BlockDefinition& block) {
        return block.name == name;
    });
}

bool isNonSolidName(const std::string& name) {
    static const std::array<const char*, 27> prefixes = {
        "air", "cave_air", "void_air", "water", "lava", "seagrass", "tall_seagrass",
        "kelp", "kelp_plant", "grass", "fern", "dead_bush", "dandelion", "poppy",
        "blue_orchid", "allium", "azure_bluet", "tulip", "oxeye_daisy", "cornflower",
        "wither_rose", "lily_of_the_valley", "sapling", "flower", "torch", "wall_torch",
        "redstone_torch"
    };
    for (const char* prefix : prefixes) {
        if (name == prefix || name.rfind(std::string(prefix) + "_", 0) == 0) return true;
    }
    return name.find("_wall_sign") != std::string::npos || name.find("_sign") != std::string::npos ||
           name.find("_wall_head") != std::string::npos || name.find("_wall_skull") != std::string::npos ||
           name.find("_pane") != std::string::npos || name.find("_fence") != std::string::npos ||
           name.find("_wall") != std::string::npos || name.find("_button") != std::string::npos ||
           name.find("_pressure_plate") != std::string::npos || name.find("_door") != std::string::npos ||
           name.find("_trapdoor") != std::string::npos || name.find("_rail") != std::string::npos ||
           name.find("_carpet") != std::string::npos || name.find("_bed") != std::string::npos;
}

bool isNaturalStoneName(const std::string& name) {
    return name == "stone" || name == "granite" || name == "diorite" || name == "andesite";
}

bool isNaturalDirtName(const std::string& name) {
    return name == "dirt" || name == "coarse_dirt" || name == "podzol" || name == "grass_block" ||
           name == "mycelium";
}

}

void Blocks::initialize(const std::filesystem::path& blockstatesDirectory) {
    std::error_code error;
    if (!std::filesystem::is_directory(blockstatesDirectory, error)) {
        throw std::runtime_error("Blockstates directory not found: " + blockstatesDirectory.string());
    }

    std::vector<std::string> names;
    for (std::filesystem::directory_iterator entry(blockstatesDirectory, error), end;
         !error && entry != end; entry.increment(error)) {
        if (!entry->is_regular_file(error) || entry->path().extension() != ".json") continue;
        const std::string name = entry->path().stem().string();
        if (name == "block" || name == "item_frame") continue;
        names.push_back(name);
    }
    std::sort(names.begin(), names.end());
    names.erase(std::unique(names.begin(), names.end()), names.end());

    constexpr std::size_t maxRawId = 4095;
    if (names.size() > maxRawId + 1 - definitions.size()) {
        throw std::runtime_error("Block registry exceeds the 12-bit block ID range");
    }

    for (const std::string& name : names) {
        const std::string resourceName = "minecraft:" + name;
        if (containsName(resourceName)) continue;
        const auto rawId = static_cast<std::uint16_t>(definitions.size());
        const bool nonSolid = isNonSolidName(name);
        const bool fluid = name == "water" || name == "lava" || name == "bubble_column";
        definitions.push_back({static_cast<BlockId>(rawId), resourceName, !nonSolid, fluid,
                               isNaturalStoneName(name), isNaturalDirtName(name)});
    }
}

const std::vector<BlockDefinition>& Blocks::all() {
    return definitions;
}

std::size_t Blocks::count() {
    return definitions.size();
}

bool Blocks::contains(const std::string& name) {
    const std::string resourceName = name.find(':') == std::string::npos ? "minecraft:" + name : name;
    return std::any_of(definitions.begin(), definitions.end(), [&](const BlockDefinition& definition) {
        return definition.name == resourceName;
    });
}

BlockId Blocks::getId(const std::string& name) {
    return fromName(name).id;
}

const BlockDefinition& Blocks::get(BlockId id) {
    const auto index = static_cast<std::size_t>(id);
    return index < definitions.size() ? definitions[index] : definitions.front();
}

const BlockDefinition& Blocks::fromRawId(std::uint16_t id) {
    return get(static_cast<BlockId>(id));
}

const BlockDefinition& Blocks::fromName(const std::string& name) {
    const std::string resourceName = name.find(':') == std::string::npos ? "minecraft:" + name : name;
    const auto found = std::find_if(definitions.begin(), definitions.end(), [&](const BlockDefinition& block) {
        return block.name == resourceName;
    });
    return found == definitions.end() ? definitions.front() : *found;
}

std::string Blocks::getName(BlockId id) {
    return get(id).name;
}

bool Blocks::isOpaque(BlockId id) { return get(id).solid; }
bool Blocks::isNaturalStone(BlockId id) { return get(id).naturalStone; }
bool Blocks::isNaturalDirt(BlockId id) { return get(id).naturalDirt; }

}