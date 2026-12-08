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


void IntegratedServer::sendMerchantOffers(
    int entityId, const village::VillagerTradeState& state) {
    auto packet = std::make_shared<::network::packet::s2c::play::OpenMerchantS2CPacket>();
    packet->entityId = entityId;
    packet->title = villagerTitle(entityId);
    packet->level = state.level;
    packet->experience = state.experience;
    packet->offers = village::generateOffers(state, entityId);
    // Java VillagerEntity.prepareRecipesFor: HERO_OF_THE_VILLAGE discounts
    // the first buy item by floor((0.3 + 0.0625*amp) * count), at least 1.
    {
        int heroAmp = -1;
        {
            std::lock_guard<std::mutex> lock(playerStateMutex_);
            heroAmp = effect::amplifier(playerEffects_,
                                        effect::Id::HERO_OF_THE_VILLAGE);
        }
        if (heroAmp >= 0) {
            const double discountFrac = 0.3 + 0.0625 * heroAmp;
            for (auto& offer : packet->offers) {
                const int discount = std::max(
                    1, static_cast<int>(std::floor(
                           discountFrac * offer.buy1Count)));
                offer.buy1Count = std::max(1, offer.buy1Count - discount);
            }
        }
    }
    std::lock_guard<std::mutex> sendLock(networkSendMutex_);
    if (networkHandler_) networkHandler_->sendPacket(packet);
}



void IntegratedServer::handleMerchantTrade(int entityId, int offerIndex) {
    if (!networkHandler_) return;
    // Phase 1 (animalsMutex_): validate offer + villager state.
    {
        std::lock_guard<std::mutex> animalsLock(animalsMutex_);
        const auto found = animals_.find(entityId);
        if (found == animals_.end() || !found->second ||
            found->second->isDead()) return;
        const auto* type = found->second->getType();
        if (!type || type->identifier != "minecraft:villager") return;
        auto& state = villagerTradeState(entityId, 0, 0, 0);
        const auto offers = village::generateOffers(state, entityId);
        if (offerIndex < 0 || offerIndex >= static_cast<int>(offers.size()))
            return;
        const auto& offer = offers[offerIndex];
        if (offer.disabled()) return;
        // Item transfer is client-side: the merchant GUI escrows the buy
        // items into its trade slots (synced via SetInventorySlot) and
        // puts the sell stack on the cursor, like Java's
        // TradeOutputSlot/TraderInventory. This packet only carries the
        // completed-trade bookkeeping (uses/XP/level-up below).
        // Phase 3 (animalsMutex_): uses++, trader xp, level-up (Java
        // VillagerEntity.afterUsing -> canLevelUp -> fillRecipes).
        auto& mutableState = villagerTradeState(entityId, 0, 0, 0);
        const int levelBefore = mutableState.level;
        const int specIdx = offer.specIndex;
        if (specIdx >= 1 && specIdx <= static_cast<int>(mutableState.offerUses.size()))
            mutableState.offerUses[specIdx - 1] =
                std::min(offer.maxUses,
                         mutableState.offerUses[specIdx - 1] + 1);
        mutableState.experience += offer.experience;
        while (village::canLevelUp(mutableState.level) &&
               mutableState.experience >=
                   village::upperLevelExperience(mutableState.level)) {
            // Grow the uses table for the new level's specs, preserving
            // counts by ordinal (lower levels' specs come first).
            const auto oldUses = mutableState.offerUses;
            mutableState.level++;
            mutableState.offerUses.assign(
                village::offerUsesSize(mutableState.profession,
                                       mutableState.level), 0);
            const std::size_t keep =
                std::min(oldUses.size(), mutableState.offerUses.size());
            std::copy(oldUses.begin(), oldUses.begin() + keep,
                      mutableState.offerUses.begin());
        }
        sendMerchantOffers(entityId, mutableState);
        // Level-up changes the profession_level badge layer — re-sync skin.
        if (mutableState.level != levelBefore) sendVillagerVariant(entityId);
        // Java MerchantEntity.afterUsing: the player gains 3-6 XP per
        // trade, +5 more when the villager levels up.
        std::mt19937 xpRng(std::random_device{}());
        std::uniform_int_distribution<int> xpRoll(3, 6);
        int playerXp = xpRoll(xpRng);
        if (mutableState.level > levelBefore) playerXp += 5;
        addExperience(static_cast<float>(playerXp));
        // Java MerchantEntity.afterUsing -> VILLAGER_TRADE.trigger with the
        // sold item stack.
        server::advancement::TriggerContext tctx = advancementContext();
        tctx.itemId = offer.sellItem;
        tctx.itemCount = offer.sellCount;
        fireAdvancements("villager_trade", tctx);
    }
}

} // namespace server
