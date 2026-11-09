#include "world/structure/DesertVillageData.h"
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

void DesertVillageData::initialize() {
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
                std::make_shared<rule::RandomBlockMatchRuleTest>(block::Blocks::SMOOTH_SANDSTONE, 0.08f),
                rule::AlwaysTrueRuleTest::INSTANCE,
                block::BlockState(block::Blocks::COBWEB)
            ),
            std::make_shared<processor::StructureProcessorRule>(
                std::make_shared<rule::RandomBlockMatchRuleTest>(block::Blocks::CUT_SANDSTONE, 0.1f),
                rule::AlwaysTrueRuleTest::INSTANCE,
                block::BlockState(block::Blocks::COBWEB)
            ),
            std::make_shared<processor::StructureProcessorRule>(
                std::make_shared<rule::RandomBlockMatchRuleTest>(block::Blocks::TERRACOTTA, 0.08f),
                rule::AlwaysTrueRuleTest::INSTANCE,
                block::BlockState(block::Blocks::COBWEB)
            ),
            std::make_shared<processor::StructureProcessorRule>(
                std::make_shared<rule::RandomBlockMatchRuleTest>(block::Blocks::SMOOTH_SANDSTONE_STAIRS, 0.08f),
                rule::AlwaysTrueRuleTest::INSTANCE,
                block::BlockState(block::Blocks::COBWEB)
            ),
            std::make_shared<processor::StructureProcessorRule>(
                std::make_shared<rule::RandomBlockMatchRuleTest>(block::Blocks::SMOOTH_SANDSTONE_SLAB, 0.08f),
                rule::AlwaysTrueRuleTest::INSTANCE,
                block::BlockState(block::Blocks::COBWEB)
            ),
            std::make_shared<processor::StructureProcessorRule>(
                std::make_shared<rule::RandomBlockMatchRuleTest>(block::Blocks::WHEAT, 0.2f),
                rule::AlwaysTrueRuleTest::INSTANCE,
                block::BlockState(block::Blocks::BEETROOTS)
            ),
            std::make_shared<processor::StructureProcessorRule>(
                std::make_shared<rule::RandomBlockMatchRuleTest>(block::Blocks::WHEAT, 0.1f),
                rule::AlwaysTrueRuleTest::INSTANCE,
                block::BlockState(block::Blocks::MELON_STEM)
            )
        }
    );

    // Crop processor for houses
    auto cropProcessor = std::make_shared<processor::RuleStructureProcessor>(
        std::vector<std::shared_ptr<processor::StructureProcessorRule>>{
            std::make_shared<processor::StructureProcessorRule>(
                std::make_shared<rule::RandomBlockMatchRuleTest>(block::Blocks::WHEAT, 0.2f),
                rule::AlwaysTrueRuleTest::INSTANCE,
                block::BlockState(block::Blocks::BEETROOTS)
            ),
            std::make_shared<processor::StructureProcessorRule>(
                std::make_shared<rule::RandomBlockMatchRuleTest>(block::Blocks::WHEAT, 0.1f),
                rule::AlwaysTrueRuleTest::INSTANCE,
                block::BlockState(block::Blocks::MELON_STEM)
            )
        }
    );

    // Register town centers pool
    auto townCentersPool = std::make_shared<pool::StructurePool>(
        std::make_shared<util::Identifier>("village/desert/town_centers"),
        std::make_shared<util::Identifier>("empty"),
        std::vector<std::pair<std::shared_ptr<pool::StructurePoolElement>, int>>{
            {std::make_shared<pool::SinglePoolElement>("village/desert/town_centers/desert_meeting_point_1", pool::StructurePool::Projection::RIGID), 98},
            {std::make_shared<pool::SinglePoolElement>("village/desert/town_centers/desert_meeting_point_2", pool::StructurePool::Projection::RIGID), 98},
            {std::make_shared<pool::SinglePoolElement>("village/desert/town_centers/desert_meeting_point_3", pool::StructurePool::Projection::RIGID), 49},
            {std::make_shared<pool::SinglePoolElement>("village/desert/zombie/town_centers/desert_meeting_point_1", std::vector<std::shared_ptr<processor::StructureProcessor>>{zombieProcessor}, pool::StructurePool::Projection::RIGID), 2},
            {std::make_shared<pool::SinglePoolElement>("village/desert/zombie/town_centers/desert_meeting_point_2", std::vector<std::shared_ptr<processor::StructureProcessor>>{zombieProcessor}, pool::StructurePool::Projection::RIGID), 2},
            {std::make_shared<pool::SinglePoolElement>("village/desert/zombie/town_centers/desert_meeting_point_3", std::vector<std::shared_ptr<processor::StructureProcessor>>{zombieProcessor}, pool::StructurePool::Projection::RIGID), 1}
        },
        pool::StructurePool::Projection::RIGID
    );
    pool::StructurePoolBasedGenerator::REGISTRY.add(townCentersPool);

    // Register streets pool
    auto streetsPool = std::make_shared<pool::StructurePool>(
        std::make_shared<util::Identifier>("village/desert/streets"),
        std::make_shared<util::Identifier>("village/desert/terminators"),
        std::vector<std::pair<std::shared_ptr<pool::StructurePoolElement>, int>>{
            {std::make_shared<pool::SinglePoolElement>("village/desert/streets/corner_01", pool::StructurePool::Projection::TERRAIN_MATCHING), 3},
            {std::make_shared<pool::SinglePoolElement>("village/desert/streets/corner_02", pool::StructurePool::Projection::TERRAIN_MATCHING), 3},
            {std::make_shared<pool::SinglePoolElement>("village/desert/streets/straight_01", pool::StructurePool::Projection::TERRAIN_MATCHING), 4},
            {std::make_shared<pool::SinglePoolElement>("village/desert/streets/straight_02", pool::StructurePool::Projection::TERRAIN_MATCHING), 4},
            {std::make_shared<pool::SinglePoolElement>("village/desert/streets/straight_03", pool::StructurePool::Projection::TERRAIN_MATCHING), 3},
            {std::make_shared<pool::SinglePoolElement>("village/desert/streets/crossroad_01", pool::StructurePool::Projection::TERRAIN_MATCHING), 3},
            {std::make_shared<pool::SinglePoolElement>("village/desert/streets/crossroad_02", pool::StructurePool::Projection::TERRAIN_MATCHING), 3},
            {std::make_shared<pool::SinglePoolElement>("village/desert/streets/crossroad_03", pool::StructurePool::Projection::TERRAIN_MATCHING), 3},
            {std::make_shared<pool::SinglePoolElement>("village/desert/streets/square_01", pool::StructurePool::Projection::TERRAIN_MATCHING), 3},
            {std::make_shared<pool::SinglePoolElement>("village/desert/streets/square_02", pool::StructurePool::Projection::TERRAIN_MATCHING), 3},
            {std::make_shared<pool::SinglePoolElement>("village/desert/streets/turn_01", pool::StructurePool::Projection::TERRAIN_MATCHING), 3}
        },
        pool::StructurePool::Projection::TERRAIN_MATCHING
    );
    pool::StructurePoolBasedGenerator::REGISTRY.add(streetsPool);

    // Register houses pool
    auto housesPool = std::make_shared<pool::StructurePool>(
        std::make_shared<util::Identifier>("village/desert/houses"),
        std::make_shared<util::Identifier>("village/desert/terminators"),
        std::vector<std::pair<std::shared_ptr<pool::StructurePoolElement>, int>>{
            {std::make_shared<pool::SinglePoolElement>("village/desert/houses/desert_small_house_1", pool::StructurePool::Projection::RIGID), 2},
            {std::make_shared<pool::SinglePoolElement>("village/desert/houses/desert_small_house_2", pool::StructurePool::Projection::RIGID), 2},
            {std::make_shared<pool::SinglePoolElement>("village/desert/houses/desert_small_house_3", pool::StructurePool::Projection::RIGID), 2},
            {std::make_shared<pool::SinglePoolElement>("village/desert/houses/desert_small_house_4", pool::StructurePool::Projection::RIGID), 2},
            {std::make_shared<pool::SinglePoolElement>("village/desert/houses/desert_small_house_5", pool::StructurePool::Projection::RIGID), 2},
            {std::make_shared<pool::SinglePoolElement>("village/desert/houses/desert_small_house_6", pool::StructurePool::Projection::RIGID), 1},
            {std::make_shared<pool::SinglePoolElement>("village/desert/houses/desert_small_house_7", pool::StructurePool::Projection::RIGID), 2},
            {std::make_shared<pool::SinglePoolElement>("village/desert/houses/desert_small_house_8", pool::StructurePool::Projection::RIGID), 2},
            {std::make_shared<pool::SinglePoolElement>("village/desert/houses/desert_medium_house_1", pool::StructurePool::Projection::RIGID), 2},
            {std::make_shared<pool::SinglePoolElement>("village/desert/houses/desert_medium_house_2", pool::StructurePool::Projection::RIGID), 2},
            {std::make_shared<pool::SinglePoolElement>("village/desert/houses/desert_butcher_shop_1", pool::StructurePool::Projection::RIGID), 2}
        },
        pool::StructurePool::Projection::RIGID
    );
    pool::StructurePoolBasedGenerator::REGISTRY.add(housesPool);

    // Register terminators pool
    auto terminatorsPool = std::make_shared<pool::StructurePool>(
        std::make_shared<util::Identifier>("village/desert/terminators"),
        std::make_shared<util::Identifier>("empty"),
        std::vector<std::pair<std::shared_ptr<pool::StructurePoolElement>, int>>{
            {std::make_shared<pool::SinglePoolElement>("village/desert/terminators/terminator_01", pool::StructurePool::Projection::TERRAIN_MATCHING), 1},
            {std::make_shared<pool::SinglePoolElement>("village/desert/terminators/terminator_02", pool::StructurePool::Projection::TERRAIN_MATCHING), 1}
        },
        pool::StructurePool::Projection::TERRAIN_MATCHING
    );
    pool::StructurePoolBasedGenerator::REGISTRY.add(terminatorsPool);
    done.store(true, std::memory_order_release);
}

} // namespace world::structure
