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


void IntegratedServer::openBrewing(::world::Dimension dimension, int x,
                                   int y, int z) {
    const int dimInt = static_cast<int>(dimension);
    const auto key = std::make_tuple(dimInt, x, y, z);
    std::array<inventory::ItemStack, 5> snapshot;
    {
        std::lock_guard<std::mutex> lock(brewingMutex_);
        BrewingStandData& data = brewingStands_[key];
        snapshot = data.items;
        data.syncedItems = data.items;
        data.syncedBrewTime = data.brewTime;
        data.syncedFuel = data.fuel;
        data.syncedValid = true;
        openBrewingKey_ = key;
    }
    // One container at a time (Java closes the previous screen).
    {
        std::lock_guard<std::mutex> lock(chestMutex_);
        openChestKey_.reset();
    }
    {
        std::lock_guard<std::mutex> lock(furnaceMutex_);
        openFurnaceKey_.reset();
    }
    {
        std::lock_guard<std::mutex> lock(anvilMutex_);
        openAnvilKey_.reset();
    }
    {
        std::lock_guard<std::mutex> lock(redstoneInvMutex_);
        openHopperKey_.reset();
    }

    auto packet = std::make_shared<OpenChestS2CPacket>();
    packet->blockX = x;
    packet->blockY = y;
    packet->blockZ = z;
    packet->syncId = 1;
    packet->containerSlots = 5;
    packet->containerType = 10; // Registry.CONTAINER "brewing_stand"
    packet->title = "Brewing Stand";
    packet->items.assign(snapshot.begin(), snapshot.end());
    {
        std::lock_guard<std::mutex> lock(networkSendMutex_);
        if (networkHandler_) networkHandler_->sendPacket(packet);
    }
}



void IntegratedServer::savePersistedBrewing() {
    std::shared_ptr<::world::WorldSaveHandler> handler;
    {
        std::lock_guard<std::mutex> lock(autosaveMutex_);
        handler = saveHandler_;
    }
    if (!handler) return;
    for (const auto dimension : {
            ::world::Dimension::Overworld, ::world::Dimension::Nether,
            ::world::Dimension::End}) {
        std::vector<::world::SavedBrewingStand> stands;
        {
            std::lock_guard<std::mutex> lock(brewingMutex_);
            for (const auto& [key, data] : brewingStands_) {
                if (std::get<0>(key) != static_cast<int>(dimension)) continue;
                ::world::SavedBrewingStand saved;
                saved.x = std::get<1>(key);
                saved.y = std::get<2>(key);
                saved.z = std::get<3>(key);
                saved.brewTime = data.brewTime;
                saved.fuel = data.fuel;
                for (std::size_t i = 0; i < data.items.size(); ++i) {
                    const auto& s = data.items[i];
                    if (s.isEmpty()) continue;
                    ::world::SavedChestItem savedItem;
                    savedItem.slot = static_cast<int>(i);
                    savedItem.item = s.item;
                    savedItem.count = s.count;
                    savedItem.damage = s.damage;
                    savedItem.customName = s.customName;
                    savedItem.enchants = enchantment::encodeEnchants(s);
                    savedItem.bookPages =
                        inventory::encodeBookPages(s.bookPages);
                    savedItem.bookTitle = s.bookTitle;
                    savedItem.bookAuthor = s.bookAuthor;
                    savedItem.bookGeneration = s.bookGeneration;
                    savedItem.potionType = s.potionType;
                    savedItem.customPotionColor = s.customPotionColor;
                    savedItem.customPotionEffects =
                        inventory::encodeCustomPotionEffects(
                            s.customPotionEffects);
                    savedItem.fireworkFlight = s.fireworkFlight;
                    savedItem.fireworkExplosions =
                        inventory::encodeFireworkExplosions(s.fireworkExplosions);
                    saved.items.push_back(std::move(savedItem));
                }
                stands.push_back(std::move(saved));
            }
        }
        handler->saveBrewingStands(dimension, stands);
    }
}



void IntegratedServer::loadPersistedBrewing() {
    std::shared_ptr<::world::WorldSaveHandler> handler;
    {
        std::lock_guard<std::mutex> lock(autosaveMutex_);
        handler = saveHandler_;
    }
    if (!handler) return;
    for (const auto dimension : {
            ::world::Dimension::Overworld, ::world::Dimension::Nether,
            ::world::Dimension::End}) {
        for (const ::world::SavedBrewingStand& saved :
                handler->loadBrewingStands(dimension)) {
            std::lock_guard<std::mutex> lock(brewingMutex_);
            auto& data = brewingStands_[std::make_tuple(
                static_cast<int>(dimension), saved.x, saved.y, saved.z)];
            data.brewTime = saved.brewTime;
            data.fuel = saved.fuel;
            data.items.fill(inventory::ItemStack{});
            data.syncedItems.fill(inventory::ItemStack{});
            data.syncedBrewTime = -1;
            data.syncedFuel = -1;
            data.syncedValid = false;
            for (const auto& item : saved.items) {
                if (item.slot < 0 || item.slot >= 5) continue;
                inventory::ItemStack stack(item.item, item.count, item.damage);
                stack.customName = item.customName;
                enchantment::decodeEnchants(stack, item.enchants);
                stack.bookPages = inventory::decodeBookPages(item.bookPages);
                stack.bookTitle = item.bookTitle;
                stack.bookAuthor = item.bookAuthor;
                stack.bookGeneration = item.bookGeneration;
                stack.potionType = item.potionType;
                stack.customPotionColor = item.customPotionColor;
                stack.customPotionEffects =
                    inventory::decodeCustomPotionEffects(item.customPotionEffects);
                stack.fireworkFlight = item.fireworkFlight;
                stack.fireworkExplosions =
                    inventory::decodeFireworkExplosions(item.fireworkExplosions);
                data.items[static_cast<std::size_t>(item.slot)] = stack;
            }
        }
    }
}

} // namespace server
