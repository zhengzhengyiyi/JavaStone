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

// ---- Chest containers -------------------------------------------------

void IntegratedServer::openChest(::world::Dimension dimension, int x, int y,
                                 int z) {
    const int dimInt = static_cast<int>(dimension);
    const auto key = std::make_tuple(dimInt, x, y, z);
    std::array<inventory::ItemStack, 27> snapshot;
    {
        std::lock_guard<std::mutex> lock(chestMutex_);
        ChestData& data = chests_[key];
        if (data.lootTable.empty()) {
            // Java LootTable + LootTableSeed recorded at worldgen.
            const auto entry = ::world::ChestLoot::lookup(dimInt, x, y, z);
            data.lootTable = entry.table;
            data.lootSeed = entry.seed;
        }
        // Java ChestBlockEntity.unpackLoot -> LootTable.supplyInventory:
        // roll once on first open, scatter each drop into a RANDOM free
        // slot (getFreeSlots collects empties, Collections.shuffle, then
        // setInvStack pops from the tail) — stacks are never merged and
        // never packed from slot 0 upward. The loot seed makes both the
        // table roll and the slot shuffle deterministic per world.
        if (!data.lootTable.empty() && !data.lootRolled) {
            data.lootRolled = true;
            std::vector<int> freeSlots;
            for (int i = 0; i < static_cast<int>(data.items.size()); ++i)
                if (data.items[static_cast<std::size_t>(i)].isEmpty())
                    freeSlots.push_back(i);
            std::shuffle(freeSlots.begin(), freeSlots.end(),
                         std::mt19937{
                             static_cast<std::uint32_t>(
                                 data.lootSeed ^ (data.lootSeed >> 32))});
            for (const ::world::LootDrop& drop :
                 ::world::LootTables::rollSeeded(data.lootTable,
                                                 data.lootSeed)) {
                if (drop.itemId <= 0 || drop.count <= 0) continue;
                if (freeSlots.empty()) {
                    // Java: "Tried to over-fill a container" — leftover
                    // stacks are dropped, not merged.
                    break;
                }
                auto& slot =
                    data.items[static_cast<std::size_t>(freeSlots.back())];
                freeSlots.pop_back();
                slot.item = drop.itemId;
                slot.count = std::min(
                    drop.count,
                    inventory::itemMaxStackCount(drop.itemId));
            }
        }
        snapshot = data.items;
        openChestKey_ = key;
    }
    {
        std::lock_guard<std::mutex> lock(redstoneInvMutex_);
        openHopperKey_.reset();
    }

    auto packet = std::make_shared<OpenChestS2CPacket>();
    packet->blockX = x;
    packet->blockY = y;
    packet->blockZ = z;
    packet->items.assign(snapshot.begin(), snapshot.end());
    {
        std::lock_guard<std::mutex> lock(networkSendMutex_);
        if (networkHandler_) networkHandler_->sendPacket(packet);
    }
}



void IntegratedServer::handleSetChestSlot(int slot,
                                          const inventory::ItemStack& stack) {
    // Anvil open: slots 0/1 are the inputs (writable), slot 2 is the
    // computed result — take-only like Java's AnvilResultSlot. An
    // empty/reduced write on slot 2 consumes the inputs once
    // (AnvilContainer.onTakeItem).
    {
        std::lock_guard<std::mutex> lock(anvilMutex_);
        if (openAnvilKey_) {
            auto it = anvils_.find(*openAnvilKey_);
            if (it == anvils_.end()) return;
            AnvilData& data = it->second;
            if (slot < 0 || slot > 2) return;
            if (slot == 2) {
                if (data.result.isEmpty()) {
                    if (!stack.isEmpty()) return; // can't place into result
                    return;
                }
                const bool take = stack.isEmpty() ||
                    (stack.item == data.result.item &&
                     stack.count < data.result.count);
                if (!take) return;
                // Java AnvilResultSlot.canTakeStack: taking requires
                // experienceLevel >= levelCost (creative exempt).
                const bool creative = networkHandler_ &&
                    networkHandler_->gameModeId() == 1;
                if (data.levelCost > 0 && !creative) {
                    int playerLevel = 0;
                    {
                        std::lock_guard<std::mutex> playerLock(playerStateMutex_);
                        playerLevel = experienceLevel_;
                    }
                    if (playerLevel < data.levelCost) return;
                }
                const int xpCost = data.levelCost;
                // Java onTakeItem: consume rightConsumed items from the
                // right input (whole stack for same-item repair), clear
                // the left input entirely, reset cost.
                if (data.rightConsumed > 0) {
                    auto& right = data.inputs[1];
                    if (right.count > data.rightConsumed)
                        right.count -= data.rightConsumed;
                    else
                        right = inventory::ItemStack{};
                }
                data.inputs[0] = inventory::ItemStack{};
                data.result = inventory::ItemStack{};
                data.levelCost = 0;
                data.rightConsumed = 0;
                updateAnvilResult(data);
                syncAnvil(*openAnvilKey_);
                // Java onTakeItem -> player.addExperienceLevels(-cost).
                if (xpCost > 0 && !creative) {
                    {
                        std::lock_guard<std::mutex> playerLock(playerStateMutex_);
                        experienceLevel_ = std::max(0, experienceLevel_ - xpCost);
                    }
                    sendExperienceUpdate();
                }
                return;
            }
            data.inputs[static_cast<std::size_t>(slot)] = stack;
            updateAnvilResult(data);
            syncAnvil(*openAnvilKey_);
            return;
        }
    }
    // Brewing stand open: slots 0-4 are ingredient/potions/fuel — all
    // writable like Java's BrewingStandContainer (fuel slot accepts only
    // blaze powder via quickMove, but direct writes are allowed).
    {
        std::lock_guard<std::mutex> lock(brewingMutex_);
        if (openBrewingKey_) {
            auto it = brewingStands_.find(*openBrewingKey_);
            if (it == brewingStands_.end()) return;
            if (slot < 0 || slot > 4) return;
            it->second.items[static_cast<std::size_t>(slot)] = stack;
            return;
        }
    }
    // Furnace open: slots 0-2 are the furnace's input/fuel/output. The
    // client reuses SetChestSlot for them; output (slot 2) only accepts
    // "take" writes — empty, or a strict subset of what's already there —
    // so a modified client can't mint items into the output slot.
    {
        std::lock_guard<std::mutex> lock(furnaceMutex_);
        if (openFurnaceKey_) {
            auto it = furnaces_.find(*openFurnaceKey_);
            if (it == furnaces_.end()) return;
            if (slot < 0 || slot > 2) return;
            auto& target = it->second.items[static_cast<std::size_t>(slot)];
            if (slot == 2 && !target.isEmpty()) {
                const bool take = stack.isEmpty() ||
                    (stack.item == target.item && stack.count <= target.count &&
                     stack.count >= 0);
                if (!take) return;
            } else if (slot == 2) {
                // Output empty: only an empty write is legal.
                if (!stack.isEmpty()) return;
            }
            // Java AbstractFurnaceBlockEntity: taking the output pays out
            // the XP banked while smelting (storedExperience -> orbs).
            if (slot == 2 && !target.isEmpty() &&
                (stack.isEmpty() || stack.count < target.count) &&
                it->second.storedExperience > 0.0f) {
                const float xp = it->second.storedExperience;
                it->second.storedExperience = 0.0f;
                target = stack;
                addExperience(xp);
                return;
            }
            target = stack;
            return;
        }
    }
    // Hopper open: slots 0-4 write into redstoneInvs_ — the same storage
    // RedstoneEngine::tickHopper transfers through.
    {
        std::lock_guard<std::mutex> lock(redstoneInvMutex_);
        if (openHopperKey_) {
            auto it = redstoneInvs_.find(*openHopperKey_);
            if (it == redstoneInvs_.end()) return;
            if (slot < 0 || slot > 4) return;
            it->second[static_cast<std::size_t>(slot)] = stack;
            return;
        }
    }
    std::lock_guard<std::mutex> lock(chestMutex_);
    if (!openChestKey_) return;
    auto it = chests_.find(*openChestKey_);
    if (it == chests_.end()) return;
    it->second.items[static_cast<std::size_t>(slot)] = stack;
}



void IntegratedServer::savePersistedChests() {
    std::shared_ptr<::world::WorldSaveHandler> handler;
    {
        std::lock_guard<std::mutex> lock(autosaveMutex_);
        handler = saveHandler_;
    }
    if (!handler) return;
    for (const auto dimension : {
            ::world::Dimension::Overworld, ::world::Dimension::Nether,
            ::world::Dimension::End}) {
        std::vector<::world::SavedChest> chests;
        {
            std::lock_guard<std::mutex> lock(chestMutex_);
            for (const auto& [key, data] : chests_) {
                if (std::get<0>(key) != static_cast<int>(dimension)) continue;
                ::world::SavedChest saved;
                saved.x = std::get<1>(key);
                saved.y = std::get<2>(key);
                saved.z = std::get<3>(key);
                saved.lootTable = data.lootTable;
                saved.lootSeed = data.lootSeed;
                saved.lootRolled = data.lootRolled;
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
                chests.push_back(std::move(saved));
            }
        }
        handler->saveChests(dimension, chests);
    }
}



void IntegratedServer::loadPersistedChests() {
    std::shared_ptr<::world::WorldSaveHandler> handler;
    {
        std::lock_guard<std::mutex> lock(autosaveMutex_);
        handler = saveHandler_;
    }
    if (!handler) return;
    for (const auto dimension : {
            ::world::Dimension::Overworld, ::world::Dimension::Nether,
            ::world::Dimension::End}) {
        for (const ::world::SavedChest& saved : handler->loadChests(dimension)) {
            auto& data = chests_[std::make_tuple(
                static_cast<int>(dimension), saved.x, saved.y, saved.z)];
            data.lootTable = saved.lootTable;
            data.lootSeed = saved.lootSeed;
            data.lootRolled = saved.lootRolled;
            data.items.fill(inventory::ItemStack{});
            for (const auto& item : saved.items) {
                if (item.slot < 0 || item.slot >= 27) continue;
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



server::command::CommandResult IntegratedServer::replaceBlockItemForCommand(
    int x, int y, int z, int slot, int itemId, int count) {
    // Java ReplaceItemCommand.executeBlock: the target block entity must
    // be an Inventory. Ours only covers chest/trapped_chest (27 slots,
    // container.0-26); furnaces/anvils/etc. report failure like Java's
    // BLOCK_FAILED for non-inventory blocks.
    ::world::Dimension dim;
    {
        std::lock_guard<std::mutex> lock(playerStateMutex_);
        dim = playerDimension_;
    }
    world::ServerWorld* world = worldFor(dim);
    if (!world) return {false, "Cannot replace items in blocks"};
    std::uint16_t blockState = 0;
    if (!world->getBlockIfLoaded(x, y, z, blockState)) {
        return {false, "Cannot replace items in blocks"};
    }
    const std::string& blockName =
        block::Blocks::fromRawId(blockState).name;
    const auto key = std::make_tuple(static_cast<int>(dim), x, y, z);

    // Furnace family: Java AbstractFurnaceBlockEntity inventory — slots
    // 0=input 1=fuel 2=output (container.0-2).
    if (blockName == "minecraft:furnace" ||
        blockName == "minecraft:blast_furnace" ||
        blockName == "minecraft:smoker") {
        if (slot < 0 || slot > 2) {
            return {false, "Slot not applicable for block: container." +
                              std::to_string(slot)};
        }
        inventory::ItemStack stack(itemId, count);
        bool syncOpen = false;
        {
            std::lock_guard<std::mutex> lock(furnaceMutex_);
            FurnaceData& data = furnaces_[key];
            data.items[static_cast<std::size_t>(slot)] = stack;
            syncOpen = openFurnaceKey_ && *openFurnaceKey_ == key;
        }
        if (syncOpen) {
            auto packet =
                std::make_shared<ContainerSlotUpdateS2CPacket>();
            packet->syncId = 1;
            packet->slot = slot;
            packet->stack = stack;
            std::lock_guard<std::mutex> sendLock(networkSendMutex_);
            if (networkHandler_) networkHandler_->sendPacket(packet);
        }
        const auto* def = inventory::ItemRegistry::byId(itemId);
        return {true, "Replaced a slot at " + std::to_string(x) + ", " +
                          std::to_string(y) + ", " + std::to_string(z) +
                          " with " + (def ? def->displayName : "?")};
    }

    if (blockName != "minecraft:chest" &&
        blockName != "minecraft:trapped_chest") {
        return {false, "That position is not a chest"};
    }

    inventory::ItemStack stack(itemId, count);
    bool syncOpen = false;
    {
        std::lock_guard<std::mutex> lock(chestMutex_);
        ChestData& data = chests_[key];
        if (data.lootTable.empty()) {
            const auto entry = ::world::ChestLoot::lookup(
                static_cast<int>(dim), x, y, z);
            data.lootTable = entry.table;
            data.lootSeed = entry.seed;
        }
        data.items[static_cast<std::size_t>(slot)] = stack;
        syncOpen = openChestKey_ && *openChestKey_ == key;
    }
    if (syncOpen) {
        // The chest GUI is live: push the slot like a normal container
        // update (chest window syncId is 1).
        auto packet =
            std::make_shared<ContainerSlotUpdateS2CPacket>();
        packet->syncId = 1;
        packet->slot = slot;
        packet->stack = stack;
        std::lock_guard<std::mutex> sendLock(networkSendMutex_);
        if (networkHandler_) networkHandler_->sendPacket(packet);
    }
    const auto* def = inventory::ItemRegistry::byId(itemId);
    return {true, "Replaced a slot at " + std::to_string(x) + ", " +
                      std::to_string(y) + ", " + std::to_string(z) +
                      " with " + (def ? def->displayName : "?")};
}

} // namespace server
