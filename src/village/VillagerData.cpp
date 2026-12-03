#include "village/VillagerData.h"

#include "inventory/ItemRegistry.h"

#include <algorithm>
#include <array>
#include <deque>
#include <random>
#include <string_view>

namespace village {

namespace {

constexpr std::array<const char*, 16> kDyeColors = {
    "white", "orange", "magenta", "light_blue", "yellow", "lime", "pink",
    "gray", "light_gray", "cyan", "purple", "blue", "brown", "green", "red",
    "black"};

// One row of Java's TradeOffers.PROFESSION_TO_LEVELED_TRADE table.
// b2 == nullptr means a single-currency offer. Special b1 markers:
//   "__boat__"  -> villager-type boat (fisherman L5)
//   costRandom  -> emerald price rolled as b1n + 5 + rand(15) per villager
//                  (Java's SellEnchantedToolFactory price = base + level)
struct OfferSpec {
    const char* b1;
    int b1n;
    const char* b2;
    int b2n;
    const char* sell;
    int selln;
    int maxUses;
    int xp;
    bool costRandom = false;
};

int itemId(const char* identifier) {
    if (!identifier) return -1;
    const auto* def = inventory::ItemRegistry::byIdentifier(identifier);
    return def ? def->id : -1;
}

std::string dyeId(const char* color, const char* suffix) {
    return std::string("minecraft:") + color + "_" + suffix;
}

// Builds the Java table. Levels 1..5; professions None/Nitwit have none.
const std::vector<OfferSpec>& specsFor(VillagerProfession prof, int level) {
    // Static tables are built once per (profession, level) pair.
    static std::vector<std::vector<std::vector<OfferSpec>>> table;
    static bool initialized = false;
    if (!initialized) {
        initialized = true;
        table.resize(15);
        auto& T = table;

        // ---- FARMER (Java TradeOffers.FARMER) ----
        T[6] = {
            {{"minecraft:wheat", 20, nullptr, 0, "minecraft:emerald", 1, 16, 2},
             {"minecraft:potato", 26, nullptr, 0, "minecraft:emerald", 1, 16, 2},
             {"minecraft:carrot", 22, nullptr, 0, "minecraft:emerald", 1, 16, 2},
             {"minecraft:beetroot", 15, nullptr, 0, "minecraft:emerald", 1, 16, 2},
             {"minecraft:emerald", 1, nullptr, 0, "minecraft:bread", 6, 16, 1}},
            {{"minecraft:pumpkin", 6, nullptr, 0, "minecraft:emerald", 1, 12, 10},
             {"minecraft:emerald", 1, nullptr, 0, "minecraft:pumpkin_pie", 1, 12, 5},
             {"minecraft:emerald", 1, nullptr, 0, "minecraft:apple", 4, 16, 5}},
            {{"minecraft:emerald", 3, nullptr, 0, "minecraft:cookie", 18, 12, 10},
             {"minecraft:melon", 4, nullptr, 0, "minecraft:emerald", 1, 12, 20}},
            {{"minecraft:emerald", 1, nullptr, 0, "minecraft:cake", 1, 12, 15}},
            {{"minecraft:emerald", 3, nullptr, 0, "minecraft:golden_carrot", 3, 30, 30},
             {"minecraft:emerald", 4, nullptr, 0, "minecraft:glistering_melon_slice", 3, 30, 30}},
        };

        // ---- FISHERMAN ----
        T[7] = {
            {{"minecraft:string", 20, nullptr, 0, "minecraft:emerald", 1, 16, 2},
             {"minecraft:coal", 10, nullptr, 0, "minecraft:emerald", 1, 16, 2},
             {"minecraft:emerald", 1, "minecraft:cod", 6, "minecraft:cooked_cod", 6, 16, 1},
             {"minecraft:emerald", 3, nullptr, 0, "minecraft:cod_bucket", 1, 16, 1}},
            {{"minecraft:cod", 15, nullptr, 0, "minecraft:emerald", 1, 16, 10},
             {"minecraft:emerald", 1, "minecraft:salmon", 6, "minecraft:cooked_salmon", 6, 16, 5},
             {"minecraft:emerald", 2, nullptr, 0, "minecraft:campfire", 1, 12, 5}},
            {{"minecraft:salmon", 13, nullptr, 0, "minecraft:emerald", 1, 16, 20},
             {"minecraft:emerald", 3, nullptr, 0, "minecraft:fishing_rod", 1, 3, 10, true}},
            {{"minecraft:tropical_fish", 6, nullptr, 0, "minecraft:emerald", 1, 12, 30}},
            {{"minecraft:pufferfish", 4, nullptr, 0, "minecraft:emerald", 1, 12, 30},
             {"__boat__", 1, nullptr, 0, "minecraft:emerald", 1, 12, 30}},
        };

        // ---- SHEPHERD ----
        {
            T[12] = {
                {{"minecraft:white_wool", 18, nullptr, 0, "minecraft:emerald", 1, 16, 2},
                 {"minecraft:brown_wool", 18, nullptr, 0, "minecraft:emerald", 1, 16, 2},
                 {"minecraft:black_wool", 18, nullptr, 0, "minecraft:emerald", 1, 16, 2},
                 {"minecraft:gray_wool", 18, nullptr, 0, "minecraft:emerald", 1, 16, 2},
                 {"minecraft:emerald", 2, nullptr, 0, "minecraft:shears", 1, 12, 1}},
            };
            // L2: five dye buys + 16 wool sells + 16 carpet sells.
            auto l2 = std::vector<OfferSpec>{};
            for (const char* c : {"white", "gray", "black", "light_blue", "lime"}) {
                std::string id = dyeId(c, "dye");
                // OfferSpec holds const char* — store via a static pool.
                static std::deque<std::string> dyePool;
                dyePool.push_back(id);
                l2.push_back({dyePool.back().c_str(), 12, nullptr, 0,
                              "minecraft:emerald", 1, 16, 10});
            }
            for (const char* c : kDyeColors) {
                static std::deque<std::string> woolPool, carpetPool;
                woolPool.push_back(dyeId(c, "wool"));
                carpetPool.push_back(dyeId(c, "carpet"));
                l2.push_back({"minecraft:emerald", 1, nullptr, 0,
                              woolPool.back().c_str(), 1, 16, 5});
                l2.push_back({"minecraft:emerald", 1, nullptr, 0,
                              carpetPool.back().c_str(), 4, 16, 5});
            }
            T[12].push_back(std::move(l2));
            // L3: five dye buys + 16 bed sells (3 emeralds each).
            auto l3 = std::vector<OfferSpec>{};
            for (const char* c : {"yellow", "light_gray", "orange", "red", "pink"}) {
                static std::deque<std::string> dyePool3;
                dyePool3.push_back(dyeId(c, "dye"));
                l3.push_back({dyePool3.back().c_str(), 12, nullptr, 0,
                              "minecraft:emerald", 1, 16, 20});
            }
            for (const char* c : kDyeColors) {
                static std::deque<std::string> bedPool;
                bedPool.push_back(dyeId(c, "bed"));
                l3.push_back({"minecraft:emerald", 3, nullptr, 0,
                              bedPool.back().c_str(), 1, 12, 10});
            }
            T[12].push_back(std::move(l3));
            // L4: six dye buys + 16 banner sells (3 emeralds each).
            auto l4 = std::vector<OfferSpec>{};
            for (const char* c : {"brown", "purple", "blue", "green", "magenta", "cyan"}) {
                static std::deque<std::string> dyePool4;
                dyePool4.push_back(dyeId(c, "dye"));
                l4.push_back({dyePool4.back().c_str(), 12, nullptr, 0,
                              "minecraft:emerald", 1, 16, 30});
            }
            for (const char* c : kDyeColors) {
                static std::deque<std::string> bannerPool;
                bannerPool.push_back(dyeId(c, "banner"));
                l4.push_back({"minecraft:emerald", 3, nullptr, 0,
                              bannerPool.back().c_str(), 1, 12, 15});
            }
            T[12].push_back(std::move(l4));
            T[12].push_back({
                {"minecraft:emerald", 2, nullptr, 0, "minecraft:painting", 3, 30, 30},
            });
        }

        // ---- FLETCHER ----
        T[8] = {
            {{"minecraft:stick", 32, nullptr, 0, "minecraft:emerald", 1, 16, 2},
             {"minecraft:emerald", 1, nullptr, 0, "minecraft:arrow", 16, 12, 1},
             {"minecraft:emerald", 1, "minecraft:gravel", 10, "minecraft:flint", 10, 12, 1}},
            {{"minecraft:flint", 26, nullptr, 0, "minecraft:emerald", 1, 12, 10},
             {"minecraft:emerald", 2, nullptr, 0, "minecraft:bow", 1, 12, 5}},
            {{"minecraft:string", 14, nullptr, 0, "minecraft:emerald", 1, 16, 20},
             {"minecraft:emerald", 3, nullptr, 0, "minecraft:crossbow", 1, 12, 10}},
            {{"minecraft:feather", 24, nullptr, 0, "minecraft:emerald", 1, 16, 30},
             {"minecraft:emerald", 2, nullptr, 0, "minecraft:bow", 1, 3, 15, true}},
            {{"minecraft:tripwire_hook", 8, nullptr, 0, "minecraft:emerald", 1, 12, 30},
             {"minecraft:emerald", 3, nullptr, 0, "minecraft:crossbow", 1, 3, 15, true}},
        };

        // ---- LIBRARIAN (EnchantBookFactory entries omitted: no NBT) ----
        T[10] = {
            {{"minecraft:paper", 24, nullptr, 0, "minecraft:emerald", 1, 16, 2},
             {"minecraft:emerald", 6, nullptr, 0, "minecraft:bookshelf", 3, 12, 1}},
            {{"minecraft:book", 4, nullptr, 0, "minecraft:emerald", 1, 12, 10},
             {"minecraft:emerald", 1, nullptr, 0, "minecraft:lantern", 1, 12, 5}},
            {{"minecraft:ink_sac", 5, nullptr, 0, "minecraft:emerald", 1, 12, 20},
             {"minecraft:emerald", 1, nullptr, 0, "minecraft:glass", 4, 12, 10}},
            {{"minecraft:writable_book", 2, nullptr, 0, "minecraft:emerald", 1, 12, 30},
             {"minecraft:emerald", 5, nullptr, 0, "minecraft:clock", 1, 15, 15},
             {"minecraft:emerald", 4, nullptr, 0, "minecraft:compass", 1, 15, 15}},
            {{"minecraft:emerald", 20, nullptr, 0, "minecraft:name_tag", 1, 30, 30}},
        };

        // ---- CARTOGRAPHER (SellMapFactory omitted: map items unsupported) ----
        T[4] = {
            {{"minecraft:paper", 24, nullptr, 0, "minecraft:emerald", 1, 16, 2},
             {"minecraft:emerald", 7, nullptr, 0, "minecraft:map", 1, 12, 1}},
            {{"minecraft:glass_pane", 11, nullptr, 0, "minecraft:emerald", 1, 16, 10}},
            {{"minecraft:compass", 1, nullptr, 0, "minecraft:emerald", 1, 12, 20}},
            {{"minecraft:emerald", 7, nullptr, 0, "minecraft:item_frame", 1, 15, 15},
             {"minecraft:emerald", 3, nullptr, 0, "minecraft:white_banner", 1, 15, 15}},
            {{"minecraft:emerald", 8, nullptr, 0, "minecraft:globe_banner_pattern", 1, 30, 30}},
        };

        // ---- CLERIC ----
        T[5] = {
            {{"minecraft:rotten_flesh", 32, nullptr, 0, "minecraft:emerald", 1, 16, 2},
             {"minecraft:emerald", 1, nullptr, 0, "minecraft:redstone", 2, 12, 1}},
            {{"minecraft:gold_ingot", 3, nullptr, 0, "minecraft:emerald", 1, 12, 10},
             {"minecraft:emerald", 1, nullptr, 0, "minecraft:lapis_lazuli", 1, 12, 5}},
            {{"minecraft:rabbit_foot", 2, nullptr, 0, "minecraft:emerald", 1, 12, 20},
             {"minecraft:emerald", 4, nullptr, 0, "minecraft:glowstone", 1, 12, 10}},
            {{"minecraft:scute", 4, nullptr, 0, "minecraft:emerald", 1, 12, 30},
             {"minecraft:glass_bottle", 9, nullptr, 0, "minecraft:emerald", 1, 12, 30},
             {"minecraft:emerald", 5, nullptr, 0, "minecraft:ender_pearl", 1, 15, 15}},
            {{"minecraft:nether_wart", 22, nullptr, 0, "minecraft:emerald", 1, 12, 30},
             {"minecraft:emerald", 3, nullptr, 0, "minecraft:experience_bottle", 1, 30, 30}},
        };

        // ---- ARMORER (SellEnchantedTool -> plain tool, rolled price) ----
        T[2] = {
            {{"minecraft:coal", 15, nullptr, 0, "minecraft:emerald", 1, 16, 2},
             {"minecraft:emerald", 7, nullptr, 0, "minecraft:iron_leggings", 1, 12, 1},
             {"minecraft:emerald", 4, nullptr, 0, "minecraft:iron_boots", 1, 12, 1},
             {"minecraft:emerald", 5, nullptr, 0, "minecraft:iron_helmet", 1, 12, 1},
             {"minecraft:emerald", 9, nullptr, 0, "minecraft:iron_chestplate", 1, 12, 1}},
            {{"minecraft:iron_ingot", 4, nullptr, 0, "minecraft:emerald", 1, 12, 10},
             {"minecraft:emerald", 36, nullptr, 0, "minecraft:bell", 1, 12, 5},
             {"minecraft:emerald", 1, nullptr, 0, "minecraft:chainmail_boots", 1, 12, 5},
             {"minecraft:emerald", 3, nullptr, 0, "minecraft:chainmail_leggings", 1, 12, 5}},
            {{"minecraft:lava_bucket", 1, nullptr, 0, "minecraft:emerald", 1, 12, 20},
             {"minecraft:diamond", 1, nullptr, 0, "minecraft:emerald", 1, 12, 20},
             {"minecraft:emerald", 1, nullptr, 0, "minecraft:chainmail_helmet", 1, 12, 10},
             {"minecraft:emerald", 4, nullptr, 0, "minecraft:chainmail_chestplate", 1, 12, 10},
             {"minecraft:emerald", 5, nullptr, 0, "minecraft:shield", 1, 12, 10}},
            {{"minecraft:emerald", 14, nullptr, 0, "minecraft:diamond_leggings", 1, 3, 15, true},
             {"minecraft:emerald", 8, nullptr, 0, "minecraft:diamond_boots", 1, 3, 15, true}},
            {{"minecraft:emerald", 8, nullptr, 0, "minecraft:diamond_helmet", 1, 3, 30, true},
             {"minecraft:emerald", 16, nullptr, 0, "minecraft:diamond_chestplate", 1, 3, 30, true}},
        };

        // ---- WEAPONSMITH ----
        T[14] = {
            {{"minecraft:coal", 15, nullptr, 0, "minecraft:emerald", 1, 16, 2},
             {"minecraft:emerald", 3, nullptr, 0, "minecraft:iron_axe", 1, 12, 1},
             {"minecraft:emerald", 2, nullptr, 0, "minecraft:iron_sword", 1, 3, 1, true}},
            {{"minecraft:iron_ingot", 4, nullptr, 0, "minecraft:emerald", 1, 12, 10},
             {"minecraft:emerald", 36, nullptr, 0, "minecraft:bell", 1, 12, 5}},
            {{"minecraft:flint", 24, nullptr, 0, "minecraft:emerald", 1, 12, 20}},
            {{"minecraft:diamond", 1, nullptr, 0, "minecraft:emerald", 1, 12, 30},
             {"minecraft:emerald", 12, nullptr, 0, "minecraft:diamond_axe", 1, 3, 15, true}},
            {{"minecraft:emerald", 8, nullptr, 0, "minecraft:diamond_sword", 1, 3, 30, true}},
        };

        // ---- TOOLSMITH ----
        T[13] = {
            {{"minecraft:coal", 15, nullptr, 0, "minecraft:emerald", 1, 16, 2},
             {"minecraft:emerald", 1, nullptr, 0, "minecraft:stone_axe", 1, 12, 1},
             {"minecraft:emerald", 1, nullptr, 0, "minecraft:stone_shovel", 1, 12, 1},
             {"minecraft:emerald", 1, nullptr, 0, "minecraft:stone_pickaxe", 1, 12, 1},
             {"minecraft:emerald", 1, nullptr, 0, "minecraft:stone_hoe", 1, 12, 1}},
            {{"minecraft:iron_ingot", 4, nullptr, 0, "minecraft:emerald", 1, 12, 10},
             {"minecraft:emerald", 36, nullptr, 0, "minecraft:bell", 1, 12, 5}},
            {{"minecraft:flint", 30, nullptr, 0, "minecraft:emerald", 1, 12, 20},
             {"minecraft:emerald", 1, nullptr, 0, "minecraft:iron_axe", 1, 3, 10, true},
             {"minecraft:emerald", 2, nullptr, 0, "minecraft:iron_shovel", 1, 3, 10, true},
             {"minecraft:emerald", 3, nullptr, 0, "minecraft:iron_pickaxe", 1, 3, 10, true},
             {"minecraft:emerald", 4, nullptr, 0, "minecraft:diamond_hoe", 1, 3, 10}},
            {{"minecraft:diamond", 1, nullptr, 0, "minecraft:emerald", 1, 12, 30},
             {"minecraft:emerald", 12, nullptr, 0, "minecraft:diamond_axe", 1, 3, 15, true},
             {"minecraft:emerald", 5, nullptr, 0, "minecraft:diamond_shovel", 1, 3, 15, true}},
            {{"minecraft:emerald", 13, nullptr, 0, "minecraft:diamond_pickaxe", 1, 3, 30, true}},
        };

        // ---- BUTCHER ----
        T[3] = {
            {{"minecraft:chicken", 14, nullptr, 0, "minecraft:emerald", 1, 16, 2},
             {"minecraft:porkchop", 7, nullptr, 0, "minecraft:emerald", 1, 16, 2},
             {"minecraft:rabbit", 4, nullptr, 0, "minecraft:emerald", 1, 16, 2},
             {"minecraft:emerald", 1, nullptr, 0, "minecraft:rabbit_stew", 1, 12, 1}},
            {{"minecraft:coal", 15, nullptr, 0, "minecraft:emerald", 1, 16, 2},
             {"minecraft:emerald", 1, nullptr, 0, "minecraft:cooked_porkchop", 5, 16, 5},
             {"minecraft:emerald", 1, nullptr, 0, "minecraft:cooked_chicken", 8, 16, 5}},
            {{"minecraft:mutton", 7, nullptr, 0, "minecraft:emerald", 1, 16, 20},
             {"minecraft:beef", 10, nullptr, 0, "minecraft:emerald", 1, 16, 20}},
            {{"minecraft:dried_kelp_block", 10, nullptr, 0, "minecraft:emerald", 1, 12, 30}},
            {{"minecraft:sweet_berries", 10, nullptr, 0, "minecraft:emerald", 1, 12, 30}},
        };

        // ---- LEATHERWORKER (SellDyedArmor -> plain leather armor) ----
        T[9] = {
            {{"minecraft:leather", 6, nullptr, 0, "minecraft:emerald", 1, 16, 2},
             {"minecraft:emerald", 3, nullptr, 0, "minecraft:leather_leggings", 1, 12, 5},
             {"minecraft:emerald", 7, nullptr, 0, "minecraft:leather_chestplate", 1, 12, 5}},
            {{"minecraft:flint", 26, nullptr, 0, "minecraft:emerald", 1, 12, 10},
             {"minecraft:emerald", 5, nullptr, 0, "minecraft:leather_helmet", 1, 12, 5},
             {"minecraft:emerald", 4, nullptr, 0, "minecraft:leather_boots", 1, 12, 5}},
            {{"minecraft:rabbit_hide", 9, nullptr, 0, "minecraft:emerald", 1, 12, 20},
             {"minecraft:emerald", 7, nullptr, 0, "minecraft:leather_chestplate", 1, 12, 10}},
            {{"minecraft:scute", 4, nullptr, 0, "minecraft:emerald", 1, 12, 30},
             {"minecraft:emerald", 6, nullptr, 0, "minecraft:leather_horse_armor", 1, 12, 15}},
            {{"minecraft:emerald", 6, nullptr, 0, "minecraft:saddle", 1, 12, 30},
             {"minecraft:emerald", 5, nullptr, 0, "minecraft:leather_helmet", 1, 12, 30}},
        };

        // ---- MASON ----
        {
            auto l4 = std::vector<OfferSpec>{
                {"minecraft:quartz", 12, nullptr, 0, "minecraft:emerald", 1, 12, 30},
            };
            for (const char* c : kDyeColors) {
                static std::deque<std::string> terracotta, glazed;
                terracotta.push_back(dyeId(c, "terracotta"));
                glazed.push_back(dyeId(c, "glazed_terracotta"));
                l4.push_back({"minecraft:emerald", 1, nullptr, 0,
                              terracotta.back().c_str(), 1, 12, 15});
                l4.push_back({"minecraft:emerald", 1, nullptr, 0,
                              glazed.back().c_str(), 1, 12, 15});
            }
            T[11] = {
                {{"minecraft:clay_ball", 10, nullptr, 0, "minecraft:emerald", 1, 16, 2},
                 {"minecraft:emerald", 1, nullptr, 0, "minecraft:brick", 10, 16, 1}},
                {{"minecraft:stone", 20, nullptr, 0, "minecraft:emerald", 1, 16, 10},
                 {"minecraft:emerald", 1, nullptr, 0, "minecraft:chiseled_stone_bricks", 4, 16, 5}},
                {{"minecraft:granite", 16, nullptr, 0, "minecraft:emerald", 1, 16, 20},
                 {"minecraft:andesite", 16, nullptr, 0, "minecraft:emerald", 1, 16, 20},
                 {"minecraft:diorite", 16, nullptr, 0, "minecraft:emerald", 1, 16, 20},
                 {"minecraft:emerald", 1, nullptr, 0, "minecraft:polished_andesite", 4, 16, 10},
                 {"minecraft:emerald", 1, nullptr, 0, "minecraft:polished_diorite", 4, 16, 10},
                 {"minecraft:emerald", 1, nullptr, 0, "minecraft:polished_granite", 4, 16, 10}},
                std::move(l4),
                {{"minecraft:emerald", 1, nullptr, 0, "minecraft:quartz_pillar", 1, 12, 30},
                 {"minecraft:emerald", 1, nullptr, 0, "minecraft:quartz_block", 1, 12, 30}},
            };
        }
    }
    const int idx = static_cast<int>(prof);
    static const std::vector<OfferSpec> empty;
    if (idx < 0 || idx >= static_cast<int>(table.size())) return empty;
    const auto& levels = table[idx];
    if (level < 1 || level > static_cast<int>(levels.size())) return empty;
    return levels[level - 1];
}

const char* boatForType(VillagerType type) {
    switch (type) {
        case VillagerType::Taiga:
        case VillagerType::Snow: return "minecraft:spruce_boat";
        case VillagerType::Desert:
        case VillagerType::Jungle: return "minecraft:jungle_boat";
        case VillagerType::Savanna: return "minecraft:acacia_boat";
        case VillagerType::Swamp: return "minecraft:dark_oak_boat";
        case VillagerType::Plains:
        default: return "minecraft:oak_boat";
    }
}

int specCount(VillagerProfession prof, int level) {
    return static_cast<int>(specsFor(prof, level).size());
}

} // namespace

const char* villagerTypeName(VillagerType type) {
    switch (type) {
        case VillagerType::Desert: return "Desert";
        case VillagerType::Savanna: return "Savanna";
        case VillagerType::Taiga: return "Taiga";
        case VillagerType::Snow: return "Snow";
        case VillagerType::Jungle: return "Jungle";
        case VillagerType::Swamp: return "Swamp";
        case VillagerType::Plains:
        default: return "Plains";
    }
}

const char* professionSkinName(VillagerProfession profession) {
    switch (profession) {
        case VillagerProfession::Armorer: return "armorer";
        case VillagerProfession::Butcher: return "butcher";
        case VillagerProfession::Cartographer: return "cartographer";
        case VillagerProfession::Cleric: return "cleric";
        case VillagerProfession::Farmer: return "farmer";
        case VillagerProfession::Fisherman: return "fisherman";
        case VillagerProfession::Fletcher: return "fletcher";
        case VillagerProfession::Leatherworker: return "leatherworker";
        case VillagerProfession::Librarian: return "librarian";
        case VillagerProfession::Mason: return "mason";
        case VillagerProfession::Nitwit: return "nitwit";
        case VillagerProfession::Shepherd: return "shepherd";
        case VillagerProfession::Toolsmith: return "toolsmith";
        case VillagerProfession::Weaponsmith: return "weaponsmith";
        case VillagerProfession::None:
        default: return "";
    }
}

const char* typeSkinName(VillagerType type) {
    switch (type) {
        case VillagerType::Desert: return "desert";
        case VillagerType::Savanna: return "savanna";
        case VillagerType::Taiga: return "taiga";
        case VillagerType::Snow: return "snow";
        case VillagerType::Jungle: return "jungle";
        case VillagerType::Swamp: return "swamp";
        case VillagerType::Plains:
        default: return "plains";
    }
}

const char* levelBadgeName(int level) {
    switch (level) {
        case 2: return "iron";
        case 3: return "gold";
        case 4: return "emerald";
        case 5: return "diamond";
        case 1:
        default: return "stone";
    }
}

const char* villagerProfessionName(VillagerProfession profession) {
    switch (profession) {
        case VillagerProfession::Armorer: return "Armorer";
        case VillagerProfession::Butcher: return "Butcher";
        case VillagerProfession::Cartographer: return "Cartographer";
        case VillagerProfession::Cleric: return "Cleric";
        case VillagerProfession::Farmer: return "Farmer";
        case VillagerProfession::Fisherman: return "Fisherman";
        case VillagerProfession::Fletcher: return "Fletcher";
        case VillagerProfession::Leatherworker: return "Leatherworker";
        case VillagerProfession::Librarian: return "Librarian";
        case VillagerProfession::Mason: return "Mason";
        case VillagerProfession::Nitwit: return "Nitwit";
        case VillagerProfession::Shepherd: return "Shepherd";
        case VillagerProfession::Toolsmith: return "Toolsmith";
        case VillagerProfession::Weaponsmith: return "Weaponsmith";
        case VillagerProfession::None:
        default: return "Unemployed";
    }
}

std::string professionDisplayName(VillagerProfession profession) {
    return villagerProfessionName(profession);
}

VillagerType villagerTypeForBiome(std::string_view biome) {
    if (biome.find("desert") != std::string_view::npos) return VillagerType::Desert;
    if (biome.find("savanna") != std::string_view::npos) return VillagerType::Savanna;
    if (biome.find("taiga") != std::string_view::npos) return VillagerType::Taiga;
    if (biome.find("snow") != std::string_view::npos) return VillagerType::Snow;
    if (biome.find("jungle") != std::string_view::npos) return VillagerType::Jungle;
    if (biome.find("swamp") != std::string_view::npos) return VillagerType::Swamp;
    return VillagerType::Plains;
}

int lowerLevelExperience(int level) {
    constexpr int base[] = {0, 10, 70, 150, 250};
    return (level >= 1 && level <= 5) ? base[level - 1] : 0;
}

int upperLevelExperience(int level) {
    constexpr int base[] = {0, 10, 70, 150, 250};
    return (level >= 1 && level < 5) ? base[level] : 0;
}

bool canLevelUp(int level) {
    return level >= 1 && level < kVillagerMaxLevel;
}

int offerSpecTotal(VillagerProfession prof, int maxLevel) {
    int total = 0;
    for (int l = 1; l <= maxLevel; ++l) total += specCount(prof, l);
    return total;
}

namespace {

// Fills offers for levels 1..level. When `uses` is given, offer.uses is
// pulled from it by template ordinal (level 1 specs first) so per-offer
// stock stays stable as the villager levels up.
std::vector<TradeOffer> generateOffersImpl(VillagerType type,
                                           VillagerProfession profession,
                                           int level, int entityId,
                                           const std::vector<int>* uses) {
    std::vector<TradeOffer> out;
    if (profession == VillagerProfession::None ||
        profession == VillagerProfession::Nitwit || level < 1) return out;

    // Seeded per villager for Java's random price rolls (enchanted tools).
    std::mt19937 rng(static_cast<std::uint32_t>(entityId) ^
                     (static_cast<std::uint32_t>(profession) << 8) ^
                     static_cast<std::uint32_t>(level * 7919));
    int ordinal = 0;
    for (int l = 1; l <= level; ++l) {
        for (const OfferSpec& spec : specsFor(profession, l)) {
            const int myOrdinal = ++ordinal;
            TradeOffer offer;
            offer.maxUses = spec.maxUses;
            offer.experience = spec.xp;
            offer.specIndex = myOrdinal;
            offer.uses = (uses && myOrdinal - 1 < static_cast<int>(uses->size()))
                ? (*uses)[myOrdinal - 1] : 0;
            // buy1
            if (std::string_view(spec.b1) == "__boat__") {
                offer.buy1Item = itemId(boatForType(type));
                offer.buy1Count = spec.b1n;
            } else {
                offer.buy1Item = itemId(spec.b1);
                offer.buy1Count = spec.costRandom
                    ? spec.b1n + 5 + static_cast<int>(rng() % 15)
                    : spec.b1n;
            }
            if (spec.b2) {
                offer.buy2Item = itemId(spec.b2);
                offer.buy2Count = spec.b2n;
            }
            offer.sellItem = itemId(spec.sell);
            offer.sellCount = spec.selln;
            if (offer.buy1Item < 0 || offer.sellItem < 0 ||
                (spec.b2 && offer.buy2Item < 0)) continue;
            out.push_back(offer);
        }
    }
    return out;
}

} // namespace

std::vector<TradeOffer> generateOffers(const VillagerTradeState& state,
                                       int entityId) {
    return generateOffersImpl(state.type, state.profession, state.level,
                              entityId, &state.offerUses);
}

std::vector<TradeOffer> generateOffers(VillagerType type,
                                       VillagerProfession profession,
                                       int level, int entityId) {
    return generateOffersImpl(type, profession, level, entityId, nullptr);
}

int offerUsesSize(VillagerProfession profession, int level) {
    return offerSpecTotal(profession, std::max(1, level));
}

} // namespace village
