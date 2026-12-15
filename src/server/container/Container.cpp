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


void IntegratedServer::handleCloseContainer() {
    {
        std::lock_guard<std::mutex> lock(chestMutex_);
        openChestKey_.reset();
    }
    dropEnchantingContents();
    {
        // Furnace contents stay in the block entity (Java keeps them in
        // the world); only the open-session pointer clears.
        std::lock_guard<std::mutex> lock(furnaceMutex_);
        openFurnaceKey_.reset();
    }
    {
        // Anvil contents are session-only like Java's container.
        std::lock_guard<std::mutex> lock(anvilMutex_);
        openAnvilKey_.reset();
    }
    {
        // Brewing-stand contents stay in the block entity; only the
        // open-session pointer clears.
        std::lock_guard<std::mutex> lock(brewingMutex_);
        openBrewingKey_.reset();
    }
    {
        std::lock_guard<std::mutex> lock(redstoneInvMutex_);
        openHopperKey_.reset();
    }

    // Java CraftingTableContainer.close: grid contents drop into the
    // player inventory (overflow spills as item entities).
    std::array<inventory::ItemStack, 9> leftover;
    {
        std::lock_guard<std::mutex> lock(craftingMutex_);
        if (!craftingOpen_) return;
        craftingOpen_ = false;
        for (int i = 0; i < 9; ++i) {
            leftover[static_cast<std::size_t>(i)] =
                craftingInput_.removeStack(i);
        }
        craftingResult_.setStack(0, inventory::ItemStack{});
    }

    std::vector<inventory::ItemStack> overflow;
    {
        std::lock_guard<std::mutex> lock(inventoryMutex_);
        for (const auto& stack : leftover) {
            if (stack.isEmpty()) continue;
            inventory::ItemStack remaining = stack;
            // Merge into existing partial stacks first.
            for (int i = 0; i < inventory::PlayerInventory::MAIN_SIZE && !remaining.isEmpty(); ++i) {
                auto& slot = playerInventory_.main[i];
                if (!slot.isEmpty() && slot.item == remaining.item &&
                    slot.count < slot.getMaxCount()) {
                    const int moved = std::min(slot.getMaxCount() - slot.count,
                                               remaining.count);
                    slot.count += moved;
                    remaining.count -= moved;
                }
            }
            for (int i = 0; i < inventory::PlayerInventory::MAIN_SIZE && !remaining.isEmpty(); ++i) {
                auto& slot = playerInventory_.main[i];
                if (!slot.isEmpty()) continue;
                const int moved = std::min(remaining.count, slot.getMaxCount());
                slot = inventory::ItemStack(remaining.item, moved, remaining.damage);
                remaining.count -= moved;
            }
            if (!remaining.isEmpty()) overflow.push_back(remaining);
        }
    }
    sendInventorySync();

    double px = playerX_, py = playerY_, pz = playerZ_;
    {
        std::lock_guard<std::mutex> lock(playerStateMutex_);
        px = playerX_; py = playerY_; pz = playerZ_;
    }
    for (const auto& stack : overflow)
        dropItemStack(stack.item, stack.count, px, py + 0.5, pz);
}



void IntegratedServer::handleDropItemStack(const inventory::ItemStack& stack) {
    // Java Container.close / SlotActionType.THROW: the stack becomes an
    // item entity at the player's feet. Binding curse blocks the drop
    // (Java PlayerEntity.dropItem checks hasBindingCurse).
    if (stack.isEmpty()) return;
    if (enchantment::effectiveLevel(stack, enchantment::BINDING_CURSE) > 0)
        return;
    if (networkHandler_ && networkHandler_->gameModeId() == 3) return;
    double px = playerX_, py = playerY_, pz = playerZ_;
    {
        std::lock_guard<std::mutex> lock(playerStateMutex_);
        px = playerX_; py = playerY_; pz = playerZ_;
    }
    dropItemStack(stack.item, stack.count, px, py + 0.5, pz);
}

} // namespace server
