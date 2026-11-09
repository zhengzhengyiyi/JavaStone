#include "world/structure/SavannaVillageData.h"
#include "world/structure/pool/StructurePoolBasedGenerator.h"
#include "world/structure/pool/StructurePool.h"
#include "world/structure/pool/SinglePoolElement.h"
#include "world/structure/processor/RuleStructureProcessor.h"
#include "world/structure/processor/StructureProcessorRule.h"
#include "world/structure/rule/RandomBlockMatchRuleTest.h"
#include "world/structure/rule/BlockMatchRuleTest.h"
#include "world/structure/rule/TagMatchRuleTest.h"
#include "world/structure/rule/AlwaysTrueRuleTest.h"
#include "block/Blocks.h"
#include "block/BlockState.h"

#include <atomic>
#include <mutex>

namespace world::structure {

void SavannaVillageData::initialize() {
    // Runs once: chunk generation calls this per chunk from multiple
    // worker threads, and REGISTRY.add mutates a shared unordered_map.
    static std::atomic<bool> done{{false}};
    if (done.load(std::memory_order_acquire)) return;
    static std::mutex initMutex;
    std::lock_guard<std::mutex> initLock(initMutex);
    if (done.load(std::memory_order_relaxed)) return;
    // Zombie processor - adds cobwebs and removes doors/torches
    auto zombieProcessor = std::make_shared<processor::RuleStructureProcessor>(
        std::vector<std::shared_ptr<processor::StructureProcessorRule>>{
            std::make_shared<processor::StructureProcessorRule>(
                std::make_shared<rule::TagMatchRuleTest>("doors", std::unordered_set<std::string>{"minecraft:oak_door"}),
                rule::AlwaysTrueRuleTest::INSTANCE,
                block::BlockState(block::Blocks::AIR)
            ),
            std::make_shared<processor::StructureProcessorRule>(
                std::make_shared<rule::BlockMatchRuleTest>(block::Blocks::TORCH),
                rule::AlwaysTrueRuleTest::INSTANCE,
                block::BlockState(block::Blocks::AIR)
            ),
            std::make_shared<processor::StructureProcessorRule>(
                std::make_shared<rule::BlockMatchRuleTest>(block::Blocks::WALL_TORCH),
                rule::AlwaysTrueRuleTest::INSTANCE,
                block::BlockState(block::Blocks::AIR)
            ),
            std::make_shared<processor::StructureProcessorRule>(
                std::make_shared<rule::RandomBlockMatchRuleTest>(block::Blocks::ACACIA_PLANKS, 0.2f),
                rule::AlwaysTrueRuleTest::INSTANCE,
                block::BlockState(block::Blocks::COBWEB)
            ),
            std::make_shared<processor::StructureProcessorRule>(
                std::make_shared<rule::RandomBlockMatchRuleTest>(block::Blocks::ACACIA_STAIRS, 0.2f),
                rule::AlwaysTrueRuleTest::INSTANCE,
                block::BlockState(block::Blocks::COBWEB)
            ),
            std::make_shared<processor::StructureProcessorRule>(
                std::make_shared<rule::RandomBlockMatchRuleTest>(block::Blocks::ACACIA_LOG, 0.05f),
                rule::AlwaysTrueRuleTest::INSTANCE,
                block::BlockState(block::Blocks::COBWEB)
            ),
            std::make_shared<processor::StructureProcessorRule>(
                std::make_shared<rule::RandomBlockMatchRuleTest>(block::Blocks::ACACIA_WOOD, 0.05f),
                rule::AlwaysTrueRuleTest::INSTANCE,
                block::BlockState(block::Blocks::COBWEB)
            ),
            std::make_shared<processor::StructureProcessorRule>(
                std::make_shared<rule::RandomBlockMatchRuleTest>(block::Blocks::ORANGE_TERRACOTTA, 0.05f),
                rule::AlwaysTrueRuleTest::INSTANCE,
                block::BlockState(block::Blocks::COBWEB)
            ),
            std::make_shared<processor::StructureProcessorRule>(
                std::make_shared<rule::RandomBlockMatchRuleTest>(block::Blocks::YELLOW_TERRACOTTA, 0.05f),
                rule::AlwaysTrueRuleTest::INSTANCE,
                block::BlockState(block::Blocks::COBWEB)
            ),
            std::make_shared<processor::StructureProcessorRule>(
                std::make_shared<rule::RandomBlockMatchRuleTest>(block::Blocks::RED_TERRACOTTA, 0.05f),
                rule::AlwaysTrueRuleTest::INSTANCE,
                block::BlockState(block::Blocks::COBWEB)
            ),
            std::make_shared<processor::StructureProcessorRule>(
                std::make_shared<rule::RandomBlockMatchRuleTest>(block::Blocks::GLASS_PANE, 0.5f),
                rule::AlwaysTrueRuleTest::INSTANCE,
                block::BlockState(block::Blocks::COBWEB)
            )
        }
    );

    // Street processor - handles grass path over water
    auto streetProcessor = std::make_shared<processor::RuleStructureProcessor>(
        std::vector<std::shared_ptr<processor::StructureProcessorRule>>{
            std::make_shared<processor::StructureProcessorRule>(
                std::make_shared<rule::BlockMatchRuleTest>(block::Blocks::GRASS_PATH),
                std::make_shared<rule::BlockMatchRuleTest>(block::Blocks::WATER),
                block::BlockState(block::Blocks::ACACIA_PLANKS)
            ),
            std::make_shared<processor::StructureProcessorRule>(
                std::make_shared<rule::RandomBlockMatchRuleTest>(block::Blocks::GRASS_PATH, 0.2f),
                rule::AlwaysTrueRuleTest::INSTANCE,
                block::BlockState(block::Blocks::GRASS_BLOCK)
            ),
            std::make_shared<processor::StructureProcessorRule>(
                std::make_shared<rule::BlockMatchRuleTest>(block::Blocks::GRASS_BLOCK),
                std::make_shared<rule::BlockMatchRuleTest>(block::Blocks::WATER),
                block::BlockState(block::Blocks::WATER)
            ),
            std::make_shared<processor::StructureProcessorRule>(
                std::make_shared<rule::BlockMatchRuleTest>(block::Blocks::DIRT),
                std::make_shared<rule::BlockMatchRuleTest>(block::Blocks::WATER),
                block::BlockState(block::Blocks::WATER)
            )
        }
    );

    // Crop processor - converts wheat to melon stems
    auto cropProcessor = std::make_shared<processor::RuleStructureProcessor>(
        std::vector<std::shared_ptr<processor::StructureProcessorRule>>{
            std::make_shared<processor::StructureProcessorRule>(
                std::make_shared<rule::RandomBlockMatchRuleTest>(block::Blocks::WHEAT, 0.1f),
                rule::AlwaysTrueRuleTest::INSTANCE,
                block::BlockState(block::Blocks::MELON_STEM)
            )
        }
    );

    // Register town centers pool
    auto townCentersPool = std::make_shared<pool::StructurePool>(
        std::make_shared<util::Identifier>("village/savanna/town_centers"),
        std::make_shared<util::Identifier>("empty"),
        std::vector<std::pair<std::shared_ptr<pool::StructurePoolElement>, int>>{
            {std::make_shared<pool::SinglePoolElement>("village/savanna/town_centers/savanna_meeting_point_1", pool::StructurePool::Projection::RIGID), 100},
            {std::make_shared<pool::SinglePoolElement>("village/savanna/town_centers/savanna_meeting_point_2", pool::StructurePool::Projection::RIGID), 50},
            {std::make_shared<pool::SinglePoolElement>("village/savanna/town_centers/savanna_meeting_point_3", pool::StructurePool::Projection::RIGID), 150},
            {std::make_shared<pool::SinglePoolElement>("village/savanna/town_centers/savanna_meeting_point_4", pool::StructurePool::Projection::RIGID), 150},
            {std::make_shared<pool::SinglePoolElement>("village/savanna/zombie/town_centers/savanna_meeting_point_1", std::vector<std::shared_ptr<processor::StructureProcessor>>{zombieProcessor}, pool::StructurePool::Projection::RIGID), 2},
            {std::make_shared<pool::SinglePoolElement>("village/savanna/zombie/town_centers/savanna_meeting_point_2", std::vector<std::shared_ptr<processor::StructureProcessor>>{zombieProcessor}, pool::StructurePool::Projection::RIGID), 1},
            {std::make_shared<pool::SinglePoolElement>("village/savanna/zombie/town_centers/savanna_meeting_point_3", std::vector<std::shared_ptr<processor::StructureProcessor>>{zombieProcessor}, pool::StructurePool::Projection::RIGID), 3},
            {std::make_shared<pool::SinglePoolElement>("village/savanna/zombie/town_centers/savanna_meeting_point_4", std::vector<std::shared_ptr<processor::StructureProcessor>>{zombieProcessor}, pool::StructurePool::Projection::RIGID), 3}
        },
        pool::StructurePool::Projection::RIGID
    );
    pool::StructurePoolBasedGenerator::REGISTRY.add(townCentersPool);

    // Register streets pool
    auto streetsPool = std::make_shared<pool::StructurePool>(
        std::make_shared<util::Identifier>("village/savanna/streets"),
        std::make_shared<util::Identifier>("village/savanna/terminators"),
        std::vector<std::pair<std::shared_ptr<pool::StructurePoolElement>, int>>{
            {std::make_shared<pool::SinglePoolElement>("village/savanna/streets/corner_01", std::vector<std::shared_ptr<processor::StructureProcessor>>{streetProcessor}, pool::StructurePool::Projection::RIGID), 2},
            {std::make_shared<pool::SinglePoolElement>("village/savanna/streets/corner_03", std::vector<std::shared_ptr<processor::StructureProcessor>>{streetProcessor}, pool::StructurePool::Projection::RIGID), 2},
            {std::make_shared<pool::SinglePoolElement>("village/savanna/streets/straight_02", std::vector<std::shared_ptr<processor::StructureProcessor>>{streetProcessor}, pool::StructurePool::Projection::RIGID), 4},
            {std::make_shared<pool::SinglePoolElement>("village/savanna/streets/straight_04", std::vector<std::shared_ptr<processor::StructureProcessor>>{streetProcessor}, pool::StructurePool::Projection::RIGID), 7},
            {std::make_shared<pool::SinglePoolElement>("village/savanna/streets/straight_05", std::vector<std::shared_ptr<processor::StructureProcessor>>{streetProcessor}, pool::StructurePool::Projection::RIGID), 3},
            {std::make_shared<pool::SinglePoolElement>("village/savanna/streets/straight_06", std::vector<std::shared_ptr<processor::StructureProcessor>>{streetProcessor}, pool::StructurePool::Projection::RIGID), 4},
            {std::make_shared<pool::SinglePoolElement>("village/savanna/streets/straight_08", std::vector<std::shared_ptr<processor::StructureProcessor>>{streetProcessor}, pool::StructurePool::Projection::RIGID), 4},
            {std::make_shared<pool::SinglePoolElement>("village/savanna/streets/straight_09", std::vector<std::shared_ptr<processor::StructureProcessor>>{streetProcessor}, pool::StructurePool::Projection::RIGID), 4},
            {std::make_shared<pool::SinglePoolElement>("village/savanna/streets/straight_10", std::vector<std::shared_ptr<processor::StructureProcessor>>{streetProcessor}, pool::StructurePool::Projection::RIGID), 4},
            {std::make_shared<pool::SinglePoolElement>("village/savanna/streets/straight_11", std::vector<std::shared_ptr<processor::StructureProcessor>>{streetProcessor}, pool::StructurePool::Projection::RIGID), 4},
            {std::make_shared<pool::SinglePoolElement>("village/savanna/streets/crossroad_02", std::vector<std::shared_ptr<processor::StructureProcessor>>{streetProcessor}, pool::StructurePool::Projection::RIGID), 1},
            {std::make_shared<pool::SinglePoolElement>("village/savanna/streets/crossroad_03", std::vector<std::shared_ptr<processor::StructureProcessor>>{streetProcessor}, pool::StructurePool::Projection::RIGID), 2}
        },
        pool::StructurePool::Projection::RIGID
    );
    pool::StructurePoolBasedGenerator::REGISTRY.add(streetsPool);

    // Register houses pool
    auto housesPool = std::make_shared<pool::StructurePool>(
        std::make_shared<util::Identifier>("village/savanna/houses"),
        std::make_shared<util::Identifier>("village/savanna/terminators"),
        std::vector<std::pair<std::shared_ptr<pool::StructurePoolElement>, int>>{
            {std::make_shared<pool::SinglePoolElement>("village/savanna/houses/savanna_small_house_1", pool::StructurePool::Projection::RIGID), 2},
            {std::make_shared<pool::SinglePoolElement>("village/savanna/houses/savanna_small_house_2", pool::StructurePool::Projection::RIGID), 2},
            {std::make_shared<pool::SinglePoolElement>("village/savanna/houses/savanna_small_house_3", pool::StructurePool::Projection::RIGID), 2},
            {std::make_shared<pool::SinglePoolElement>("village/savanna/houses/savanna_small_house_4", pool::StructurePool::Projection::RIGID), 2},
            {std::make_shared<pool::SinglePoolElement>("village/savanna/houses/savanna_small_house_5", pool::StructurePool::Projection::RIGID), 2},
            {std::make_shared<pool::SinglePoolElement>("village/savanna/houses/savanna_small_house_6", pool::StructurePool::Projection::RIGID), 2},
            {std::make_shared<pool::SinglePoolElement>("village/savanna/houses/savanna_small_house_7", pool::StructurePool::Projection::RIGID), 2},
            {std::make_shared<pool::SinglePoolElement>("village/savanna/houses/savanna_small_house_8", pool::StructurePool::Projection::RIGID), 2},
            {std::make_shared<pool::SinglePoolElement>("village/savanna/houses/savanna_medium_house_1", pool::StructurePool::Projection::RIGID), 2},
            {std::make_shared<pool::SinglePoolElement>("village/savanna/houses/savanna_medium_house_2", pool::StructurePool::Projection::RIGID), 2},
            {std::make_shared<pool::SinglePoolElement>("village/savanna/houses/savanna_butchers_shop_1", pool::StructurePool::Projection::RIGID), 2},
            {std::make_shared<pool::SinglePoolElement>("village/savanna/houses/savanna_butchers_shop_2", pool::StructurePool::Projection::RIGID), 2}
        },
        pool::StructurePool::Projection::RIGID
    );
    pool::StructurePoolBasedGenerator::REGISTRY.add(housesPool);

    // Register terminators pool
    auto terminatorsPool = std::make_shared<pool::StructurePool>(
        std::make_shared<util::Identifier>("village/savanna/terminators"),
        std::make_shared<util::Identifier>("empty"),
        std::vector<std::pair<std::shared_ptr<pool::StructurePoolElement>, int>>{
            {std::make_shared<pool::SinglePoolElement>("village/plains/terminators/terminator_01", std::vector<std::shared_ptr<processor::StructureProcessor>>{streetProcessor}, pool::StructurePool::Projection::RIGID), 1},
            {std::make_shared<pool::SinglePoolElement>("village/plains/terminators/terminator_02", std::vector<std::shared_ptr<processor::StructureProcessor>>{streetProcessor}, pool::StructurePool::Projection::RIGID), 1},
            {std::make_shared<pool::SinglePoolElement>("village/plains/terminators/terminator_03", std::vector<std::shared_ptr<processor::StructureProcessor>>{streetProcessor}, pool::StructurePool::Projection::RIGID), 1},
            {std::make_shared<pool::SinglePoolElement>("village/plains/terminators/terminator_04", std::vector<std::shared_ptr<processor::StructureProcessor>>{streetProcessor}, pool::StructurePool::Projection::RIGID), 1},
            {std::make_shared<pool::SinglePoolElement>("village/savanna/terminators/terminator_05", std::vector<std::shared_ptr<processor::StructureProcessor>>{streetProcessor}, pool::StructurePool::Projection::RIGID), 1}
        },
        pool::StructurePool::Projection::TERRAIN_MATCHING
    );
    pool::StructurePoolBasedGenerator::REGISTRY.add(terminatorsPool);
    done.store(true, std::memory_order_release);
}

} // namespace world::structure

