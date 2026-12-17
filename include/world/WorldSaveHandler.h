#pragma once

#include <cstdint>
#include <functional>
#include <string>
#include <vector>
#include <filesystem>
#include <map>
#include <mutex>
#include <optional>
#include <tuple>
#include <utility>
#include <vector>

#include "world/Dimension.h"
#include "world/WorldGenSettings.h"

// Forward declarations (placeholder types)
class DataFixer;
class PlayerEntity;
class CompoundTag;
class MinecraftServer;
class StructureManager;
namespace world::level { class LevelProperties; }
namespace network { struct WorldSnapshot; }

namespace world {

struct SavedInventoryItem {
    int slot = -1;        // unified inventory index (0-35 main, 36-39 armor, 40 offhand)
    int itemId = 0;       // ItemRegistry id
    int count = 0;
    int damage = 0;
    std::string identifier; // registry identifier, e.g. "minecraft:dirt"
    std::string customName; // anvil rename (empty = default name)
    std::string enchants;   // "id:lvl,s_id:lvl" enchantment encoding
    // Book payload (writable_book/written_book): pages joined with \x1f,
    // title, author, generation — mirrors ItemStack's book* fields.
    std::string bookPages;
    std::string bookTitle;
    std::string bookAuthor;
    int bookGeneration = 0;
    // Java Potion NBT "Potion" string (potion/splash/lingering items).
    std::string potionType;
    // PotionUtil NBT: CustomPotionColor (-1 = unset) and
    // CustomPotionEffects (encoded via inventory::encodeCustomPotionEffects).
    int customPotionColor = -1;
    std::string customPotionEffects;
    // Firework NBT: rocket flight level + explosion list (encoded string,
    // same format as inventory::encodeFireworkExplosions).
    int fireworkFlight = 0;
    std::string fireworkExplosions;
};

// Java player-NBT "ActiveEffects" list entry (StatusEffectInstance).
struct SavedStatusEffect {
    int id = 0;               // effect::Id raw id
    int amplifier = 0;
    int durationTicks = 0;    // -1 = infinite
    int maxDurationTicks = 0;
};

struct SavedPlayerPosition {
    double x = 0.0;
    double y = 0.0;
    double z = 0.0;
    float yaw = 0.0f;
    float pitch = 0.0f;
    bool onGround = false;
    int selectedSlot = 0;
    // Java player-NBT Dimension id: 0=overworld, -1=nether, 1=end.
    int dimension = 0;
    // Java player NBT experience fields (XpP/XpLevel/XpTotal).
    float experienceProgress = 0.0f;
    int experienceLevel = 0;
    int totalExperience = 0;
    // Java player NBT vitals: Health/Air/Fire/AbsorptionAmount + food.
    float health = 20.0f;
    int air = 300;
    int fireTicks = 0;
    float absorptionAmount = 0.0f;
    int foodLevel = 20;
    float saturation = 0.0f;
    float foodExhaustionLevel = 0.0f;
    int foodTickTimer = 0;
    // Java PlayerAbilities "abilities" NBT compound.
    bool abilitiesInvulnerable = false;
    bool abilitiesFlying = false;
    bool abilitiesAllowFlying = false;
    bool abilitiesCreativeMode = false;
    bool abilitiesAllowModifyWorld = true;
    float abilitiesFlySpeed = 0.05f;
    float abilitiesWalkSpeed = 0.1f;
    // Java player NBT seenCredits: set after the first End->Overworld
    // portal crossing so the credits roll only plays once per player.
    bool seenCredits = false;
    std::vector<SavedStatusEffect> activeEffects;
    std::vector<SavedInventoryItem> inventory;
};

// One persisted entity, stored Java-style in the dimension's
// entities/r.X.Z.mca region files (an "Entities" NBT list per chunk).
struct SavedEntity {
    int id = 0;                    // runtime entity id (animals/dropped items)
    std::string identifier;        // EntityTypes identifier, e.g. "minecraft:cow"
    double x = 0.0, y = 0.0, z = 0.0;
    float yaw = 0.0f, pitch = 0.0f;
    float health = -1.0f;          // -1 = unknown/full
    bool onGround = false;
    // Dropped item payload (identifier == "minecraft:item").
    bool item = false;
    int itemId = 0;
    int count = 0;
    std::string itemIdentifier;
    std::string itemEnchants; // "id:lvl,s_id:lvl" for dropped items
    // Boat wood type (identifier == "minecraft:boat"), saved under a
    // "Boat" compound so the hull texture survives a reload.
    std::string boatType;
    // Item frame state (identifier == "minecraft:item_frame"), saved
    // under an "ItemFrame" compound: supporting-face direction, held
    // stack identifier/count and the 45-degree item rotation.
    int frameFacing = -1;       // Java Direction id, -1 = not a frame
    std::string frameItem;      // held item identifier ("" = empty)
    int frameItemCount = 0;
    int frameRotation = 0;      // 0-7
    // Entity variant saved under an "EntityVariant" string: horse
    // cosmetics/equipment and mob loadouts survive a reload.
    std::string entityVariant;
    // Villager trading state (identifier == "minecraft:villager"), saved
    // Java-style under a "VillagerData" compound.
    bool villager = false;
    int villagerType = 0;        // village::VillagerType
    int villagerProfession = 0;  // village::VillagerProfession
    int villagerLevel = 1;
    int villagerExperience = 0;
    std::vector<int> villagerOfferUses;
    // End crystal state (identifier == "minecraft:ender_crystal"), saved
    // under an "EndCrystal" compound: ShowBottom (Java tracked data),
    // Invulnerable and the optional BeamTarget BlockPos — needed so a
    // respawn sequence survives a reload with its beams/vulnerability.
    int crystalShowBottom = -1;      // -1 = unknown (recompute on load)
    bool crystalInvulnerable = false;
    bool crystalHasBeam = false;
    int crystalBeamX = 0, crystalBeamY = 0, crystalBeamZ = 0;
};

// One chest container's persisted contents (chests.dat per dimension).
struct SavedChestItem {
    int slot = 0;
    int item = 0;
    int count = 0;
    int damage = 0;
    std::string customName; // anvil rename (empty = default name)
    std::string enchants;   // "id:lvl,s_id:lvl" enchantment encoding
    std::string bookPages;
    std::string bookTitle;
    std::string bookAuthor;
    int bookGeneration = 0;
    // Java Potion NBT "Potion" string (potion/splash/lingering items).
    std::string potionType;
    // PotionUtil NBT (same encoding as SavedInventoryItem).
    int customPotionColor = -1;
    std::string customPotionEffects;
    // Firework NBT (same encoding as SavedInventoryItem).
    int fireworkFlight = 0;
    std::string fireworkExplosions;
};
struct SavedChest {
    int x = 0;
    int y = 0;
    int z = 0;
    std::string lootTable;   // "chests/..." recorded at worldgen
    std::int64_t lootSeed = 0; // Java LootTableSeed analogue
    bool lootRolled = false; // true once the table has been rolled
    std::vector<SavedChestItem> items;
};

// One furnace-family block entity's persisted state (furnaces.dat per
// dimension). items uses the same {slot,item,count,damage} shape with
// slots 0=input, 1=fuel, 2=output. type: 0=furnace 1=blast_furnace
// 2=smoker — needed because the block state alone doesn't distinguish
// which cooking recipe set applies after a reload.
struct SavedFurnace {
    int x = 0;
    int y = 0;
    int z = 0;
    int type = 0;
    int litTimeRemaining = 0;
    int litTotalTime = 0;
    int cookTime = 0;
    int cookTimeTotal = 200;
    std::vector<SavedChestItem> items;
};

// Brewing stand block entity: 5 slots (ingredient, 3 potion inputs, fuel)
// plus in-progress brew state.
struct SavedBrewingStand {
    int x = 0;
    int y = 0;
    int z = 0;
    int brewTime = 0;
    int fuel = 0;
    std::vector<SavedChestItem> items;
};

struct SavedWorldMetadata {
    std::int64_t seed = 0;
    // Optional Nether-only world seed (custom extension — Java derives
    // every dimension from one seed). Absent = Nether uses `seed`.
    std::optional<std::int64_t> netherSeed;
    std::string gameMode = "survival";
    std::string levelName;
    int spawnX = 0;
    int spawnY = 64;
    int spawnZ = 0;
    std::int32_t dataVersion = -1;
    long long lastPlayed = 0;
    bool hardcore = false;
    bool allowCommands = false;
    // Java level.dat Difficulty: 0=peaceful 1=easy 2=normal 3=hard.
    int difficulty = 2;
    // Java LevelProperties generator fields (level.dat generatorName /
    // generatorVersion / generatorOptions / MapFeatures / bonus chest).
    WorldGeneratorType generatorType = WorldGeneratorType::Default;
    int generatorVersion = 1;
    bool structures = true;   // MapFeatures
    bool bonusChest = false;
    FlatWorldOptions flatOptions;
    BuffetWorldOptions buffetOptions;
    // ---- Runtime world state (Java LevelProperties time/weather fields) ----
    std::int64_t worldAge = 0;      // level.dat "Time"
    std::int64_t dayTime = 0;       // level.dat "DayTime"
    int clearWeatherTime = 0;
    int rainTime = 0;
    bool raining = false;
    int thunderTime = 0;
    bool thundering = false;
    bool difficultyLocked = false;
    bool initialized = true;
    // level.dat "GameRules" compound: rule name -> serialized value.
    std::map<std::string, std::string> gameRules;
    // level.dat "ServerBrands" string list.
    std::vector<std::string> serverBrands;
};

// Live server state snapshotted into level.dat on save — the fields that
// change while a world is running (Java LevelProperties setters). Pass
// nullptr to preserve whatever level.dat already stores.
struct SavedWorldRuntimeState {
    std::int64_t worldAge = 0;
    std::int64_t dayTime = 0;
    int clearWeatherTime = 0;
    int rainTime = 0;
    bool raining = false;
    int thunderTime = 0;
    bool thundering = false;
    bool difficultyLocked = false;
    bool initialized = true;
    std::map<std::string, std::string> gameRules;
};

std::string resolvePlayerUuid(const std::string& username, const std::string& suppliedUuid = {});

/**
 * WorldSaveHandler handles saving and loading world data.
 * This mirrors the Java WorldSaveHandler class from Minecraft.
 *
 * Stores Anvil chunks and Java-compatible gzip-compressed NBT world/player tags.
 */
class WorldSaveHandler {
public:
    // Constructor
    WorldSaveHandler(const std::string& worldName, MinecraftServer* server, DataFixer* dataFixer);

    // World save/load methods
    void saveWorld(level::LevelProperties* levelProperties, CompoundTag* compoundTag);
    void saveWorld(level::LevelProperties* levelProperties);
    bool saveWorld(std::int64_t worldSeed, const std::string& gameMode,
                   const std::string& levelName, int spawnX, int spawnY, int spawnZ,
                   const std::string& playerUuid = {}, const SavedPlayerPosition* player = nullptr,
                   // -1 preserves whatever Difficulty level.dat already has.
                   int difficulty = -1,
                   // nullptr preserves whatever level.dat already stores for
                   // time/weather/gamerules (Java LevelProperties fields).
                   const SavedWorldRuntimeState* runtime = nullptr);
    // Chunk storage is per-dimension like Java's LevelStorage: the
    // overworld uses <world>/region, the Nether <world>/DIM-1/region.
    bool saveChunks(const network::WorldSnapshot& snapshot, std::int64_t lastUpdate = 0,
                    ::world::Dimension dimension = ::world::Dimension::Overworld);
    bool loadChunk(network::WorldSnapshot& snapshot, int chunkX, int chunkZ,
                   ::world::Dimension dimension = ::world::Dimension::Overworld) const;
    // Same as loadChunk, but also parses the chunk NBT's embedded
    // "Entities" list (vanilla 1.14 stores entities inside region chunks;
    // JavaStone leaves it empty and uses entities/*.mca instead). Pass
    // nullptr to skip entity parsing.
    bool loadChunk(network::WorldSnapshot& snapshot, int chunkX, int chunkZ,
                   ::world::Dimension dimension,
                   std::vector<SavedEntity>* entities) const;
    bool loadOrGenerateChunks(network::WorldSnapshot& snapshot, std::int64_t worldSeed,
                              ::world::Dimension dimension = ::world::Dimension::Overworld);
    bool loadOrGenerateChunks(network::WorldSnapshot& snapshot, std::int64_t worldSeed,
                              int centerChunkX, int centerChunkZ, int radius, bool circular,
                              const std::function<void(int, int, std::vector<std::uint16_t>,
                                                       std::vector<std::uint8_t>)>& onChunkLoaded = {},
                              ::world::Dimension dimension = ::world::Dimension::Overworld);

    // Entity persistence (Java LevelStorage: <dim>/entities/r.X.Z.mca,
    // each chunk slot holding an NBT "Entities" list). saveEntities replaces
    // the dimension's whole entity set — callers pass every live entity.
    bool saveEntities(::world::Dimension dimension, const std::vector<SavedEntity>& entities);
    std::vector<SavedEntity> loadEntities(::world::Dimension dimension) const;

    // Chest container persistence: <dim>/chests.dat holds every opened
    // chest's contents (plus un-rolled loot tables) like Java's block-entity
    // data in chunk NBT.
    bool saveChests(::world::Dimension dimension, const std::vector<SavedChest>& chests);
    std::vector<SavedChest> loadChests(::world::Dimension dimension) const;

    // Furnace-family block entity persistence: <dim>/furnaces.dat holds
    // every furnace's three slots plus burn/cook progress.
    bool saveFurnaces(::world::Dimension dimension, const std::vector<SavedFurnace>& furnaces);
    std::vector<SavedFurnace> loadFurnaces(::world::Dimension dimension) const;
    bool saveBrewingStands(::world::Dimension dimension, const std::vector<SavedBrewingStand>& stands);
    std::vector<SavedBrewingStand> loadBrewingStands(::world::Dimension dimension) const;

    // EnderDragonFight persistence: Java stores it as the level's
    // data/end_dragon_fight.dat SavedData — DragonKilled,
    // PreviouslyKilled, ExitPortalLocation and the remaining gateway
    // indices. IsRespawning/Dragon uuid are not ported (the spawn-state
    // sequence re-validates placed crystals on load anyway).
    struct SavedDragonFight {
        bool dragonKilled = false;
        bool previouslyKilled = false;
        int exitPortalY = -1;               // -1 = fountain not located
        std::vector<std::int32_t> gateways; // remaining EndGatewayFeature indices
        // JavaStone-only tag: the worldgen spike-crystal population was
        // seeded once (killed crystals must not respawn outside the
        // dragon-respawn sequence).
        bool crystalsSeeded = false;
    };
    bool saveDragonFight(const SavedDragonFight& fight);
    bool loadDragonFight(SavedDragonFight& fight) const;

    // Session lock methods (Java SessionLock: <world>/session.lock holds a
    // timestamp written on open; a mismatched lock means another live
    // process owns the world).
    void writeSessionLock();
    void checkSessionLock();
    void releaseSessionLock();

    // Properties read — Java LevelStorage.readLevelProperties: parses
    // level.dat (falling back to level.dat_old) into a LevelProperties.
    // Returns nullptr when neither file exists; throws
    // level::storage::LevelStorageException on corrupt data.
    level::LevelProperties* readProperties();

    // Player data methods
    bool savePlayerData(const std::string& playerUuid, const SavedPlayerPosition& position);
    bool loadPlayerData(const std::string& playerUuid, SavedPlayerPosition& position) const;
    bool loadWorldMetadata(SavedWorldMetadata& metadata) const;
    static bool readWorldMetadataFile(const std::filesystem::path& levelDatPath,
                                     SavedWorldMetadata& metadata);
    // Mirrors LevelStorage.renameLevel(): rewrites only Data.LevelName inside
    // level.dat, preserving every other tag (player data, last played, ...).
    static bool renameLevelDisplayName(const std::filesystem::path& levelDatPath,
                                       const std::string& newName);
    std::vector<std::string> getSavedPlayerIds();

    // Accessors
    StructureManager* getStructureManager();
    DataFixer* getDataFixer();
    // World-generation settings (Java LevelProperties generator fields).
    // setPendingWorldGen is called by world creation before the first
    // chunk generates; afterwards worldGenSettings() resolves pending ->
    // level.dat -> defaults, so both new and existing worlds generate
    // with their stored properties.
    void setPendingWorldGen(const SavedWorldMetadata& metadata);
    SavedWorldMetadata worldGenSettings() const;
    // Root save directory (the path passed to the constructor) — used for
    // sibling files like advancements/<uuid>.json.
    const std::string& worldDirectory() const { return worldName_; }

private:
    // Directory holding a dimension's region files (Java DIM-1/DIM1 layout).
    static std::filesystem::path dimensionDirectory(const std::string& worldDir,
                                                    ::world::Dimension dimension);
    // Returns the raw bytes of a region file, caching them so repeated chunk
    // lookups do not re-read the whole .mca file each time. Caller must hold
    // ioMutex_. Entries are keyed by (dimension, region coordinates) and
    // validated by the file's last-write time.
    const std::vector<std::uint8_t>& regionBytes(int regionX, int regionZ,
                                                 ::world::Dimension dimension) const;

    std::string worldName_;
    std::int64_t saveStartTime_;
    StructureManager* structureManager_;
    DataFixer* dataFixer_;
    mutable std::mutex ioMutex_;
    // Set by setPendingWorldGen for worlds about to be created; cleared
    // once level.dat exists. Guarded by ioMutex_.
    bool hasPendingWorldGen_ = false;
    SavedWorldMetadata pendingWorldGen_;
    mutable std::map<std::tuple<std::string, int, int>,
                     std::pair<std::filesystem::file_time_type, std::vector<std::uint8_t>>> regionCache_;
    static std::vector<std::uint8_t> emptyRegionBytes_;
};

} // namespace world
