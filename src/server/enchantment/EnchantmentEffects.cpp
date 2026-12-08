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


void IntegratedServer::triggerThorns(int attackerId) {
    // Java ThornsEnchantment.onUserDamaged: needs THORNS on any armor
    // piece; every damaging hit wears a random thorns piece (3 on a
    // reflect proc, else 1). Reflect: p = 0.15*level, damage
    // level>10 ? level-10 : 1+rand(4).
    int thornsLevel = 0;
    {
        std::lock_guard<std::mutex> lock(inventoryMutex_);
        thornsLevel = enchantment::equipmentLevel(
            playerInventory_, enchantment::THORNS);
        if (thornsLevel <= 0) return;
        static thread_local std::mt19937 rng(std::random_device{}());
        const bool proc =
            std::uniform_real_distribution<float>(0.0f, 1.0f)(rng) <
            0.15f * static_cast<float>(thornsLevel);
        // Pick a random armor piece that actually has thorns.
        std::vector<int> candidates;
        for (int i = 0; i < inventory::PlayerInventory::ARMOR_SIZE; ++i) {
            if (enchantment::effectiveLevel(
                    playerInventory_.armor[i], enchantment::THORNS) > 0)
                candidates.push_back(i);
        }
        if (!candidates.empty()) {
            std::uniform_int_distribution<int> pick(
                0, static_cast<int>(candidates.size()) - 1);
            inventory::ItemStack& piece =
                playerInventory_.armor[candidates[pick(rng)]];
            const int wear = proc ? 3 : 1;
            const int maxD = inventory::itemMaxDamage(piece.item);
            if (maxD > 0) {
                piece.damage += wear;
                if (piece.damage >= maxD) piece = inventory::ItemStack();
            }
        }
        // Reflect damage to the attacker (animals_ is locked by caller).
        if (proc && attackerId >= 0) {
            const auto it = animals_.find(attackerId);
            if (it != animals_.end() && it->second && !it->second->isDead()) {
                const int dmg = thornsLevel > 10
                    ? thornsLevel - 10
                    : 1 + static_cast<int>(rng() % 4);
                it->second->damage(static_cast<float>(dmg));
            }
        }
    }
}



void IntegratedServer::applyFrostWalker(double x, double y, double z) {
    // Java FrostWalkerEnchantment.freezeWater: onGround entities freeze
    // water source blocks around their feet into frosted ice, radius
    // min(16, 2+level), melting again after 60-120 ticks. We drop the
    // strict onGround gate (our flag lags while swimming) but keep the
    // "air above" check, which limits freezing to the surface layer.
    if (!serverWorld_) return;
    int level = 0;
    {
        std::lock_guard<std::mutex> lock(inventoryMutex_);
        level = enchantment::equipmentLevel(
            playerInventory_, enchantment::FROST_WALKER);
    }
    if (level <= 0) return;
    const int radius = std::min(16, 2 + level);
    const int feetX = static_cast<int>(std::floor(x));
    const int feetY = static_cast<int>(std::floor(y));
    const int feetZ = static_cast<int>(std::floor(z));
    const std::uint16_t waterId = static_cast<std::uint16_t>(
        block::Blocks::fromName("minecraft:water").id);
    const std::uint16_t frostId = static_cast<std::uint16_t>(
        block::Blocks::stateId("minecraft:frosted_ice",
                               {{"age", "0"}}));
    if (waterId == 0 || frostId == 0) return;
    static thread_local std::mt19937 rng(std::random_device{}());
    for (int dx = -radius; dx <= radius; ++dx) {
        for (int dz = -radius; dz <= radius; ++dz) {
            if (dx * dx + dz * dz > radius * radius) continue;
            for (int cy = feetY - 1; cy <= feetY; ++cy) {
                const int cx = feetX + dx;
                const int cz = feetZ + dz;
                if (serverWorld_->getBlock(cx, cy, cz) != waterId) continue;
                // Only exposed surface water: the cell above must be air.
                if (serverWorld_->getBlock(cx, cy + 1, cz) != 0) continue;
                if (!serverWorld_->setBlock(cx, cy, cz, frostId)) continue;
                sendBlockUpdate(cx, cy, cz, frostId, playerDimension_);
                serverWorld_->scheduleBlockTick(
                    cx, cy, cz, 60 + static_cast<int>(rng() % 61));
            }
        }
    }
}

} // namespace server
