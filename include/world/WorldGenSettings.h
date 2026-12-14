#pragma once

#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace world {

// Java net.minecraft.world.level.LevelGeneratorType — the world-type
// cycler on CreateWorldScreen's "World Type" button. Ids and stored
// names match vanilla 1.14.4 so level.dat stays compatible.
enum class WorldGeneratorType : int {
    Default = 0,
    Flat = 1,
    LargeBiomes = 2,
    Amplified = 3,
    Customized = 4,
    Buffet = 5,
    DebugAllBlockStates = 6,
    Default11 = 8,
    // Java 1.16.1 GeneratorType.VALUES: the three single-biome buffet
    // variants (FixedBiomeSource + surface/caves/floating_islands chunk
    // generator presets). Stored through the same generatorOptions codec
    // as Buffet.
    SingleBiomeSurface = 9,
    SingleBiomeCaves = 10,
    SingleBiomeFloatingIslands = 11,
};

// Java LevelGeneratorType.TYPES metadata.
struct GeneratorTypeInfo {
    WorldGeneratorType type;
    const char* name;          // "default", "flat", ...
    const char* storedName;    // level.dat generatorName ("normal" for customized)
    int version;
    bool visible;
    bool versioned;
    bool hasInfo;
    bool customizable;
};

const GeneratorTypeInfo& generatorTypeInfo(WorldGeneratorType type);
WorldGeneratorType generatorTypeFromId(int id);
// Java LevelGeneratorType.getTypeFromName — case-insensitive on `name`.
WorldGeneratorType generatorTypeFromName(const std::string& name);
// Matches LevelGeneratorType.getStoredName() (level.dat generatorName).
WorldGeneratorType generatorTypeFromStoredName(const std::string& name);
const char* generatorTypeStoredName(WorldGeneratorType type);
// Java getTranslationKey(): "generator.<name>".
std::string generatorTypeTranslationKey(WorldGeneratorType type);
// Java isVisible() + the debug-type shift-check is applied by callers.
bool generatorTypeIsVisible(const GeneratorTypeInfo& info);

// ---- generatorOptions (level.dat "generatorOptions" compound) ----

// Java FlatChunkGeneratorLayer: a run of `height` blocks of `block`.
struct FlatLayer {
    int height = 1;
    std::string block = "minecraft:grass_block";
};

// Java FlatChunkGeneratorConfig: layers + biome + enabled structures.
struct FlatWorldOptions {
    std::vector<FlatLayer> layers;
    std::string biome = "minecraft:plains";
    // structure name -> {key: value} (e.g. "village" -> {"size": "1"}).
    std::map<std::string, std::map<std::string, std::string>> structures;
};

// Java buffet generatorOptions: biome_source + chunk_generator + blocks.
struct BuffetWorldOptions {
    // "fixed" | "checkerboard" | "vanilla_layered" (BiomeSourceType names)
    std::string biomeSourceType = "fixed";
    std::vector<std::string> biomes = {"minecraft:ocean"};
    int biomeSize = 2;  // checkerboard cell size in chunks
    // "overworld" | "caves" | "floating_islands" (Java ChunkGeneratorType
    // Preset ids stored in level.dat's chunk_generator compound)
    std::string generatorType = "overworld";
    std::string defaultBlock = "minecraft:stone";
    std::string defaultFluid = "minecraft:water";
};

// Java LevelInfo fields that affect world generation, carried from
// CreateWorldScreen through world creation into level.dat and the
// chunk generators.
struct WorldGenSettings {
    WorldGeneratorType type = WorldGeneratorType::Default;
    bool structures = true;    // level.dat MapFeatures
    bool bonusChest = false;   // one-time spawn_bonus_chest near world spawn
    FlatWorldOptions flat;
    BuffetWorldOptions buffet;
};

// Java CreateWorldScreen.createLevel() inputs — everything the world-creation
// screen collects before LevelInfo/GeneratorOptions are built. Carried from
// the GUI through world creation into level.dat and the chunk generators.
struct WorldCreationOptions {
    std::string levelName;
    std::string seedText;          // raw seed field text (Java seed parsing)
    std::string gameMode = "survival";  // "survival"|"creative"|"adventure"|"spectator"
    bool hardcore = false;         // Java hardcore mode (forces survival+hard)
    int difficulty = 2;            // 0 peaceful .. 3 hard
    bool allowCommands = false;    // level.dat allowCommands (cheats toggle)
    bool structures = true;        // generate structures (MapFeatures)
    bool bonusChest = false;       // spawn bonus chest
    WorldGeneratorType generatorType = WorldGeneratorType::Default;
    FlatWorldOptions flat;
    BuffetWorldOptions buffet;
    // Java has a single world seed for every dimension; this engine adds
    // an optional Nether-only seed (the End always follows the
    // Overworld). Empty text = Nether reuses the Overworld seed.
    std::string netherSeedText;
    // Java debug_all_block_states world: spectator/peaceful, cheats on,
    // and the doDaylightCycle game rule forced off in level.dat.
    bool debugWorld = false;
};

// Default flat preset (Java FlatWorldGenerator / preset "classic_flat"-ish
// default layers used when no options are stored): bedrock is NOT part of
// the layer list in 1.14 — the vanilla default preset is:
//   1*bedrock? — see FlatPreset list; Java's default flat config from
//   CustomizeFlatLevelScreen starts with the "Overworld" preset.
// We expose the same preset table the customize screen offers.
struct FlatPreset {
    const char* name;   // translation suffix under createWorld.customize.preset.*
    std::vector<FlatLayer> layers;
    const char* biome;      // minecraft:* biome name
    const char* structures;  // comma list of structure names, "" = none
};
const std::vector<FlatPreset>& flatPresets();

// Process-wide generator settings for the world currently being entered.
// One integrated server generates at a time; chunk generators read this
// (set by the client while preparing a world, by the dedicated server at
// startup). Defaults to a vanilla "default" world.
void setActiveWorldGenSettings(const WorldGenSettings& settings);
WorldGenSettings activeWorldGenSettings();
// Cheap query for per-column hot paths (biome lookups run once per column
// per pass): the flat-world biome name ("minecraft:*") or "" when the
// active generator isn't Flat. Returns "" without touching the settings
// mutex for non-flat worlds.
std::string activeFlatWorldBiome();
// Cheap gate for the flat layer fill / flat heightmap answers.
bool activeIsFlatWorld();
// Cheap atomic check for the debug-all-block-states generator.
bool activeIsDebugWorld();
// The biome every column uses when the generator forces one: the flat
// preset biome for Flat, the fixed biome for the single-biome buffet
// types; "" for normal generators. Same caching contract as
// activeFlatWorldBiome.
std::string activeForcedWorldBiome();
// True for the generator types that store buffet-style generatorOptions
// (biome_source + chunk_generator) in level.dat.
bool isBuffetGeneratorType(WorldGeneratorType type);

} // namespace world
