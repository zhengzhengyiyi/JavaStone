// Vanilla biome feature tables + the generateFeatures driver.
//
// Ports of net.minecraft.world.biome.DefaultBiomeFeatures (1.14 snapshot)
// for the feature set JavaStone implements: lakes, ores, disks, emerald
// ore and infested stone. Entries are stored per GenerationStep.Feature in
// the same order the Java biome constructors add them, because the list
// index feeds ChunkRandom.setFeatureSeed.
//
// Biome coverage: every overworld biome gets addDefaultLakes (desert
// variants get lava-only lakes via addDesertLakes), addMineables,
// addDefaultOres and addDefaultDisks; badlands variants add
// addExtraGoldOre and mountain variants add addEmeraldOre +
// addInfestedStone. Dungeons (monster_room) and all vegetation features
// are skipped — those Feature implementations do not exist yet.

#include "world/gen/feature/VanillaFeatures.h"

#include "world/gen/BiomeRegistry.h"
#include "world/gen/feature/Feature.h"
#include "world/gen/feature/FeatureWorld.h"
#include "world/gen/decorator/Decorator.h"
#include "world/gen/decorator/DecoratorConfig.h"
#include "world/gen/decorator/ConfiguredDecorator.h"
#include "world/gen/ChunkRandom.h"
#include "block/Blocks.h"
#include "util/math/BlockPos.h"

#include <array>
#include <map>
#include <memory>
#include <string>

namespace world::gen::feature {
namespace {

using Math::BlockPos;
using decorator::ConfiguredDecorator;
using decorator::DecoratorConfig;
using decorator::NopeDecoratorConfig;
using Step = FeatureStep;

std::uint16_t blk(const char* name) {
    // stateId (not fromName) — ore/infested blocks live outside the base
    // BlockId enum and register as runtime variants on first use.
    return static_cast<std::uint16_t>(
        block::Blocks::stateId(name, {}));
}

// Java Biome.configureFeature: Feature + config wrapped in DECORATED with
// a ConfiguredDecorator. Returns nullptr-entry-safe ConfiguredFeature —
// callers check feature != nullptr before pushing.
ConfiguredFeature makeDecorated(const char* featureName,
                                std::shared_ptr<const FeatureConfig> featureCfg,
                                const char* decoratorName,
                                std::shared_ptr<const DecoratorConfig> decoratorCfg) {
    const Feature* inner = featureByName(featureName);
    if (!inner || !featureCfg) return {};
    auto* wrapped = new DecoratedFeatureConfig();
    wrapped->feature = ConfiguredFeature{inner, std::move(featureCfg)};
    wrapped->decorator = configuredDecorator(decoratorName,
                                             std::move(decoratorCfg));
    return ConfiguredFeature{&DECORATED_FEATURE,
                             std::shared_ptr<const FeatureConfig>(wrapped)};
}

// Shared_ptr helpers so config objects outlive the static tables.
template <typename T, typename... Args>
std::shared_ptr<const T> cfg(Args&&... args) {
    return std::make_shared<T>(std::forward<Args>(args)...);
}

using OreCfg = OreFeatureConfig;
using LakeCfg = LakeFeatureConfig;
using DiskCfg = DiskFeatureConfig;

void push(std::vector<ConfiguredFeature>& out, ConfiguredFeature&& f) {
    if (f.feature) out.push_back(std::move(f));
}

// ---- DefaultBiomeFeatures ports ------------------------------------

void addLakesDefault(std::array<std::vector<ConfiguredFeature>, 8>& s) {
    // LOCAL_MODIFICATIONS: water lake chance 4, lava lake chance 80.
    push(s[static_cast<int>(Step::LOCAL_MODIFICATIONS)],
         makeDecorated("lake", cfg<LakeCfg>(LakeCfg{blk("minecraft:water")}),
                       "water_lake",
                       cfg<decorator::ChanceDecoratorConfig>(4)));
    push(s[static_cast<int>(Step::LOCAL_MODIFICATIONS)],
         makeDecorated("lake", cfg<LakeCfg>(LakeCfg{blk("minecraft:lava")}),
                       "lava_lake",
                       cfg<decorator::ChanceDecoratorConfig>(80)));
}

void addDesertLakes(std::array<std::vector<ConfiguredFeature>, 8>& s) {
    push(s[static_cast<int>(Step::LOCAL_MODIFICATIONS)],
         makeDecorated("lake", cfg<LakeCfg>(LakeCfg{blk("minecraft:lava")}),
                       "lava_lake",
                       cfg<decorator::ChanceDecoratorConfig>(80)));
}

void addMineables(std::array<std::vector<ConfiguredFeature>, 8>& s) {
    auto& o = s[static_cast<int>(Step::UNDERGROUND_ORES)];
    const OreCfg::Target stone = OreCfg::Target::NATURAL_STONE;
    push(o, makeDecorated("ore",
        cfg<OreCfg>(OreCfg{stone, blk("minecraft:dirt"), 33}),
        "count_range", cfg<decorator::RangeDecoratorConfig>(10, 0, 0, 256)));
    push(o, makeDecorated("ore",
        cfg<OreCfg>(OreCfg{stone, blk("minecraft:gravel"), 33}),
        "count_range", cfg<decorator::RangeDecoratorConfig>(8, 0, 0, 256)));
    push(o, makeDecorated("ore",
        cfg<OreCfg>(OreCfg{stone, blk("minecraft:granite"), 33}),
        "count_range", cfg<decorator::RangeDecoratorConfig>(10, 0, 0, 80)));
    push(o, makeDecorated("ore",
        cfg<OreCfg>(OreCfg{stone, blk("minecraft:diorite"), 33}),
        "count_range", cfg<decorator::RangeDecoratorConfig>(10, 0, 0, 80)));
    push(o, makeDecorated("ore",
        cfg<OreCfg>(OreCfg{stone, blk("minecraft:andesite"), 33}),
        "count_range", cfg<decorator::RangeDecoratorConfig>(10, 0, 0, 80)));
}

void addDefaultOres(std::array<std::vector<ConfiguredFeature>, 8>& s) {
    auto& o = s[static_cast<int>(Step::UNDERGROUND_ORES)];
    const OreCfg::Target stone = OreCfg::Target::NATURAL_STONE;
    push(o, makeDecorated("ore",
        cfg<OreCfg>(OreCfg{stone, blk("minecraft:coal_ore"), 17}),
        "count_range", cfg<decorator::RangeDecoratorConfig>(20, 0, 0, 128)));
    push(o, makeDecorated("ore",
        cfg<OreCfg>(OreCfg{stone, blk("minecraft:iron_ore"), 9}),
        "count_range", cfg<decorator::RangeDecoratorConfig>(20, 0, 0, 64)));
    push(o, makeDecorated("ore",
        cfg<OreCfg>(OreCfg{stone, blk("minecraft:gold_ore"), 9}),
        "count_range", cfg<decorator::RangeDecoratorConfig>(2, 0, 0, 32)));
    push(o, makeDecorated("ore",
        cfg<OreCfg>(OreCfg{stone, blk("minecraft:redstone_ore"), 8}),
        "count_range", cfg<decorator::RangeDecoratorConfig>(8, 0, 0, 16)));
    push(o, makeDecorated("ore",
        cfg<OreCfg>(OreCfg{stone, blk("minecraft:diamond_ore"), 8}),
        "count_range", cfg<decorator::RangeDecoratorConfig>(1, 0, 0, 16)));
    push(o, makeDecorated("ore",
        cfg<OreCfg>(OreCfg{stone, blk("minecraft:lapis_ore"), 7}),
        "count_depth_average",
        cfg<decorator::CountDepthDecoratorConfig>(1, 16, 16)));
}

void addExtraGoldOre(std::array<std::vector<ConfiguredFeature>, 8>& s) {
    push(s[static_cast<int>(Step::UNDERGROUND_ORES)],
         makeDecorated("ore",
            cfg<OreCfg>(OreCfg{OreCfg::Target::NATURAL_STONE, blk("minecraft:gold_ore"), 9}),
            "count_range",
            cfg<decorator::RangeDecoratorConfig>(20, 32, 32, 80)));
}

void addDefaultDisks(std::array<std::vector<ConfiguredFeature>, 8>& s) {
    auto& o = s[static_cast<int>(Step::UNDERGROUND_ORES)];
    auto disk = [](std::uint16_t state, int radius, int ySize,
                   std::vector<std::uint16_t> targets, int count) {
        return makeDecorated("disk",
            cfg<DiskCfg>(DiskCfg{state, radius, ySize, std::move(targets)}),
            "count_top_solid",
            cfg<decorator::CountDecoratorConfig>(count));
    };
    push(o, disk(blk("minecraft:sand"), 7, 2,
                 {blk("minecraft:dirt"), blk("minecraft:grass_block")}, 3));
    push(o, disk(blk("minecraft:clay"), 4, 1,
                 {blk("minecraft:dirt"), blk("minecraft:clay")}, 1));
    push(o, disk(blk("minecraft:gravel"), 6, 2,
                 {blk("minecraft:dirt"), blk("minecraft:grass_block")}, 1));
}

void addEmeraldOre(std::array<std::vector<ConfiguredFeature>, 8>& s) {
    push(s[static_cast<int>(Step::UNDERGROUND_ORES)],
         makeDecorated("emerald_ore",
            cfg<EmeraldOreFeatureConfig>(EmeraldOreFeatureConfig{
                blk("minecraft:stone"), blk("minecraft:emerald_ore")}),
            "emerald_ore",
            std::make_shared<NopeDecoratorConfig>()));
}

void addInfestedStone(std::array<std::vector<ConfiguredFeature>, 8>& s) {
    push(s[static_cast<int>(Step::UNDERGROUND_DECORATION)],
         makeDecorated("ore",
            cfg<OreCfg>(OreCfg{OreCfg::Target::NATURAL_STONE, blk("minecraft:infested_stone"), 9}),
            "count_range",
            cfg<decorator::RangeDecoratorConfig>(7, 0, 0, 64)));
}

using Table = std::array<std::vector<ConfiguredFeature>, 8>;

const Table& tableForBiome(const std::string& name) {
    static const std::map<std::string, Table> kTables = [] {
        std::map<std::string, Table> m;
        auto build = [&](const char* key, int variant) {
            Table t;
            switch (variant) {
            case 1: addDesertLakes(t); break;   // desert lakes: lava only
            default: addLakesDefault(t); break;
            }
            addMineables(t);
            addDefaultOres(t);
            if (variant == 2) addExtraGoldOre(t);        // badlands
            addDefaultDisks(t);
            if (variant == 3) {                          // mountains
                addEmeraldOre(t);
                addInfestedStone(t);
            }
            m.emplace(key, std::move(t));
        };

        // Desert family — lava lakes only (DefaultBiomeFeatures.
        // addDesertLakes). desert_lakes is its own Java biome.
        build("desert", 1);
        build("desert_hills", 1);
        build("desert_lakes", 1);

        // Badlands family — default lakes + extra gold ore between the
        // default ores and disks (all six Java badlands variants).
        build("badlands", 2);
        build("badlands_plateau", 2);
        build("wooded_badlands_plateau", 2);
        build("eroded_badlands", 2);
        build("modified_badlands_plateau", 2);
        build("modified_wooded_badlands_plateau", 2);

        // Mountain family — emerald ore + infested stone.
        build("mountains", 3);
        build("mountain_edge", 3);
        build("wooded_mountains", 3);
        build("gravelly_mountains", 3);
        build("modified_gravelly_mountains", 3);

        // Every other overworld biome — the standard set.
        static const char* kStandard[] = {
            "ocean", "plains", "forest", "taiga", "swamp", "river",
            "frozen_ocean", "frozen_river", "snowy_tundra", "snowy_mountains",
            "mushroom_fields", "mushroom_field_shore", "beach",
            "wooded_hills", "taiga_hills", "jungle", "jungle_hills",
            "jungle_edge", "deep_ocean", "stone_shore", "snowy_beach",
            "birch_forest", "birch_forest_hills", "dark_forest",
            "snowy_taiga", "snowy_taiga_hills", "giant_tree_taiga",
            "giant_tree_taiga_hills", "savanna", "savanna_plateau",
            "warm_ocean", "lukewarm_ocean", "cold_ocean",
            "deep_warm_ocean", "deep_lukewarm_ocean", "deep_cold_ocean",
            "deep_frozen_ocean",
            // Mutated/variant biomes that share the standard set.
            "sunflower_plains", "flower_forest", "dark_forest_hills",
            "taiga_mountains", "swamp_hills", "ice_spikes",
            "snowy_taiga_mountains", "tall_birch_forest", "tall_birch_hills",
            "modified_jungle", "modified_jungle_edge",
            "giant_spruce_taiga", "giant_spruce_taiga_hills",
            "shattered_savanna", "shattered_savanna_plateau",
            "bamboo_jungle", "bamboo_jungle_hills",
        };
        for (const char* key : kStandard) build(key, 0);
        return m;
    }();
    const auto it = kTables.find(name);
    static const Table kEmpty;
    return it == kTables.end() ? kEmpty : it->second;
}

} // namespace

void generateVanillaFeatures(FeatureWorld& world, std::int64_t worldSeed,
                             int chunkX, int chunkZ) {
    const int originX = chunkX * 16;
    const int originZ = chunkZ * 16;
    const BlockPos chunkOrigin(originX, 0, originZ);

    // Java ChunkGenerator.generateFeatures: biome at center+8, ChunkRandom
    // seeded with (worldSeed, originX, originZ) block coords.
    const std::string& biomeName =
        world.biomeAt(originX + 8, originZ + 8).name;
    const Table& table = tableForBiome(biomeName);

    gen::ChunkRandom random;
    const std::int64_t m = random.setSeed(worldSeed, originX, originZ);

    for (int step = 0; step < 8; ++step) {
        const auto& features =
            table[static_cast<std::size_t>(step)];
        int index = 0;
        for (const auto& feature : features) {
            random.setFeatureSeed(m, index, step);
            feature.generate(world, random, chunkOrigin);
            ++index;
        }
    }
}

} // namespace world::gen::feature
