#include "server/IntegratedServer.h"
#include "server/IntegratedServerInternal.h"
#include "server/IntegratedServerInternal.h"
#include "entity/EntityType.h"
#include "util/text/TextPackage.h"
#include "entity/EndCrystalEntity.h"
#include "entity/FireballEntity.h"
#include "enchantment/Enchantment.h"
#include "item/Item.h"
#include "item/FoodItem.h"
#include "item/PotionBrewing.h"
#include "util/Logger.h"
#include "server/command/LocateCommand.h"
#include "server/command/BlockNames.h"
#include "block/BlockClass.h"
#include "network/PacketByteBuf.h"
#include "network/packet/ChunkDataS2CPacket.h"
#include "network/packet/BlockUpdateS2CPacket.h"
#include "network/packet/EntityDamageS2CPacket.h"
#include "network/packet/EntityDespawnS2CPacket.h"
#include "network/packet/ContainerSlotUpdateS2CPacket.h"
#include "network/packet/ContainerPropertyUpdateS2CPacket.h"
#include "network/packet/SpawnEntityS2CPacket.h"
#include "network/packet/TeleportEntityS2CPacket.h"
#include "network/packet/PlayerPositionLookS2CPacket.h"
#include "network/packet/PlayerInteractItemC2SPacket.h"
#include "network/packet/UpdateHealthS2CPacket.h"
#include "network/packet/DroppedItemSpawnS2CPacket.h"
#include "network/packet/DimensionChangeS2CPacket.h"
#include "network/packet/BossBarS2CPacket.h"
#include "network/packet/OpenChestS2CPacket.h"
#include "network/packet/OpenCraftingTableS2CPacket.h"
#include "network/packet/OpenEnchantingTableS2CPacket.h"
#include "network/packet/OpenWrittenBookS2CPacket.h"
#include "network/packet/CooldownUpdateS2CPacket.h"
#include "network/packet/CraftingResultS2CPacket.h"
#include "network/packet/OpenMerchantS2CPacket.h"
#include "network/packet/ExperienceBarUpdateS2CPacket.h"
#include "network/packet/EntityVariantS2CPacket.h"
#include "network/packet/EntityEmoteS2CPacket.h"
#include "network/packet/StatusEffectsS2CPacket.h"
#include "network/packet/EntityStatusS2CPacket.h"
#include "village/PointOfInterest.h"
#include "network/packet/CraftingCursorS2CPacket.h"
#include "network/packet/ExplosionS2CPacket.h"
#include "network/packet/WorldTimeUpdateS2CPacket.h"
#include "world/ChestLoot.h"
#include "world/LootTables.h"
#include "world/RecipeManager.h"
#include "world/structure/StructureBootstrap.h"
#include "world/structure/StructureManager.h"
#include "world/gen/BiomeRegistry.h"
#include "world/structure/VillageGenerator.h"
#include "server/command/GameRule.h"
#include "block/Blocks.h"
#include "util/Random.h"
#include "util/math/BlockPos.h"
#include "world/WorldSaveHandler.h"
#include "inventory/ItemRegistry.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <limits>
#include <random>
#include <chrono>
#include <cstdio>
#include <iostream>
#include <thread>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

using namespace ::network::packet::s2c::play;

namespace server {


void IntegratedServer::dropBlockLoot(std::uint16_t blockState, double x, double y, double z,
                                     const inventory::ItemStack* tool) {
    const auto& def = block::Blocks::fromRawId(blockState);
    if (def.name.empty() || def.name == "minecraft:air") return;
    // Java dropsNothing() blocks (strength(-1) registrations: bedrock,
    // end portal frames, command blocks, ...) never yield loot — the
    // no-table self-drop fallback below must not apply to them.
    if (block::Blocks::getHardness(static_cast<block::BlockId>(blockState)) < 0.0f)
        return;
    std::string shortName = def.name.substr(def.name.find(':') + 1);
    const int silkTouch =
        tool ? enchantment::effectiveLevel(*tool, enchantment::SILK_TOUCH) : 0;
    const int fortune =
        tool ? enchantment::effectiveLevel(*tool, enchantment::FORTUNE) : 0;
    // Java silk_touch loot condition: the block drops itself instead of
    // its processed loot (ore -> ore block, stone -> stone not cobble).
    if (silkTouch > 0) {
        for (const auto& itemDef : inventory::ItemRegistry::all()) {
            if (itemDef.block == def.name) {
                dropItemStack(itemDef.id, 1, x, y, z);
                return;
            }
        }
        // No block item (e.g. torch): fall through to the normal table.
    }
    auto drops = ::world::LootTables::rollForBlock(def.name);
    if (drops.empty() && !::world::LootTables::hasTable("blocks/" + shortName)) {
        // No loot table authored: blocks drop themselves like Java's default
        // loot table ( LootTable.EMPTY is only for special blocks).
        for (const auto& itemDef : inventory::ItemRegistry::all()) {
            if (itemDef.block == def.name) {
                drops.push_back({itemDef.id, 1});
                break;
            }
        }
    }
    static thread_local std::mt19937 rng(std::random_device{}());
    for (auto drop : drops) {
        // Java ApplyBonusLootFunction ore_drops (fortune): multiplier
        // 1 + max(0, rand(level+2)-1) per drop entry.
        if (fortune > 0) {
            const int bonus = static_cast<int>(rng() % (fortune + 2)) - 1;
            drop.count *= std::max(0, bonus) + 1;
        }
        dropItemStack(drop.itemId, drop.count, x, y, z);
    }
}



void IntegratedServer::dropEntityLoot(const std::string& entityName, double x, double y, double z,
                                      int lootingLevel) {
    static thread_local std::mt19937 rng(std::random_device{}());
    for (auto drop : ::world::LootTables::rollForEntity(entityName)) {
        // Java ApplyBonusLootFunction uniform_bonus_count (looting):
        // count += rand(0..level).
        if (lootingLevel > 0)
            drop.count += static_cast<int>(rng() % (lootingLevel + 1));
        dropItemStack(drop.itemId, drop.count, x, y, z);
    }
}

} // namespace server
