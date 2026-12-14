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
#include <mutex>
#include <string>
#include <unordered_map>
#include <vector>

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

// Java DefaultBiomeFeatures.addTrees family: per-biome tree mixes placed
// by count_top_solid (OCEAN_FLOOR_WG) decorators. Counts are approximations
// of the Java tables — the exact per-biome attempt counts differ.
TreeFeatureConfig treeCfg(const char* trunk, const char* leaves, int kind,
                          int base, int ra, int rb, int fh, int radius,
                          int rrand, int off, int orand) {
    TreeFeatureConfig c;
    c.trunk = blk(trunk); c.leaves = blk(leaves); c.kind = kind;
    c.baseHeight = base; c.randA = ra; c.randB = rb;
    c.foliageHeight = fh; c.radius = radius; c.radiusRand = rrand;
    c.offset = off; c.offsetRand = orand;
    c.limit = 1; c.lowerSize = 0; c.upperSize = 1;
    c.maxWaterDepth = 0;
    return c;
}

void addOneTree(Table& t, const TreeFeatureConfig& tcfg, int count) {
    push(t[static_cast<std::size_t>(Step::VEGETAL_DECORATION)],
         makeDecorated("tree",
                       cfg<TreeFeatureConfig>(tcfg), "count_top_solid",
                       cfg<decorator::CountDecoratorConfig>(count)));
}

// Java DefaultBiomeFeatures.SPRUCE_TREE_CONFIG / PINE_TREE_CONFIG:
// SpruceFoliagePlacer(2,1,0,2,1,1) / PineFoliagePlacer(1,0,1,0,3,1)
// over StraightTrunkPlacer + TwoLayersFeatureSize(2,0,2).
TreeFeatureConfig spruceTree() {
    TreeFeatureConfig c =
        treeCfg("minecraft:spruce_log", "minecraft:spruce_leaves",
                1, 5, 2, 1, 0, 2, 1, 0, 2);
    c.dynFoliageA = 1;  // SpruceFoliagePlacer trunk_height
    c.dynFoliageB = 1;  // random_trunk_height
    c.limit = 2; c.lowerSize = 0; c.upperSize = 2;
    return c;
}
TreeFeatureConfig pineTree() {
    TreeFeatureConfig c =
        treeCfg("minecraft:spruce_log", "minecraft:spruce_leaves",
                2, 6, 4, 0, 0, 1, 0, 1, 0);
    c.dynFoliageA = 3;  // PineFoliagePlacer height
    c.dynFoliageB = 1;  // random_height
    c.limit = 2; c.lowerSize = 0; c.upperSize = 2;
    return c;
}

// Undecorated tree ConfiguredFeature for selector entries.
ConfiguredFeature treeOnly(const TreeFeatureConfig& tcfg) {
    return ConfiguredFeature{featureByName("tree"),
                             cfg<TreeFeatureConfig>(tcfg)};
}

// Java Feature.RANDOM_SELECTOR + COUNT_EXTRA_HEIGHTMAP tree mixes.
void addTreeSelector(
    Table& t,
    std::initializer_list<std::pair<float, TreeFeatureConfig>> entries,
    const TreeFeatureConfig& fallback, int count) {
    RandomFeatureConfig sel;
    for (const auto& e : entries)
        sel.features.push_back({e.first, treeOnly(e.second)});
    sel.defaultFeature = treeOnly(fallback);
    push(t[static_cast<std::size_t>(Step::VEGETAL_DECORATION)],
         makeDecorated("random_selector",
                       cfg<RandomFeatureConfig>(sel),
                       "count_extra_heightmap",
                       cfg<decorator::CountExtraChanceDecoratorConfig>(
                           count, 0.1f, 1)));
}

// Java trees use Decorator.COUNT_EXTRA_HEIGHTMAP with
// CountExtraChanceDecoratorConfig(count, 0.1, 1) — sparse extra trees.
void addTreeExtra(Table& t, const TreeFeatureConfig& tcfg, int count,
                  int extraChanceCount = 1) {
    push(t[static_cast<std::size_t>(Step::VEGETAL_DECORATION)],
         makeDecorated("tree",
                       cfg<TreeFeatureConfig>(tcfg),
                       "count_extra_heightmap",
                       cfg<decorator::CountExtraChanceDecoratorConfig>(
                           count, 0.1f, extraChanceCount)));
}

// ---- RandomPatchFeatureConfig presets (DefaultBiomeFeatures.*_CONFIG)
using RP = RandomPatchFeatureConfig;
using W = std::pair<std::uint16_t, int>;  // (block id, weight)

RP rp(std::vector<W> states, int tries, bool project = true) {
    RP c;
    c.states = std::move(states);
    c.tries = tries;
    c.project = project;
    return c;
}

RP rp1(const char* block, int tries, bool project = true) {
    return rp({{blk(block), 1}}, tries, project);
}

RP rpSpread(std::vector<W> states, int tries, int sx, int sy, int sz,
            bool project = true, bool needsWater = false) {
    RP c = rp(std::move(states), tries, project);
    c.spreadX = sx; c.spreadY = sy; c.spreadZ = sz;
    c.needsWater = needsWater;
    return c;
}

RP rpBelow(const char* block, int tries, const char* below,
           bool project = true, bool canReplace = false) {
    RP c = rp1(block, tries, project);
    c.whitelist = {below};
    c.canReplace = canReplace;
    return c;
}

RP rpDouble(const char* block) {  // DoublePlantPlacer, tries 64, no project
    RP c = rp1(block, 64, false);
    c.placer = 1;
    return c;
}

RP rpColumn(const char* block, int minH, int extra, int tries,
            int sx = 7, int sy = 3, int sz = 7, bool needsWater = false) {
    RP c = rpSpread({{blk(block), 1}}, tries, sx, sy, sz, false, needsWater);
    c.placer = 2; c.columnMin = minH; c.columnExtra = extra;
    return c;
}

void addPatch(Table& t, const RP& c, const char* decorator,
              std::shared_ptr<const DecoratorConfig> dcfg,
              FeatureStep step = Step::VEGETAL_DECORATION) {
    push(t[static_cast<std::size_t>(step)],
         makeDecorated("random_patch", cfg<RP>(c), decorator,
                       std::move(dcfg)));
}

void addPatchCount(Table& t, const RP& c, int count,
                   bool doubleHeight = false) {
    addPatch(t, c, doubleHeight ? "count_heightmap_double"
                                : "count_heightmap",
             cfg<decorator::CountDecoratorConfig>(count));
}

// Java DefaultBiomeFeatures vegetation helpers, subset.
namespace vg {

// GRASS_CONFIG / TAIGA_GRASS_CONFIG / LUSH_GRASS_CONFIG.
const RP kGrass = [] {
    RP c = rp({{blk("minecraft:grass"), 1}}, 32);
    return c;
}();
const RP kTaigaGrass = rp({{blk("minecraft:grass"), 1},
                           {blk("minecraft:fern"), 4}}, 32);
const RP kLushGrass = [] {
    RP c = rp({{blk("minecraft:grass"), 3}, {blk("minecraft:fern"), 1}}, 32);
    c.blacklist = {"minecraft:podzol"};
    return c;
}();
const RP kTallGrass = rpDouble("minecraft:tall_grass");
const RP kLargeFern = rpDouble("minecraft:large_fern");
const RP kLilyOfTheValley = rp1("minecraft:lily_of_the_valley", 64);
const RP kBlueOrchid = rp1("minecraft:blue_orchid", 64);
const RP kDeadBush = rp1("minecraft:dead_bush", 4);
const RP kMelon = rpBelow("minecraft:melon", 64, "minecraft:grass_block",
                          false, true);
const RP kPumpkin = rpBelow("minecraft:pumpkin", 64, "minecraft:grass_block",
                           false);
const RP kSweetBerry = rpBelow("minecraft:sweet_berry_bush", 64,
                               "minecraft:grass_block", false);
const RP kLilyPad = rp1("minecraft:lily_pad", 10);
const RP kRedMushroom = rp1("minecraft:red_mushroom", 64, false);
const RP kBrownMushroom = rp1("minecraft:brown_mushroom", 64, false);
const RP kLilac = rpDouble("minecraft:lilac");
const RP kRoseBush = rpDouble("minecraft:rose_bush");
const RP kPeony = rpDouble("minecraft:peony");
const RP kSunflower = rpDouble("minecraft:sunflower");
const RP kCactus = rpColumn("minecraft:cactus", 1, 2, 10);
const RP kSugarCane = rpColumn("minecraft:sugar_cane", 2, 2, 20,
                               4, 0, 4, true);

// Weighted flower mixes (PlainsFlowerBlockStateProvider /
// ForestFlowerBlockStateProvider approximations).
const RP kDefaultFlower = rp({{blk("minecraft:poppy"), 2},
                              {blk("minecraft:dandelion"), 1}}, 64);
const RP kPlainsFlower = rp({{blk("minecraft:poppy"), 3},
                             {blk("minecraft:dandelion"), 2},
                             {blk("minecraft:oxeye_daisy"), 1},
                             {blk("minecraft:allium"), 1},
                             {blk("minecraft:azure_bluet"), 1},
                             {blk("minecraft:cornflower"), 1},
                             {blk("minecraft:blue_orchid"), 1}}, 64);
const RP kForestFlower = rp({{blk("minecraft:poppy"), 2},
                             {blk("minecraft:dandelion"), 1},
                             {blk("minecraft:azure_bluet"), 1},
                             {blk("minecraft:oxeye_daisy"), 1},
                             {blk("minecraft:allium"), 1},
                             {blk("minecraft:lily_of_the_valley"), 1},
                             {blk("minecraft:red_tulip"), 1},
                             {blk("minecraft:orange_tulip"), 1},
                             {blk("minecraft:white_tulip"), 1},
                             {blk("minecraft:pink_tulip"), 1}}, 64);

} // namespace vg

void addVegetation(Table& t, const std::string& biome) {
    using namespace vg;
    const bool forest =
        biome == "forest" || biome == "wooded_hills" ||
        biome == "flower_forest" || biome == "dark_forest" ||
        biome == "dark_forest_hills";
    const bool birch =
        biome == "birch_forest" || biome == "birch_forest_hills" ||
        biome == "tall_birch_forest" || biome == "tall_birch_hills";
    const bool taiga =
        biome == "taiga" || biome == "taiga_hills" ||
        biome == "taiga_mountains" || biome == "snowy_taiga" ||
        biome == "snowy_taiga_hills" || biome == "snowy_taiga_mountains" ||
        biome == "giant_tree_taiga" || biome == "giant_tree_taiga_hills" ||
        biome == "giant_spruce_taiga" || biome == "giant_spruce_taiga_hills";
    const bool jungle =
        biome == "jungle" || biome == "jungle_hills" ||
        biome == "jungle_edge" || biome == "modified_jungle" ||
        biome == "modified_jungle_edge" || biome == "bamboo_jungle" ||
        biome == "bamboo_jungle_hills";
    if (forest) {
        // addForestTrees: fancy(1/3)/oak mix — approximated by oak+birch.
        addTreeExtra(t, treeCfg("minecraft:oak_log", "minecraft:oak_leaves",
                                0, 4, 2, 0, 3, 2, 1, 1, 1), 10);
        addTreeExtra(t, treeCfg("minecraft:birch_log", "minecraft:birch_leaves",
                                0, 5, 1, 1, 2, 2, 0, 1, 0), 2);
    } else if (birch) {
        addTreeExtra(t, treeCfg("minecraft:birch_log", "minecraft:birch_leaves",
                                0, 5, 2, 0, 3, 2, 1, 1, 1), 10);
        addTreeExtra(t, treeCfg("minecraft:oak_log", "minecraft:oak_leaves",
                                0, 4, 2, 0, 3, 2, 1, 1, 1), 2);
    } else if (taiga) {
        // addTaigaTrees: RandomSelector[PINE 1/3] else SPRUCE.
        // (Giant taiga also rolls MEGA_SPRUCE in Java — approximated by
        // the same pine/spruce mix until GiantTrunkPlacer is ported.)
        addTreeSelector(t, {{0.33333334f, pineTree()}}, spruceTree(), 10);
    } else if (jungle) {
        // JungleBiome count 50 / edge variants count 2.
        addTreeExtra(t, treeCfg("minecraft:jungle_log",
                                "minecraft:jungle_leaves",
                                0, 7, 3, 0, 4, 3, 1, 2, 1),
                     biome == "jungle" || biome == "jungle_hills" ? 50 : 2);
    } else if (biome == "swamp" || biome == "swamp_hills") {
        addTreeExtra(t, treeCfg("minecraft:oak_log", "minecraft:oak_leaves",
                                0, 4, 2, 0, 3, 2, 1, 1, 1), 2);
    } else if (biome == "plains" || biome == "sunflower_plains") {
        // addPlainsFeatures: fancy/oak selector, sparse (count 0).
        addTreeExtra(t, treeCfg("minecraft:oak_log", "minecraft:oak_leaves",
                                0, 4, 2, 0, 3, 2, 1, 1, 1), 0);
    } else if (biome == "savanna" || biome == "savanna_plateau" ||
               biome == "shattered_savanna" ||
               biome == "shattered_savanna_plateau") {
        // addSavannaTrees — acacia approximated by oak blob.
        addTreeExtra(t, treeCfg("minecraft:oak_log", "minecraft:oak_leaves",
                                0, 4, 2, 0, 3, 2, 1, 1, 1), 1);
    } else if (biome == "mountains" || biome == "mountain_edge" ||
               biome == "wooded_mountains" || biome == "gravelly_mountains" ||
               biome == "modified_gravelly_mountains") {
        // Mountain biomes: RandomSelector[SPRUCE 0.666, OAK 0.1]
        // else OAK (Java also rolls FANCY 0.1 — approximated by oak).
        const TreeFeatureConfig oak =
            treeCfg("minecraft:oak_log", "minecraft:oak_leaves",
                    0, 4, 2, 0, 3, 2, 1, 1, 1);
        addTreeSelector(t, {{0.666f, spruceTree()}, {0.1f, oak}},
                        oak, 0);
    } else if (biome == "mushroom_field_shore") {
        addTreeExtra(t, treeCfg("minecraft:oak_log", "minecraft:oak_leaves",
                                0, 4, 2, 0, 3, 2, 1, 1, 1), 5);
    } else if (biome == "frozen_ocean" || biome == "deep_frozen_ocean" ||
               biome == "frozen_river") {
        // addIcebergs — packed ice chance 16, blue ice chance 200.
        push(t[static_cast<std::size_t>(Step::LOCAL_MODIFICATIONS)],
             makeDecorated("iceberg",
                 cfg<SingleStateFeatureConfig>(
                     SingleStateFeatureConfig{blk("minecraft:packed_ice")}),
                 "iceberg",
                 cfg<decorator::ChanceDecoratorConfig>(16)));
        push(t[static_cast<std::size_t>(Step::LOCAL_MODIFICATIONS)],
             makeDecorated("iceberg",
                 cfg<SingleStateFeatureConfig>(
                     SingleStateFeatureConfig{blk("minecraft:blue_ice")}),
                 "iceberg",
                 cfg<decorator::ChanceDecoratorConfig>(200)));
        // addWaterBiomeOakTrees — handled in the frozen-water block.
    }

    // ---- Ground cover (DefaultBiomeFeatures vegetation helpers) ----
    const bool plains = biome == "plains" || biome == "sunflower_plains";
    const bool desert = biome == "desert" || biome == "desert_hills" ||
                        biome == "desert_lakes";
    const bool badlands = biome == "badlands" ||
        biome == "badlands_plateau" || biome == "wooded_badlands_plateau" ||
        biome == "eroded_badlands" || biome == "modified_badlands_plateau" ||
        biome == "modified_wooded_badlands_plateau";
    const bool swamp = biome == "swamp" || biome == "swamp_hills";
    const bool giantTaiga =
        biome == "giant_tree_taiga" || biome == "giant_tree_taiga_hills" ||
        biome == "giant_spruce_taiga" || biome == "giant_spruce_taiga_hills";
    const bool snowy = biome == "snowy_tundra" || biome == "snowy_mountains" ||
        biome == "snowy_beach" || biome == "frozen_ocean" ||
        biome == "frozen_river" || biome == "deep_frozen_ocean" ||
        biome.find("snowy_taiga") == 0;
    const bool savanna = biome == "savanna" || biome == "savanna_plateau" ||
        biome == "shattered_savanna" ||
        biome == "shattered_savanna_plateau";
    const bool mountains = biome == "mountains" || biome == "mountain_edge" ||
        biome == "wooded_mountains" || biome == "gravelly_mountains" ||
        biome == "modified_gravelly_mountains";
    const bool mushroom = biome == "mushroom_fields" ||
                          biome == "mushroom_field_shore";

    if (forest) {
        // addForestFlowers + addForestGrass + addDefaultFlowers/Grass/
        // Mushrooms approximations.
        addPatch(t, kForestFlower, "count_heightmap",
                 cfg<decorator::CountDecoratorConfig>(2));
        addPatchCount(t, kGrass, 2, true);
        addPatch(t, kBrownMushroom, "chance_heightmap",
                 cfg<decorator::ChanceDecoratorConfig>(4));
        addPatch(t, kRedMushroom, "chance_heightmap",
                 cfg<decorator::ChanceDecoratorConfig>(8));
        addPatch(t, kDefaultFlower, "count_heightmap",
                 cfg<decorator::CountDecoratorConfig>(2));
    } else if (plains) {
        if (biome == "sunflower_plains")
            addPatchCount(t, kSunflower, 5);
        addPatch(t, kPlainsFlower, "noise_heightmap_double",
                 cfg<decorator::NoiseHeightmapDecoratorConfig>(-0.8, 15, 4));
        addPatch(t, kTallGrass, "noise_heightmap_double",
                 cfg<decorator::NoiseHeightmapDecoratorConfig>(-0.8, 0, 7));
        addPatch(t, kGrass, "noise_heightmap_double",
                 cfg<decorator::NoiseHeightmapDecoratorConfig>(-0.8, 5, 10));
        addPatchCount(t, kSugarCane, 10, true);
        addPatch(t, kPumpkin, "chance_heightmap",
                 cfg<decorator::ChanceDecoratorConfig>(32));
    } else if (desert) {
        addPatchCount(t, kDeadBush, 2, true);
        addPatchCount(t, kSugarCane, 60, true);
        addPatch(t, kPumpkin, "chance_heightmap",
                 cfg<decorator::ChanceDecoratorConfig>(32));
        addPatchCount(t, kCactus, 10, true);
    } else if (badlands) {
        addPatchCount(t, kGrass, 1, true);
        addPatchCount(t, kDeadBush, 20, true);
        addPatchCount(t, kSugarCane, 13, true);
        addPatch(t, kPumpkin, "chance_heightmap",
                 cfg<decorator::ChanceDecoratorConfig>(32));
        addPatchCount(t, kCactus, 5, true);
    } else if (swamp) {
        addPatchCount(t, kBlueOrchid, 1);
        addPatchCount(t, kGrass, 5, true);
        addPatchCount(t, kDeadBush, 1, true);
        addPatchCount(t, kLilyPad, 4, true);
        addPatch(t, kBrownMushroom, "count_chance_heightmap",
                 cfg<decorator::CountChanceDecoratorConfig>(8, 0.25f));
        addPatch(t, kRedMushroom, "count_chance_heightmap_double",
                 cfg<decorator::CountChanceDecoratorConfig>(8, 0.125f));
        addPatchCount(t, kSugarCane, 20, true);
        addPatch(t, kPumpkin, "chance_heightmap",
                 cfg<decorator::ChanceDecoratorConfig>(32));
    } else if (jungle) {
        addPatchCount(t, kLushGrass, 25, true);
        addPatchCount(t, kMelon, 1, true);
        // Java VINES feature — jungle only.
        push(t[static_cast<std::size_t>(Step::VEGETAL_DECORATION)],
             makeDecorated("vines", cfg<DefaultFeatureConfig>(),
                           "count_heightmap",
                           cfg<decorator::CountDecoratorConfig>(50)));
    } else if (taiga || giantTaiga) {
        if (giantTaiga) {
            addPatchCount(t, kTaigaGrass, 7, true);
            addPatchCount(t, kDeadBush, 1, true);
        } else {
            addPatchCount(t, kTaigaGrass, 1, true);
        }
        addPatch(t, kBrownMushroom, "count_chance_heightmap",
                 cfg<decorator::CountChanceDecoratorConfig>(3, 0.25f));
        addPatch(t, kRedMushroom, "count_chance_heightmap_double",
                 cfg<decorator::CountChanceDecoratorConfig>(3, 0.125f));
        if (snowy) {
            // addSweetBerryBushesSnowy — chance 12 heightmap double.
            addPatch(t, kSweetBerry, "chance_heightmap_double",
                     cfg<decorator::ChanceDecoratorConfig>(12));
        }
    } else if (snowy) {
        // Sweet berry bushes on cold biomes + taiga grass.
        addPatch(t, kSweetBerry, "count_heightmap_double",
                 cfg<decorator::CountDecoratorConfig>(1));
        addPatchCount(t, kTaigaGrass, 1, true);
    } else if (savanna) {
        addPatchCount(t, kTallGrass, 7);
        addPatchCount(t, kGrass, 20, true);
        addPatchCount(t, kDefaultFlower, 2);
    } else if (mountains) {
        addPatchCount(t, kDefaultFlower, 4);
        addPatchCount(t, kGrass, 1, true);
    } else if (mushroom) {
        // RANDOM_BOOLEAN_SELECTOR(HUGE_RED, HUGE_BROWN) count 1 +
        // mushroom patches.
        auto rbCfg = std::make_shared<RandomBooleanFeatureConfig>();
        rbCfg->featureTrue = ConfiguredFeature{
            featureByName("huge_red_mushroom"),
            cfg<HugeMushroomFeatureConfig>(HugeMushroomFeatureConfig{0, 2})};
        rbCfg->featureFalse = ConfiguredFeature{
            featureByName("huge_brown_mushroom"),
            cfg<HugeMushroomFeatureConfig>(HugeMushroomFeatureConfig{1, 3})};
        push(t[static_cast<std::size_t>(Step::VEGETAL_DECORATION)],
             makeDecorated("random_boolean_selector", rbCfg,
                           "count_heightmap",
                           cfg<decorator::CountDecoratorConfig>(1)));
        addPatch(t, kBrownMushroom, "count_chance_heightmap",
                 cfg<decorator::CountChanceDecoratorConfig>(1, 0.25f));
        addPatch(t, kRedMushroom, "count_chance_heightmap_double",
                 cfg<decorator::CountChanceDecoratorConfig>(1, 0.125f));
    } else if (birch) {
        addPatchCount(t, kDefaultFlower, 2);
        addPatchCount(t, kGrass, 1, true);
        addPatchCount(t, kBrownMushroom, 4);
        addPatch(t, kRedMushroom, "chance_heightmap",
                 cfg<decorator::ChanceDecoratorConfig>(8));
    }

    // Ocean / river vegetation — per-biome Java tables:
    // OceanBiome/DeepOceanBiome/ColdOceanBiome: seagrass + kelp +
    // seagrass-on-stone; LukewarmOceanBiome/DeepLukewarmOceanBiome:
    // seagrass(80) + less kelp; DeepWarmOceanBiome: seagrass(80,0.8);
    // WarmOceanBiome: seagrass(80,0.3) + sea pickles (+coral, pending);
    // RiverBiome: seagrass(48,0.4).
    auto seagrassOnStone = [&]() {
        push(t[static_cast<std::size_t>(Step::VEGETAL_DECORATION)],
             makeDecorated("simple_block",
                 cfg<SimpleBlockFeatureConfig>(SimpleBlockFeatureConfig{
                     blk("minecraft:seagrass"),
                     {"minecraft:stone"}, {"minecraft:water"},
                     {"minecraft:water"}}),
                 "carving_mask",
                 cfg<decorator::CarvingMaskDecoratorConfig>(
                     CarverStep::LIQUID, 0.1f)));
    };
    auto kelp = [&](int ratio) {
        push(t[static_cast<std::size_t>(Step::VEGETAL_DECORATION)],
             makeDecorated("kelp", cfg<DefaultFeatureConfig>(),
                 "top_solid_heightmap_noise_biased",
                 cfg<decorator::TopSolidHeightmapNoiseBiasedDecoratorConfig>(
                     ratio, 80.0, 0.0,
                     HeightmapKind::OCEAN_FLOOR_WG)));
    };
    auto sg = [&](int count, double tall) {
        push(t[static_cast<std::size_t>(Step::VEGETAL_DECORATION)],
             makeDecorated("seagrass",
                 cfg<SeagrassFeatureConfig>(count, tall),
                 "top_solid_heightmap",
                 cfg<decorator::NopeDecoratorConfig>()));
    };
    if (biome == "ocean") {
        sg(48, 0.3); seagrassOnStone(); kelp(120);
    } else if (biome == "deep_ocean") {
        sg(48, 0.8); seagrassOnStone(); kelp(120);
    } else if (biome == "cold_ocean" || biome == "deep_cold_ocean") {
        sg(32, 0.3); seagrassOnStone(); kelp(120);
    } else if (biome == "lukewarm_ocean") {
        sg(80, 0.3); kelp(80);
    } else if (biome == "deep_lukewarm_ocean") {
        sg(80, 0.8); seagrassOnStone(); kelp(80);
    } else if (biome == "deep_warm_ocean") {
        sg(80, 0.8); seagrassOnStone();
    } else if (biome == "warm_ocean") {
        // WarmOceanBiome: SIMPLE_RANDOM_SELECTOR(coral_tree/claw/mushroom)
        // via top_solid_heightmap_noise_biased(20,400,OCEAN_FLOOR_WG).
        auto coralSel = std::make_shared<SimpleRandomFeatureConfig>();
        for (const char* n : {"coral_tree", "coral_claw",
                              "coral_mushroom"})
            coralSel->features.push_back(ConfiguredFeature{
                featureByName(n), cfg<DefaultFeatureConfig>()});
        push(t[static_cast<std::size_t>(Step::VEGETAL_DECORATION)],
             makeDecorated("simple_random_selector", coralSel,
                 "top_solid_heightmap_noise_biased",
                 cfg<decorator::TopSolidHeightmapNoiseBiasedDecoratorConfig>(
                     20, 400.0, 0.0, HeightmapKind::OCEAN_FLOOR_WG)));
        // Sea pickles + seagrass(80,0.3).
        push(t[static_cast<std::size_t>(Step::VEGETAL_DECORATION)],
             makeDecorated("sea_pickle",
                 cfg<SeaPickleFeatureConfig>(SeaPickleFeatureConfig{20}),
                 "chance_top_solid_heightmap",
                 cfg<decorator::ChanceDecoratorConfig>(16)));
        sg(80, 0.3);
    } else if (biome == "river") {
        sg(48, 0.4);
    }

    // Bamboo — JungleBiome.addBamboo (p=0, count 16) and
    // BambooJungleBiome.addBambooJungleTrees (p=0.2 noise-biased).
    if (biome == "jungle" || biome == "jungle_hills" ||
        biome == "jungle_edge" || biome == "modified_jungle" ||
        biome == "modified_jungle_edge") {
        push(t[static_cast<std::size_t>(Step::VEGETAL_DECORATION)],
             makeDecorated("bamboo", cfg<ProbabilityConfig>(0.0f),
                           "count_heightmap_double",
                           cfg<decorator::CountDecoratorConfig>(16)));
    }
    if (biome == "bamboo_jungle" || biome == "bamboo_jungle_hills") {
        push(t[static_cast<std::size_t>(Step::VEGETAL_DECORATION)],
             makeDecorated("bamboo", cfg<ProbabilityConfig>(0.2f),
                           "top_solid_heightmap_noise_biased",
                           cfg<decorator::
                               TopSolidHeightmapNoiseBiasedDecoratorConfig>(
                                   160, 80.0, 0.3,
                                   HeightmapKind::WORLD_SURFACE_WG)));
    }

    // Frozen water biomes — FrozenOceanBiome/DeepFrozenOceanBiome/
    // FrozenRiverBiome: blue ice, water-biome oak trees, default
    // flowers/grass/mushrooms/vegetation (icebergs pending).
    if (biome == "frozen_ocean" || biome == "deep_frozen_ocean" ||
        biome == "frozen_river") {
        push(t[static_cast<std::size_t>(Step::SURFACE_STRUCTURES)],
             makeDecorated("blue_ice", cfg<DefaultFeatureConfig>(),
                           "random_count_range",
                           cfg<decorator::RangeDecoratorConfig>(
                               20, 30, 32, 64)));
        addOneTree(t, treeCfg("minecraft:oak_log", "minecraft:oak_leaves",
                              0, 4, 2, 0, 3, 2, 1, 1, 1), 2);
        addPatchCount(t, kDefaultFlower, 2);
        addPatchCount(t, kGrass, 1, true);
        addPatch(t, kBrownMushroom, "chance_heightmap",
                 cfg<decorator::ChanceDecoratorConfig>(4));
        addPatch(t, kRedMushroom, "chance_heightmap",
                 cfg<decorator::ChanceDecoratorConfig>(8));
        addPatchCount(t, kSugarCane, 10, true);
        addPatch(t, kPumpkin, "chance_heightmap",
                 cfg<decorator::ChanceDecoratorConfig>(32));
    }

    // IceSpikesBiome SURFACE_STRUCTURES.
    if (biome == "ice_spikes") {
        push(t[static_cast<std::size_t>(Step::SURFACE_STRUCTURES)],
             makeDecorated("ice_spike", cfg<DefaultFeatureConfig>(),
                           "count_heightmap",
                           cfg<decorator::CountDecoratorConfig>(3)));
        push(t[static_cast<std::size_t>(Step::SURFACE_STRUCTURES)],
             makeDecorated("ice_patch",
                 cfg<IcePatchFeatureConfig>(IcePatchFeatureConfig{2}),
                 "count_heightmap",
                 cfg<decorator::CountDecoratorConfig>(2)));
    }
}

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
            addVegetation(t, key);
            // addDungeons — every Java overworld biome places monster
            // rooms (UNDERGROUND_STRUCTURES, chance 8).
            push(t[static_cast<std::size_t>(Step::UNDERGROUND_STRUCTURES)],
                 makeDecorated("monster_room", cfg<DefaultFeatureConfig>(),
                               "dungeons",
                               cfg<decorator::ChanceDecoratorConfig>(8)));
            // addDesertFeatures — desert family wells.
            if (std::string(key).find("desert") != std::string::npos)
                push(t[static_cast<std::size_t>(Step::SURFACE_STRUCTURES)],
                     makeDecorated("desert_well",
                                   cfg<DefaultFeatureConfig>(),
                                   "chance_heightmap",
                                   cfg<decorator::ChanceDecoratorConfig>(1000)));
            // addMossyRocks — giant taiga family.
            if (std::string(key).find("giant_") == 0)
                push(t[static_cast<std::size_t>(Step::LOCAL_MODIFICATIONS)],
                     makeDecorated("forest_rock",
                         cfg<ForestRockFeatureConfig>(
                             ForestRockFeatureConfig{
                                 blk("minecraft:mossy_cobblestone"), 0}),
                         "forest_rock",
                         cfg<decorator::CountDecoratorConfig>(3)));
            // DefaultBiomeFeatures.addSprings — every land biome plus the
            // frozen water biomes; plain ocean/river biomes skip it.
            const bool watery =
                (std::string(key).find("ocean") != std::string::npos ||
                 std::string(key) == "river") &&
                std::string(key).find("frozen") == std::string::npos;
            if (!watery) {
                static const std::vector<std::string> kSpringRock = {
                    "minecraft:stone", "minecraft:granite",
                    "minecraft:diorite", "minecraft:andesite"};
                auto& veg = t[static_cast<std::size_t>(Step::VEGETAL_DECORATION)];
                push(veg, makeDecorated("spring_feature",
                    cfg<SpringFeatureConfig>(SpringFeatureConfig{
                        blk("minecraft:water"), true, 4, 1, kSpringRock}),
                    "count_biased_range",
                    cfg<decorator::RangeDecoratorConfig>(50, 8, 8, 256)));
                push(veg, makeDecorated("spring_feature",
                    cfg<SpringFeatureConfig>(SpringFeatureConfig{
                        blk("minecraft:lava"), true, 4, 1, kSpringRock}),
                    "count_very_biased_range",
                    cfg<decorator::RangeDecoratorConfig>(20, 8, 16, 256)));
            }
            // Java adds freeze_top_layer only to cold biomes, but the
            // feature self-gates on temperature < 0.15 — registering it
            // for every biome is equivalent and cheaper to maintain.
            push(t[static_cast<std::size_t>(Step::TOP_LAYER_MODIFICATION)],
                 makeDecorated("freeze_top_layer",
                               cfg<DefaultFeatureConfig>(),
                               "top_layer_modification",
                               cfg<decorator::NopeDecoratorConfig>()));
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

std::vector<Math::BlockPos> decoratedFeaturePositions(
        std::int64_t worldSeed, int chunkX, int chunkZ,
        const std::string& biomeName, const std::string& decoratorName) {
    // Minimal FeatureWorld — the lava_lake decorator only reads
    // maxY()/seaLevel(), matching the default overworld preset.
    class ProbeWorld final : public FeatureWorld {
    public:
        std::uint16_t getBlock(int, int, int) const override { return 0; }
        void setBlock(int, int, int, std::uint16_t) override {}
        int topY(HeightmapKind, int, int) const override { return 0; }
        int seaLevel() const override { return 63; }
        int maxY() const override { return 256; }
        int minY() const override { return 0; }
        const gen::BiomeDefinition& biomeAt(int, int) const override {
            return BiomeRegistry::fromName("plains");
        }
        int skyLight(int, int, int) const override { return 15; }
    };
    static ProbeWorld probe;

    // Locate the named decorator's ConfiguredFeature (step, index) —
    // the tables are static, so cache per (biome, decorator). Compare
    // against the shared registry instance to identify the entry.
    struct Loc {
        int step = -1;
        int index = -1;
        const decorator::ConfiguredDecorator* deco = nullptr;
    };
    using CacheKey = std::pair<std::string, std::string>;
    static std::mutex cacheMutex;
    static std::map<CacheKey, Loc> cache;
    const CacheKey key{biomeName, decoratorName};
    Loc loc;
    {
        std::lock_guard<std::mutex> lock(cacheMutex);
        auto it = cache.find(key);
        if (it != cache.end()) {
            loc = it->second;
        } else {
            const Table& table = tableForBiome(biomeName);
            const auto* targetDeco =
                decorator::configuredDecorator(decoratorName, {}).decorator;
            for (int step = 0; step < 8 && loc.step < 0; ++step) {
                int index = 0;
                for (const auto& feature : table[
                        static_cast<std::size_t>(step)]) {
                    if (const auto* dcfg = dynamic_cast<
                            const DecoratedFeatureConfig*>(
                                feature.config.get());
                        dcfg && dcfg->decorator.decorator == targetDeco) {
                        loc.step = step;
                        loc.index = index;
                        loc.deco = &dcfg->decorator;
                        break;
                    }
                    ++index;
                }
            }
            cache.emplace(key, loc);
        }
    }
    if (loc.step < 0 || !loc.deco) return {};

    const int originX = chunkX * 16;
    const int originZ = chunkZ * 16;
    gen::ChunkRandom random;
    const std::int64_t m = random.setSeed(worldSeed, originX, originZ);
    random.setFeatureSeed(m, loc.index, loc.step);
    return loc.deco->decorator->getPositions(
        probe, random, *loc.deco->config,
        Math::BlockPos(originX, 0, originZ));
}

} // namespace world::gen::feature
