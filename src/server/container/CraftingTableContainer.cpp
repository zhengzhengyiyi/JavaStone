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


// ---- Crafting-table container ------------------------------------------

void IntegratedServer::openCrafting(int x, int y, int z) {
    inventory::ItemStack result;
    {
        std::lock_guard<std::mutex> lock(craftingMutex_);
        craftingOpen_ = true;
        craftingX_ = x; craftingY_ = y; craftingZ_ = z;
        craftingGrid_.fill(inventory::ItemStack{});
        craftingResult_ = ::world::RecipeManager::matchCrafting(craftingGrid_).result;
        result = craftingResult_;
    }

    auto packet = std::make_shared<OpenCraftingTableS2CPacket>();
    packet->blockX = x;
    packet->blockY = y;
    packet->blockZ = z;
    {
        std::lock_guard<std::mutex> lock(craftingMutex_);
        packet->grid = craftingGrid_;
    }
    packet->result = result;
    {
        std::lock_guard<std::mutex> lock(networkSendMutex_);
        if (networkHandler_) networkHandler_->sendPacket(packet);
    }
}



void IntegratedServer::handleSetCraftingSlot(int slot,
                                             const inventory::ItemStack& stack) {
    inventory::ItemStack result;
    inventory::ItemStack previous;
    {
        std::lock_guard<std::mutex> lock(craftingMutex_);
        // Slots 9-12 are the player inventory's 2x2 crafting grid — always
        // live (no open-screen gate, like Java's PlayerContainer).
        if (slot >= 9 && slot <= 12) {
            playerCraftGrid_[static_cast<std::size_t>(slot - 9)] = stack;
            const ::world::CraftingMatch match =
                ::world::RecipeManager::matchCrafting2x2(playerCraftGrid_);
            previous = playerCraftResult_;
            playerCraftResult_ = match.result;
            result = playerCraftResult_;
        } else {
            if (!craftingOpen_ || slot < 0 || slot >= 9) return;
            craftingGrid_[static_cast<std::size_t>(slot)] = stack;
            const ::world::CraftingMatch match =
                ::world::RecipeManager::matchCrafting(craftingGrid_);
            previous = craftingResult_;
            craftingResult_ = match.result;
            result = craftingResult_;
        }
    }

    // Slot spam (e.g. holding right-click) rewrites the same grid states —
    // only push a result update when it actually changed.
    if (result.item == previous.item && result.count == previous.count &&
        result.damage == previous.damage)
        return;

    auto packet = std::make_shared<CraftingResultS2CPacket>();
    packet->result = result;
    {
        std::lock_guard<std::mutex> lock(networkSendMutex_);
        if (networkHandler_) networkHandler_->sendPacket(packet);
    }
}



void IntegratedServer::handleCraftResult(const inventory::ItemStack& carried,
                                         const std::string& recipeId) {
    inventory::ItemStack result;
    inventory::ItemStack crafted;
    std::string craftedRecipeId;
    bool tableOpen;
    {
        std::lock_guard<std::mutex> lock(craftingMutex_);
        tableOpen = craftingOpen_;
        if (tableOpen) {
            const ::world::CraftingMatch match =
                ::world::RecipeManager::matchCrafting(craftingGrid_);
            if (!match.valid) {
                result = craftingResult_;
            } else {
                // The item this craft produced — captured before
                // craftingResult_ is recomputed from the remaining grid
                // (which may be empty or yield a different recipe).
                crafted = match.result;
                craftedRecipeId = match.recipeId;
                // Consume one item from each grid slot the recipe uses,
                // then recompute the result for the remaining
                // ingredients.
                for (int i = 0; i < 9; ++i) {
                    if (!match.consume[i]) continue;
                    auto& grid = craftingGrid_[i];
                    const int remaining = grid.count - match.consume[i];
                    if (remaining > 0) grid.count = remaining;
                    else grid = inventory::ItemStack{};
                }
                craftingResult_ =
                    ::world::RecipeManager::matchCrafting(craftingGrid_).result;
                result = craftingResult_;
            }
        } else {
            // Private-protocol 2x2 craft: the client predicted the whole
            // craft and reports the recipe id (Java unlocks the recipe in
            // CraftingResultSlot.onTake -> unlockLastRecipe).
            craftedRecipeId = recipeId;
        }
    }
    // Java: taking a craft result unlocks its recipe -> RECIPE_UNLOCKED.
    if (!craftedRecipeId.empty())
        triggerAdvancementRecipeUnlocked(craftedRecipeId);
    if (!tableOpen) return;

    // The carried stack is client-predicted; only sanity-check it lines up
    // with the item that was just crafted before echoing it back. The
    // cursor may already hold the same item (merge), so the carried item's
    // id must equal the crafted item's id — NOT the recomputed result,
    // which is empty once the recipe is fully consumed.
    inventory::ItemStack echoed = carried;
    if (!carried.isEmpty() && !crafted.isEmpty() &&
        carried.item != crafted.item) {
        echoed = inventory::ItemStack{};
    }
    if (echoed.count > echoed.getMaxCount()) echoed.count = echoed.getMaxCount();

    {
        std::lock_guard<std::mutex> sendLock(networkSendMutex_);
        if (networkHandler_) {
            auto resultPacket = std::make_shared<CraftingResultS2CPacket>();
            resultPacket->result = result;
            networkHandler_->sendPacket(resultPacket);
            auto cursorPacket = std::make_shared<CraftingCursorS2CPacket>();
            cursorPacket->carried = echoed;
            networkHandler_->sendPacket(cursorPacket);
        }
    }
}

} // namespace server
