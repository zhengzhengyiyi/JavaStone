#include "world/WorldGenSettings.h"

#include <atomic>
#include <cctype>
#include <mutex>

namespace world {

namespace {
WorldGenSettings g_activeSettings;
std::mutex g_activeSettingsMutex;
// Mirrors g_activeSettings.type for lock-free hot-path checks.
std::atomic<int> g_activeType{0};
} // namespace

void setActiveWorldGenSettings(const WorldGenSettings& settings) {
    std::lock_guard<std::mutex> lock(g_activeSettingsMutex);
    g_activeSettings = settings;
    g_activeType.store(static_cast<int>(settings.type));
}

WorldGenSettings activeWorldGenSettings() {
    std::lock_guard<std::mutex> lock(g_activeSettingsMutex);
    return g_activeSettings;
}

std::string activeFlatWorldBiome() {
    if (g_activeType.load() != static_cast<int>(WorldGeneratorType::Flat))
        return {};
    std::lock_guard<std::mutex> lock(g_activeSettingsMutex);
    return g_activeSettings.type == WorldGeneratorType::Flat
        ? g_activeSettings.flat.biome : std::string();
}

bool activeIsFlatWorld() {
    return g_activeType.load() == static_cast<int>(WorldGeneratorType::Flat);
}

bool activeIsDebugWorld() {
    return g_activeType.load() ==
        static_cast<int>(WorldGeneratorType::DebugAllBlockStates);
}

std::string activeForcedWorldBiome() {
    const int type = g_activeType.load();
    if (type != static_cast<int>(WorldGeneratorType::Flat) &&
        !isBuffetGeneratorType(static_cast<WorldGeneratorType>(type)))
        return {};
    std::lock_guard<std::mutex> lock(g_activeSettingsMutex);
    if (g_activeSettings.type == WorldGeneratorType::Flat)
        return g_activeSettings.flat.biome;
    if (isBuffetGeneratorType(g_activeSettings.type) &&
        !g_activeSettings.buffet.biomes.empty())
        return g_activeSettings.buffet.biomes.front();
    return {};
}

bool isBuffetGeneratorType(WorldGeneratorType type) {
    return type == WorldGeneratorType::Buffet ||
           type == WorldGeneratorType::SingleBiomeSurface ||
           type == WorldGeneratorType::SingleBiomeCaves ||
           type == WorldGeneratorType::SingleBiomeFloatingIslands;
}

namespace {

constexpr GeneratorTypeInfo kTypes[] = {
    {WorldGeneratorType::Default,            "default",            "default",            1, true,  true,  false, false},
    {WorldGeneratorType::Flat,               "flat",               "flat",               0, true,  false, false, true},
    {WorldGeneratorType::LargeBiomes,        "largeBiomes",        "largeBiomes",        0, true,  false, false, false},
    {WorldGeneratorType::Amplified,          "amplified",          "amplified",          0, true,  false, true,  false},
    {WorldGeneratorType::Customized,         "customized",         "normal",             0, false, false, false, true},
    {WorldGeneratorType::Buffet,             "buffet",             "buffet",             0, true,  false, false, true},
    {WorldGeneratorType::DebugAllBlockStates,"debug_all_block_states","debug_all_block_states",0,true,false,false,false},
    {WorldGeneratorType::Default11,          "default_1_1",        "default_1_1",        0, false, false, false, false},
    // Java 1.16.1 GeneratorType entries (VALUES order continues after
    // debug_all_block_states is skipped unless shift is held).
    {WorldGeneratorType::SingleBiomeSurface, "single_biome_surface","single_biome_surface",0,true,false,false,true},
    {WorldGeneratorType::SingleBiomeCaves,   "single_biome_caves", "single_biome_caves",  0,true,false,false,true},
    {WorldGeneratorType::SingleBiomeFloatingIslands,"single_biome_floating_islands","single_biome_floating_islands",0,true,false,false,true},
};

} // namespace

const GeneratorTypeInfo& generatorTypeInfo(WorldGeneratorType type) {
    for (const auto& info : kTypes)
        if (info.type == type) return info;
    return kTypes[0];
}

WorldGeneratorType generatorTypeFromId(int id) {
    for (const auto& info : kTypes)
        if (static_cast<int>(info.type) == id) return info.type;
    return WorldGeneratorType::Default;
}

WorldGeneratorType generatorTypeFromName(const std::string& name) {
    for (const auto& info : kTypes) {
        if (name.size() == std::string(info.name).size()) {
            bool eq = true;
            for (std::size_t i = 0; i < name.size(); ++i)
                if (std::tolower(static_cast<unsigned char>(name[i])) !=
                    std::tolower(static_cast<unsigned char>(info.name[i]))) { eq = false; break; }
            if (eq) return info.type;
        }
    }
    return WorldGeneratorType::Default;
}

WorldGeneratorType generatorTypeFromStoredName(const std::string& name) {
    for (const auto& info : kTypes) {
        if (name.size() == std::string(info.storedName).size()) {
            bool eq = true;
            for (std::size_t i = 0; i < name.size(); ++i)
                if (std::tolower(static_cast<unsigned char>(name[i])) !=
                    std::tolower(static_cast<unsigned char>(info.storedName[i]))) { eq = false; break; }
            if (eq) return info.type;
        }
    }
    return WorldGeneratorType::Default;
}

const char* generatorTypeStoredName(WorldGeneratorType type) {
    return generatorTypeInfo(type).storedName;
}

std::string generatorTypeTranslationKey(WorldGeneratorType type) {
    return std::string("generator.") + generatorTypeInfo(type).name;
}

bool generatorTypeIsVisible(const GeneratorTypeInfo& info) {
    return info.visible;
}

// Java PresetsScreen static block — layers stored bottom-to-top like
// FlatChunkGeneratorConfig.getLayers() (populateNoise fills y=0 upward).
const std::vector<FlatPreset>& flatPresets() {
    static const std::vector<FlatPreset> kPresets = {
        {"classic_flat",
         {{1,"minecraft:bedrock"},{2,"minecraft:dirt"},{1,"minecraft:grass_block"}},
         "minecraft:plains",
         "village"},
        {"tunnelers_dream",
         {{1,"minecraft:bedrock"},{230,"minecraft:stone"},{5,"minecraft:dirt"},{1,"minecraft:grass_block"}},
         "minecraft:mountains",
         "biome_1,dungeon,decoration,stronghold,mineshaft"},
        {"water_world",
         {{1,"minecraft:bedrock"},{5,"minecraft:stone"},{5,"minecraft:dirt"},{5,"minecraft:sand"},{90,"minecraft:water"}},
         "minecraft:deep_ocean",
         "biome_1,oceanmonument"},
        {"overworld",
         {{1,"minecraft:bedrock"},{59,"minecraft:stone"},{3,"minecraft:dirt"},{1,"minecraft:grass_block"}},
         "minecraft:plains",
         "village,biome_1,decoration,stronghold,mineshaft,dungeon,lake,lava_lake,pillager_outpost"},
        {"snowy_kingdom",
         {{1,"minecraft:bedrock"},{59,"minecraft:stone"},{3,"minecraft:dirt"},{1,"minecraft:grass_block"},{1,"minecraft:snow"}},
         "minecraft:snowy_tundra",
         "village,biome_1"},
        {"bottomless_pit",
         {{2,"minecraft:cobblestone"},{3,"minecraft:dirt"},{1,"minecraft:grass_block"}},
         "minecraft:plains",
         "village,biome_1"},
        {"desert",
         {{1,"minecraft:bedrock"},{3,"minecraft:stone"},{52,"minecraft:sandstone"},{8,"minecraft:sand"}},
         "minecraft:desert",
         "village,biome_1,decoration,stronghold,mineshaft,dungeon"},
        {"redstone_ready",
         {{1,"minecraft:bedrock"},{3,"minecraft:stone"},{52,"minecraft:sandstone"}},
         "minecraft:desert",
         ""},
        {"the_void",
         {{1,"minecraft:air"}},
         "minecraft:the_void",
         "decoration"},
    };
    return kPresets;
}

} // namespace world
