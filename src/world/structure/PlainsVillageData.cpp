#include "world/structure/PlainsVillageData.h"
#include "world/structure/pool/StructurePoolBasedGenerator.h"
#include "world/structure/pool/StructurePool.h"
#include "world/structure/pool/SinglePoolElement.h"
#include "world/structure/processor/RuleStructureProcessor.h"
#include "world/structure/processor/StructureProcessorRule.h"
#include "world/structure/rule/RandomBlockMatchRuleTest.h"
#include "world/structure/rule/BlockMatchRuleTest.h"
#include "world/structure/rule/BlockStateMatchRuleTest.h"
#include "world/structure/rule/TagMatchRuleTest.h"
#include "world/structure/rule/AlwaysTrueRuleTest.h"
#include "block/Blocks.h"
#include "block/BlockState.h"

#include <atomic>
#include <mutex>

namespace world::structure {

void PlainsVillageData::initialize() {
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
                std::make_shared<rule::RandomBlockMatchRuleTest>(block::Blocks::COBBLESTONE, 0.8f),
                rule::AlwaysTrueRuleTest::INSTANCE,
                block::BlockState(block::Blocks::MOSSY_COBBLESTONE)
            ),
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
                std::make_shared<rule::RandomBlockMatchRuleTest>(block::Blocks::COBBLESTONE, 0.07f),
                rule::AlwaysTrueRuleTest::INSTANCE,
                block::BlockState(block::Blocks::COBWEB)
            ),
            std::make_shared<processor::StructureProcessorRule>(
                std::make_shared<rule::RandomBlockMatchRuleTest>(block::Blocks::MOSSY_COBBLESTONE, 0.07f),
                rule::AlwaysTrueRuleTest::INSTANCE,
                block::BlockState(block::Blocks::COBWEB)
            ),
            std::make_shared<processor::StructureProcessorRule>(
                std::make_shared<rule::RandomBlockMatchRuleTest>(block::Blocks::WHITE_TERRACOTTA, 0.07f),
                rule::AlwaysTrueRuleTest::INSTANCE,
                block::BlockState(block::Blocks::COBWEB)
            ),
            std::make_shared<processor::StructureProcessorRule>(
                std::make_shared<rule::RandomBlockMatchRuleTest>(block::Blocks::OAK_LOG, 0.05f),
                rule::AlwaysTrueRuleTest::INSTANCE,
                block::BlockState(block::Blocks::COBWEB)
            ),
            std::make_shared<processor::StructureProcessorRule>(
                std::make_shared<rule::RandomBlockMatchRuleTest>(block::Blocks::OAK_PLANKS, 0.1f),
                rule::AlwaysTrueRuleTest::INSTANCE,
                block::BlockState(block::Blocks::COBWEB)
            ),
            std::make_shared<processor::StructureProcessorRule>(
                std::make_shared<rule::RandomBlockMatchRuleTest>(block::Blocks::OAK_STAIRS, 0.1f),
                rule::AlwaysTrueRuleTest::INSTANCE,
                block::BlockState(block::Blocks::COBWEB)
            ),
            std::make_shared<processor::StructureProcessorRule>(
                std::make_shared<rule::RandomBlockMatchRuleTest>(block::Blocks::STRIPPED_OAK_LOG, 0.02f),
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

    // Mossy processor for town centers
    auto mossyProcessor = std::make_shared<processor::RuleStructureProcessor>(
        std::vector<std::shared_ptr<processor::StructureProcessorRule>>{
            std::make_shared<processor::StructureProcessorRule>(
                std::make_shared<rule::RandomBlockMatchRuleTest>(block::Blocks::COBBLESTONE, 0.1f),
                rule::AlwaysTrueRuleTest::INSTANCE,
                block::BlockState(block::Blocks::MOSSY_COBBLESTONE)
            )
        }
    );

    // Street processor - handles grass path over water
    auto streetProcessor = std::make_shared<processor::RuleStructureProcessor>(
        std::vector<std::shared_ptr<processor::StructureProcessorRule>>{
            std::make_shared<processor::StructureProcessorRule>(
                std::make_shared<rule::BlockMatchRuleTest>(block::Blocks::GRASS_PATH),
                std::make_shared<rule::BlockMatchRuleTest>(block::Blocks::WATER),
                block::BlockState(block::Blocks::OAK_PLANKS)
            ),
            std::make_shared<processor::StructureProcessorRule>(
                std::make_shared<rule::RandomBlockMatchRuleTest>(block::Blocks::GRASS_PATH, 0.1f),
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

    // Crop processor - converts wheat to other crops
    auto cropProcessor = std::make_shared<processor::RuleStructureProcessor>(
        std::vector<std::shared_ptr<processor::StructureProcessorRule>>{
            std::make_shared<processor::StructureProcessorRule>(
                std::make_shared<rule::RandomBlockMatchRuleTest>(block::Blocks::WHEAT, 0.3f),
                rule::AlwaysTrueRuleTest::INSTANCE,
                block::BlockState(block::Blocks::CARROTS)
            ),
            std::make_shared<processor::StructureProcessorRule>(
                std::make_shared<rule::RandomBlockMatchRuleTest>(block::Blocks::WHEAT, 0.2f),
                rule::AlwaysTrueRuleTest::INSTANCE,
                block::BlockState(block::Blocks::POTATOES)
            ),
            std::make_shared<processor::StructureProcessorRule>(
                std::make_shared<rule::RandomBlockMatchRuleTest>(block::Blocks::WHEAT, 0.1f),
                rule::AlwaysTrueRuleTest::INSTANCE,
                block::BlockState(block::Blocks::BEETROOTS)
            )
        }
    );

    // Register town centers pool
    auto townCentersPool = std::make_shared<pool::StructurePool>(
        std::make_shared<util::Identifier>("village/plains/town_centers"),
        std::make_shared<util::Identifier>("empty"),
        std::vector<std::pair<std::shared_ptr<pool::StructurePoolElement>, int>>{
            {std::make_shared<pool::SinglePoolElement>("village/plains/town_centers/plains_fountain_01", std::vector<std::shared_ptr<processor::StructureProcessor>>{mossyProcessor}, pool::StructurePool::Projection::RIGID), 50},
            {std::make_shared<pool::SinglePoolElement>("village/plains/town_centers/plains_meeting_point_1", std::vector<std::shared_ptr<processor::StructureProcessor>>{mossyProcessor}, pool::StructurePool::Projection::RIGID), 50},
            {std::make_shared<pool::SinglePoolElement>("village/plains/town_centers/plains_meeting_point_2", pool::StructurePool::Projection::RIGID), 50},
            {std::make_shared<pool::SinglePoolElement>("village/plains/town_centers/plains_meeting_point_3", std::vector<std::shared_ptr<processor::StructureProcessor>>{mossyProcessor}, pool::StructurePool::Projection::RIGID), 50},
            {std::make_shared<pool::SinglePoolElement>("village/plains/zombie/town_centers/plains_fountain_01", std::vector<std::shared_ptr<processor::StructureProcessor>>{zombieProcessor}, pool::StructurePool::Projection::RIGID), 1},
            {std::make_shared<pool::SinglePoolElement>("village/plains/zombie/town_centers/plains_meeting_point_1", std::vector<std::shared_ptr<processor::StructureProcessor>>{zombieProcessor}, pool::StructurePool::Projection::RIGID), 1},
            {std::make_shared<pool::SinglePoolElement>("village/plains/zombie/town_centers/plains_meeting_point_2", std::vector<std::shared_ptr<processor::StructureProcessor>>{zombieProcessor}, pool::StructurePool::Projection::RIGID), 1},
            {std::make_shared<pool::SinglePoolElement>("village/plains/zombie/town_centers/plains_meeting_point_3", std::vector<std::shared_ptr<processor::StructureProcessor>>{zombieProcessor}, pool::StructurePool::Projection::RIGID), 1}
        },
        pool::StructurePool::Projection::RIGID
    );
    pool::StructurePoolBasedGenerator::REGISTRY.add(townCentersPool);

    // Register streets pool
    auto streetsPool = std::make_shared<pool::StructurePool>(
        std::make_shared<util::Identifier>("village/plains/streets"),
        std::make_shared<util::Identifier>("village/plains/terminators"),
        std::vector<std::pair<std::shared_ptr<pool::StructurePoolElement>, int>>{
            {std::make_shared<pool::SinglePoolElement>("village/plains/streets/corner_01", std::vector<std::shared_ptr<processor::StructureProcessor>>{streetProcessor}, pool::StructurePool::Projection::RIGID), 2},
            {std::make_shared<pool::SinglePoolElement>("village/plains/streets/corner_02", std::vector<std::shared_ptr<processor::StructureProcessor>>{streetProcessor}, pool::StructurePool::Projection::RIGID), 2},
            {std::make_shared<pool::SinglePoolElement>("village/plains/streets/corner_03", std::vector<std::shared_ptr<processor::StructureProcessor>>{streetProcessor}, pool::StructurePool::Projection::RIGID), 2},
            {std::make_shared<pool::SinglePoolElement>("village/plains/streets/straight_01", std::vector<std::shared_ptr<processor::StructureProcessor>>{streetProcessor}, pool::StructurePool::Projection::RIGID), 4},
            {std::make_shared<pool::SinglePoolElement>("village/plains/streets/straight_02", std::vector<std::shared_ptr<processor::StructureProcessor>>{streetProcessor}, pool::StructurePool::Projection::RIGID), 4},
            {std::make_shared<pool::SinglePoolElement>("village/plains/streets/straight_03", std::vector<std::shared_ptr<processor::StructureProcessor>>{streetProcessor}, pool::StructurePool::Projection::RIGID), 7},
            {std::make_shared<pool::SinglePoolElement>("village/plains/streets/straight_04", std::vector<std::shared_ptr<processor::StructureProcessor>>{streetProcessor}, pool::StructurePool::Projection::RIGID), 7},
            {std::make_shared<pool::SinglePoolElement>("village/plains/streets/straight_05", std::vector<std::shared_ptr<processor::StructureProcessor>>{streetProcessor}, pool::StructurePool::Projection::RIGID), 3},
            {std::make_shared<pool::SinglePoolElement>("village/plains/streets/straight_06", std::vector<std::shared_ptr<processor::StructureProcessor>>{streetProcessor}, pool::StructurePool::Projection::RIGID), 4},
            {std::make_shared<pool::SinglePoolElement>("village/plains/streets/crossroad_01", std::vector<std::shared_ptr<processor::StructureProcessor>>{streetProcessor}, pool::StructurePool::Projection::RIGID), 2},
            {std::make_shared<pool::SinglePoolElement>("village/plains/streets/crossroad_02", std::vector<std::shared_ptr<processor::StructureProcessor>>{streetProcessor}, pool::StructurePool::Projection::RIGID), 1},
            {std::make_shared<pool::SinglePoolElement>("village/plains/streets/crossroad_03", std::vector<std::shared_ptr<processor::StructureProcessor>>{streetProcessor}, pool::StructurePool::Projection::RIGID), 2},
            {std::make_shared<pool::SinglePoolElement>("village/plains/streets/crossroad_04", std::vector<std::shared_ptr<processor::StructureProcessor>>{streetProcessor}, pool::StructurePool::Projection::RIGID), 2}
        },
        pool::StructurePool::Projection::RIGID
    );
    pool::StructurePoolBasedGenerator::REGISTRY.add(streetsPool);

    // Register houses pool
    auto housesPool = std::make_shared<pool::StructurePool>(
        std::make_shared<util::Identifier>("village/plains/houses"),
        std::make_shared<util::Identifier>("village/plains/terminators"),
        std::vector<std::pair<std::shared_ptr<pool::StructurePoolElement>, int>>{
            {std::make_shared<pool::SinglePoolElement>("village/plains/houses/plains_small_house_1", std::vector<std::shared_ptr<processor::StructureProcessor>>{mossyProcessor}, pool::StructurePool::Projection::RIGID), 2},
            {std::make_shared<pool::SinglePoolElement>("village/plains/houses/plains_small_house_2", std::vector<std::shared_ptr<processor::StructureProcessor>>{mossyProcessor}, pool::StructurePool::Projection::RIGID), 2},
            {std::make_shared<pool::SinglePoolElement>("village/plains/houses/plains_small_house_3", std::vector<std::shared_ptr<processor::StructureProcessor>>{mossyProcessor}, pool::StructurePool::Projection::RIGID), 2},
            {std::make_shared<pool::SinglePoolElement>("village/plains/houses/plains_small_house_4", std::vector<std::shared_ptr<processor::StructureProcessor>>{mossyProcessor}, pool::StructurePool::Projection::RIGID), 2},
            {std::make_shared<pool::SinglePoolElement>("village/plains/houses/plains_small_house_5", std::vector<std::shared_ptr<processor::StructureProcessor>>{mossyProcessor}, pool::StructurePool::Projection::RIGID), 2},
            {std::make_shared<pool::SinglePoolElement>("village/plains/houses/plains_small_house_6", std::vector<std::shared_ptr<processor::StructureProcessor>>{mossyProcessor}, pool::StructurePool::Projection::RIGID), 1},
            {std::make_shared<pool::SinglePoolElement>("village/plains/houses/plains_small_house_7", std::vector<std::shared_ptr<processor::StructureProcessor>>{mossyProcessor}, pool::StructurePool::Projection::RIGID), 2},
            {std::make_shared<pool::SinglePoolElement>("village/plains/houses/plains_small_house_8", std::vector<std::shared_ptr<processor::StructureProcessor>>{mossyProcessor}, pool::StructurePool::Projection::RIGID), 3},
            {std::make_shared<pool::SinglePoolElement>("village/plains/houses/plains_medium_house_1", std::vector<std::shared_ptr<processor::StructureProcessor>>{mossyProcessor}, pool::StructurePool::Projection::RIGID), 2},
            {std::make_shared<pool::SinglePoolElement>("village/plains/houses/plains_medium_house_2", std::vector<std::shared_ptr<processor::StructureProcessor>>{mossyProcessor}, pool::StructurePool::Projection::RIGID), 2},
            {std::make_shared<pool::SinglePoolElement>("village/plains/houses/plains_big_house_1", std::vector<std::shared_ptr<processor::StructureProcessor>>{mossyProcessor}, pool::StructurePool::Projection::RIGID), 2},
            {std::make_shared<pool::SinglePoolElement>("village/plains/houses/plains_butcher_shop_1", std::vector<std::shared_ptr<processor::StructureProcessor>>{mossyProcessor}, pool::StructurePool::Projection::RIGID), 2}
        },
        pool::StructurePool::Projection::RIGID
    );
    pool::StructurePoolBasedGenerator::REGISTRY.add(housesPool);

    // Register terminators pool
    auto terminatorsPool = std::make_shared<pool::StructurePool>(
        std::make_shared<util::Identifier>("village/plains/terminators"),
        std::make_shared<util::Identifier>("empty"),
        std::vector<std::pair<std::shared_ptr<pool::StructurePoolElement>, int>>{
            {std::make_shared<pool::SinglePoolElement>("village/plains/terminators/terminator_01", std::vector<std::shared_ptr<processor::StructureProcessor>>{streetProcessor}, pool::StructurePool::Projection::RIGID), 1},
            {std::make_shared<pool::SinglePoolElement>("village/plains/terminators/terminator_02", std::vector<std::shared_ptr<processor::StructureProcessor>>{streetProcessor}, pool::StructurePool::Projection::RIGID), 1},
            {std::make_shared<pool::SinglePoolElement>("village/plains/terminators/terminator_03", std::vector<std::shared_ptr<processor::StructureProcessor>>{streetProcessor}, pool::StructurePool::Projection::RIGID), 1},
            {std::make_shared<pool::SinglePoolElement>("village/plains/terminators/terminator_04", std::vector<std::shared_ptr<processor::StructureProcessor>>{streetProcessor}, pool::StructurePool::Projection::RIGID), 1}
        },
        pool::StructurePool::Projection::TERRAIN_MATCHING
    );
    pool::StructurePoolBasedGenerator::REGISTRY.add(terminatorsPool);
    done.store(true, std::memory_order_release);
}

} // namespace world::structure

