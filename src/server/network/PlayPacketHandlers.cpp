#include "server/IntegratedServer.h"
#include "server/IntegratedServerInternal.h"
#include "server/IntegratedServerInternal.h"
#include "server/IntegratedServerInternal.h"
#include "entity/EntityType.h"
#include "entity/BoatEntity.h"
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
#include "network/packet/SetPassengersS2CPacket.h"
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
namespace {

// Java EntitySelector subset shared by /kill and /damage: "@e" with an
// optional [type=...] filter, a bare entity-type name ("cow" or
// "minecraft:cow"), or a numeric entity id (entities have no UUID here,
// so the int id is the closest equivalent).
struct AnimalSelector {
    bool matchAll = false;    // "@e" with no type filter
    bool hasType = false;     // explicit type filter or bare type name
    std::string typeFilter;   // bare type name when hasType
    int idFilter = -1;        // numeric entity id

    bool matches(int entityId, int typeId) const {
        if (idFilter >= 0) return entityId == idFilter;
        if (hasType) {
            const auto* def = entity::EntityTypes::byId(typeId);
            if (!def) return false;
            const auto colon = def->identifier.rfind(':');
            const std::string bare = colon == std::string::npos
                ? def->identifier : def->identifier.substr(colon + 1);
            return bare == typeFilter;
        }
        return matchAll;
    }
};

// Returns false for malformed selectors (mirrors the old -1 path).
bool parseAnimalSelector(const std::string& selector, AnimalSelector& out) {
    std::string s = selector;
    if (s.rfind("@e", 0) == 0) {
        out.matchAll = true;
        const auto lb = s.find('[');
        const auto rb = s.rfind(']');
        if (lb != std::string::npos && rb != std::string::npos && rb > lb) {
            const std::string args = s.substr(lb + 1, rb - lb - 1);
            const auto eq = args.find('=');
            if (eq == std::string::npos ||
                args.substr(0, eq) != "type") {
                return false;
            }
            out.typeFilter = args.substr(eq + 1);
            out.hasType = true;
        } else if (lb != std::string::npos || s.size() > 2) {
            return false;   // malformed @e selector
        }
    } else {
        const bool digits = !s.empty() &&
            std::all_of(s.begin(), s.end(),
                        [](char c) { return std::isdigit(c); });
        if (digits) {
            try { out.idFilter = std::stoi(s); }
            catch (...) { return false; }
        } else {
            out.typeFilter = s;
            out.hasType = true;
        }
    }
    if (out.hasType) {
        // Accept "cow" and "minecraft:cow" interchangeably.
        const auto colon = out.typeFilter.rfind(':');
        out.typeFilter = colon == std::string::npos
            ? out.typeFilter : out.typeFilter.substr(colon + 1);
    }
    return true;
}

} // namespace

void IntegratedServer::handlePlayerAction(
    const ::network::packet::c2s::play::PlayerActionC2SPacket& packet) {
    using Action = ::network::packet::c2s::play::PlayerActionC2SPacket::Action;
    if (packet.action == Action::RELEASE_USE_ITEM) {
        // Java: releasing the use button stops eating/drinking early.
        stopUsingItem();
        return;
    }
    if (packet.action == Action::DROP_ITEM ||
        packet.action == Action::DROP_ALL_ITEMS) {
        // Java ServerPlayNetworkHandler: DROP_ITEM -> dropSelectedItem(false),
        // DROP_ALL_ITEMS -> dropSelectedItem(true); spectators were already
        // filtered out by the network handler.
        dropSelectedItem(packet.action == Action::DROP_ALL_ITEMS);
        return;
    }
    if (packet.action == Action::SWAP_HELD_ITEMS) {
        // Java ServerPlayerEntity.swapHandStacks: exchange the selected
        // hotbar stack with the off-hand stack.
        {
            std::lock_guard<std::mutex> lock(inventoryMutex_);
            const int slot = playerInventory_.getSelectedSlot();
            if (slot >= 0 && slot < inventory::PlayerInventory::HOTBAR_SIZE) {
                std::swap(playerInventory_.main[slot], playerInventory_.offHand[0]);
            }
        }
        // Hand swap re-equips the main hand — restart the attack-charge
        // meter like a hotbar slot change.
        {
            std::lock_guard<std::mutex> lock(playerStateMutex_);
            lastAttackTime_ = std::chrono::steady_clock::now();
            hasAttacked_ = true;
        }
        sendInventorySync();
        return;
    }
    if (!serverWorld_ || packet.action != Action::STOP_DESTROY_BLOCK) return;
    const std::uint16_t targetId =
        serverWorld_->getBlock(packet.blockX, packet.blockY, packet.blockZ);
    // Fluids have no collision shape — they can't be mined (Java).
    if (targetId == 0 || block::Blocks::fromRawId(targetId).fluid) return;
    // Java strength(-1) blocks (bedrock, end portal frames, command
    // blocks, ...): calcBlockBreakingDelta is 0 so survival can never
    // break them. Creative bypasses the check like Java's breakBlock.
    if (block::Blocks::getHardness(static_cast<block::BlockId>(targetId)) < 0.0f &&
        saveGameMode_ != "creative") return;
    // Nether portal cells can't be mined directly (Java's
    // NetherPortalBlock.getPickStack returns EMPTY and the block only
    // pops when its obsidian frame breaks — handled by ServerWorld's
    // neighbor validation in setBlockRaw).
    if (isNetherPortalBlock(targetId) || isEndPortalBlock(targetId)) return;
    // Java: breaking a block rolls its loot table and spawns item entities.
    // Creative/spectator players don't collect drops.
    if (saveGameMode_ != "creative" && saveGameMode_ != "spectator") {
        inventory::ItemStack held;
        {
            std::lock_guard<std::mutex> lock(inventoryMutex_);
            held = playerInventory_.main[playerInventory_.getSelectedSlot()];
        }
        dropBlockLoot(targetId, packet.blockX + 0.5, packet.blockY + 0.5,
                      packet.blockZ + 0.5, &held);
    }
    if (serverWorld_->setBlock(packet.blockX, packet.blockY, packet.blockZ, 0)) {
        sendBlockUpdate(packet.blockX, packet.blockY, packet.blockZ, 0, playerDimension_);
        // Java DoorBlock.onBreak/onStateReplaced: breaking either half
        // removes the whole door (one item drop, handled above).
        const auto& targetDef = block::Blocks::fromRawId(targetId);
        const std::string& targetName = targetDef.name;
        if (targetName.size() >= 5 &&
            targetName.compare(targetName.size() - 5, 5, "_door") == 0) {
            const std::string key = block::Blocks::stateKeyOf(
                static_cast<block::BlockId>(targetId));
            const int otherY = packet.blockY +
                (key.find("half=upper") != std::string::npos ? -1 : 1);
            const std::uint16_t otherId =
                serverWorld_->getBlock(packet.blockX, otherY, packet.blockZ);
            if (block::Blocks::fromRawId(otherId).name == targetName &&
                serverWorld_->setBlock(packet.blockX, otherY, packet.blockZ, 0)) {
                sendBlockUpdate(packet.blockX, otherY, packet.blockZ, 0,
                                playerDimension_);
            }
        } else if (targetName.size() >= 4 &&
                   targetName.compare(targetName.size() - 4, 4, "_bed") == 0) {
            // Java BedBlock.onBreak/onStateReplaced: breaking either half
            // removes the whole bed. The head state's loot table is the only
            // one that drops an item, so the other half is removed silently.
            const std::string key = block::Blocks::stateKeyOf(
                static_cast<block::BlockId>(targetId));
            std::string facing = "south";
            std::string part = "foot";
            std::size_t start = 0;
            while (start <= key.size()) {
                const std::size_t sep = key.find(';', start);
                const std::string kv = key.substr(
                    start, sep == std::string::npos
                               ? std::string::npos
                               : sep - start);
                const std::size_t eq = kv.find('=');
                if (eq != std::string::npos) {
                    const std::string prop = kv.substr(0, eq);
                    const std::string value = kv.substr(eq + 1);
                    if (prop == "facing") facing = value;
                    else if (prop == "part") part = value;
                }
                if (sep == std::string::npos) break;
                start = sep + 1;
            }
            int dx = 0, dz = 0;
            if (facing == "north") dz = -1;
            else if (facing == "south") dz = 1;
            else if (facing == "west") dx = -1;
            else dx = 1;
            if (part == "head") { dx = -dx; dz = -dz; }
            const int otherX = packet.blockX + dx;
            const int otherZ = packet.blockZ + dz;
            const std::uint16_t otherId =
                serverWorld_->getBlock(otherX, packet.blockY, otherZ);
            if (block::Blocks::fromRawId(otherId).name == targetName &&
                serverWorld_->setBlock(otherX, packet.blockY, otherZ, 0)) {
                sendBlockUpdate(otherX, packet.blockY, otherZ, 0,
                                playerDimension_);
            }
        }
    }
}



void IntegratedServer::handleBlockInteract(
    const ::network::packet::c2s::play::PlayerInteractBlockC2CPacket& packet,
    int selectedSlot) {
    if (!serverWorld_ || selectedSlot < 0 || selectedSlot >= inventory::PlayerInventory::HOTBAR_SIZE)
        return;

    // Java DoorBlock/TrapdoorBlock/FenceGateBlock.onUse: clicking toggles
    // "open". Doors flip both halves; trapdoors/gates are single blocks.
    // Chests open their container GUI. All run before item use so they
    // work with an empty hand.
    {
        const std::uint16_t doorId =
            serverWorld_->getBlock(packet.blockX, packet.blockY, packet.blockZ);
        const auto& doorDef = block::Blocks::fromRawId(doorId);
        const std::string& doorName = doorDef.name;
        const auto endsWith = [&](const char* suffix) {
            const std::size_t n = std::strlen(suffix);
            return doorName.size() >= n &&
                   doorName.compare(doorName.size() - n, n, suffix) == 0;
        };
        const bool isDoor = endsWith("_door");
        const bool isTrapdoor = endsWith("_trapdoor");
        const bool isGate = endsWith("_fence_gate");
        if (isDoor || isTrapdoor || isGate) {
            auto flipOpen = [&](int x, int y, int z, std::uint16_t id) {
                const std::string key = block::Blocks::stateKeyOf(
                    static_cast<block::BlockId>(id));
                if (key.empty()) return;
                std::unordered_map<std::string, std::string> props;
                std::size_t start = 0;
                while (start <= key.size()) {
                    const std::size_t sep = key.find(';', start);
                    const std::string kv = key.substr(
                        start, sep == std::string::npos
                                   ? std::string::npos
                                   : sep - start);
                    const std::size_t eq = kv.find('=');
                    if (eq != std::string::npos)
                        props[kv.substr(0, eq)] = kv.substr(eq + 1);
                    if (sep == std::string::npos) break;
                    start = sep + 1;
                }
                props["open"] = props["open"] == "true" ? "false" : "true";
                const std::uint16_t next = static_cast<std::uint16_t>(
                    block::Blocks::stateId(doorName, props));
                serverWorld_->setBlock(x, y, z, next);
                sendBlockUpdate(x, y, z, next, playerDimension_);
            };
            flipOpen(packet.blockX, packet.blockY, packet.blockZ, doorId);
            if (isDoor) {
                // Doors are two blocks tall — flip the other half too.
                const std::string key = block::Blocks::stateKeyOf(
                    static_cast<block::BlockId>(doorId));
                const int otherY =
                    packet.blockY + (key.find("half=upper") != std::string::npos ? -1 : 1);
                const std::uint16_t otherId =
                    serverWorld_->getBlock(packet.blockX, otherY, packet.blockZ);
                if (block::Blocks::fromRawId(otherId).name == doorName)
                    flipOpen(packet.blockX, otherY, packet.blockZ, otherId);
            }
            return;
        }
        // Java LeverBlock/StoneButtonBlock.activate: lever toggles its
        // powered state; buttons pulse for a type-dependent hold time
        // (wood 30t, stone 20t, blackstone-family 30t in 1.14).
        if (doorName == "minecraft:lever") {
            initRedstoneEngine();
            if (redstone_)
                redstone_->toggleLever(playerDimension_, packet.blockX,
                                       packet.blockY, packet.blockZ);
            return;
        }
        if (endsWith("_button")) {
            initRedstoneEngine();
            if (redstone_) {
                const int holdTicks =
                    doorName.find("stone_button") != std::string::npos ? 20 : 30;
                redstone_->pressButton(playerDimension_, packet.blockX,
                                       packet.blockY, packet.blockZ, holdTicks);
            }
            return;
        }
        if (doorName == "minecraft:chest" ||
            doorName == "minecraft:trapped_chest") {
            openChest(playerDimension_, packet.blockX, packet.blockY,
                      packet.blockZ);
            return;
        }
        // Java CraftingTableBlock.activate: opens the 3x3 crafting
        // container, even with an empty hand.
        if (doorName == "minecraft:crafting_table") {
            openCrafting(packet.blockX, packet.blockY, packet.blockZ);
            return;
        }
        // Java AbstractFurnaceBlock.activate: opens the furnace-family
        // container (input/fuel/output + burn/cook progress).
        if (doorName == "minecraft:furnace" ||
            doorName == "minecraft:blast_furnace" ||
            doorName == "minecraft:smoker") {
            const int furnaceType = doorName == "minecraft:blast_furnace" ? 1
                : doorName == "minecraft:smoker" ? 2 : 0;
            openFurnace(playerDimension_, packet.blockX, packet.blockY,
                        packet.blockZ, furnaceType);
            return;
        }
        // Java AnvilBlock.activate: opens the anvil container (two
        // inputs + computed repair/rename result).
        if (doorName == "minecraft:anvil" ||
            doorName == "minecraft:chipped_anvil" ||
            doorName == "minecraft:damaged_anvil") {
            openAnvil(playerDimension_, packet.blockX, packet.blockY,
                      packet.blockZ);
            return;
        }
        // Java BrewingStandBlock.activate: opens the brewing container.
        if (doorName == "minecraft:brewing_stand") {
            openBrewing(playerDimension_, packet.blockX, packet.blockY,
                        packet.blockZ);
            return;
        }
        // Java EnchantingTableBlock.activate: opens the enchanting
        // container even with an empty hand.
        if (doorName == "minecraft:enchanting_table") {
            openEnchanting(playerDimension_, packet.blockX, packet.blockY,
                           packet.blockZ);
            return;
        }
        // Java BedBlock.activate: beds can't be used outside the
        // Overworld (canPlayersSleep() is false in the Nether and the
        // End) — using one removes it and triggers a power-5 explosion.
        // In the Overworld the bed sleeps the player instead.
        if (endsWith("_bed")) {
            if (playerDimension_ == ::world::Dimension::Overworld) {
                trySleepBed(packet.blockX, packet.blockY, packet.blockZ);
                return;
            }
            const std::string bedKey = block::Blocks::stateKeyOf(
                static_cast<block::BlockId>(doorId));
            std::string facing = "south";
            std::string part = "foot";
            std::size_t keyStart = 0;
            while (keyStart <= bedKey.size()) {
                const std::size_t sep = bedKey.find(';', keyStart);
                const std::string kv = bedKey.substr(
                    keyStart, sep == std::string::npos
                                  ? std::string::npos
                                  : sep - keyStart);
                const std::size_t eq = kv.find('=');
                if (eq != std::string::npos) {
                    const std::string prop = kv.substr(0, eq);
                    const std::string value = kv.substr(eq + 1);
                    if (prop == "facing") facing = value;
                    else if (prop == "part") part = value;
                }
                if (sep == std::string::npos) break;
                keyStart = sep + 1;
            }
            int otherDX = 0, otherDZ = 0;
            if (facing == "north") otherDZ = -1;
            else if (facing == "south") otherDZ = 1;
            else if (facing == "west") otherDX = -1;
            else otherDX = 1;
            if (part == "head") { otherDX = -otherDX; otherDZ = -otherDZ; }
            const int otherX = packet.blockX + otherDX;
            const int otherZ = packet.blockZ + otherDZ;
            const std::uint16_t otherBedId =
                serverWorld_->getBlock(otherX, packet.blockY, otherZ);

            serverWorld_->setBlock(packet.blockX, packet.blockY,
                                   packet.blockZ, 0);
            sendBlockUpdate(packet.blockX, packet.blockY, packet.blockZ, 0,
                            playerDimension_);
            if (block::Blocks::fromRawId(otherBedId).name == doorName &&
                serverWorld_->setBlock(otherX, packet.blockY, otherZ, 0)) {
                sendBlockUpdate(otherX, packet.blockY, otherZ, 0,
                                playerDimension_);
            }
            explodeAt(packet.blockX + 0.5, packet.blockY + 0.5,
                      packet.blockZ + 0.5, 5.0f);
            return;
        }
    }

    // Java: ServerPlayerInteractionManager.interactBlock — only the held
    // item's useOnBlock runs here. use() arrives through the separate
    // PlayerInteractItem packet, like the real server; falling through to
    // use() here would double-process items (a placed bucket would
    // immediately pick the fluid back up).
    const bool offHand = packet.hand == 1;
    inventory::ItemStack stack;
    {
        std::lock_guard<std::mutex> lock(inventoryMutex_);
        if (offHand) {
            stack = playerInventory_.getSlotByIndex(
                inventory::PlayerInventory::OFFHAND_INDEX);
        } else {
            playerInventory_.setSelectedSlot(selectedSlot);
            stack = playerInventory_.getMainHandStack();
        }
    }
    if (stack.isEmpty()) return;

    item::Item* itemObj = inventory::ItemRegistry::itemForId(stack.item);
    if (!itemObj) return;
    // Java ServerPlayerInteractionManager.interactBlock: cooled-down items
    // skip useOnBlock too.
    if (isItemOnCooldown(stack.item)) return;

    item::ItemUsageContext context;
    context.world = serverWorld_;
    context.stack = &stack;
    context.inventory = &playerInventory_;
    context.slot = offHand ? inventory::PlayerInventory::OFFHAND_INDEX
                           : selectedSlot;
    context.hand = packet.hand;
    {
        std::lock_guard<std::mutex> lock(playerStateMutex_);
        context.playerX = playerX_;
        context.playerY = playerY_;
        context.playerZ = playerZ_;
        context.yaw = playerYaw_;
        context.pitch = playerPitch_;
        context.vitals = &playerVitals_;
        context.creative = networkHandler_ && networkHandler_->gameModeId() == 1;
        context.fallFlying = playerFallFlying_;
    }
    context.blockX = packet.blockX;
    context.blockY = packet.blockY;
    context.blockZ = packet.blockZ;
    context.face = packet.face;
    context.hitX = packet.hitX;
    context.hitY = packet.hitY;
    context.hitZ = packet.hitZ;
    context.notifyBlockChanged = [this](int x, int y, int z, std::uint16_t state) {
        sendBlockUpdate(x, y, z, state, playerDimension_);
    };
    // Deferred: sendInventorySync locks inventoryMutex_, which is held
    // while item code runs — flag it and sync after releasing.
    bool stackChanged = false;
    context.notifyStackChanged = [&stackChanged]() { stackChanged = true; };
    context.throwEyeOfEnder = [this]() { return throwEyeOfEnder(); };
    context.throwEnderPearl = [this]() { return throwEnderPearl(); };
    // Java BoatItem.use -> world.spawnEntity(boat).
    context.spawnBoat = [this](const std::string& boatType, double x,
                               double y, double z, float yaw) {
        return spawnBoatEntity(boatType, x, y, z, yaw);
    };
    // Java EndCrystalItem.useOnBlock -> world.spawnEntity(crystal) +
    // EnderDragonFight.respawnDragon in The End.
    context.spawnEndCrystal = [this](int bx, int by, int bz) {
        return spawnEndCrystal(bx, by, bz);
    };
    context.throwPotion = [this](const inventory::ItemStack& s) {
        return throwPotion(s);
    };
    context.applyPotionType = [this](const std::string& potionType) {
        std::string msg;
        for (const auto& g : item::potionEffectsFor(potionType))
            applyPlayerEffect(g.id, g.amplifier, g.durationTicks, msg);
        sendEffectsUpdate();
    };
    context.launchFirework = [this](bool attached,
                                     const inventory::ItemStack& rocket,
                                     double x, double y, double z) {
        launchFireworkRocket(attached, rocket, x, y, z);
    };

    // Held stack identity before useOnBlock may consume it — placed_block
    // conditions match on the item that was placed.
    const int heldItemId = stack.item;
    const int heldItemCount = stack.count;
    // Hold the inventory lock for the whole interaction: item code may
    // mutate other slots (bucket swaps) through context.inventory.
    item::ActionResult result;
    {
        std::lock_guard<std::mutex> lock(inventoryMutex_);
        result = itemObj->useOnBlock(context);
        if (offHand) {
            playerInventory_.setSlotByIndex(
                inventory::PlayerInventory::OFFHAND_INDEX, stack);
        } else {
            playerInventory_.setStack(selectedSlot, stack);
        }
    }
    if (stackChanged) sendInventorySync();
    if (result == item::ActionResult::SUCCESS) {
        // Items with a use timer (food/drink) start "using"; the finish
        // fires from tickUsingItem after maxUseTime ticks.
        if (itemObj->getMaxUseTime() > 0) {
            std::lock_guard<std::mutex> lock(playerStateMutex_);
            usingItemId_ = stack.item;
            usingItemSlot_ = offHand ? inventory::PlayerInventory::OFFHAND_INDEX
                                     : selectedSlot;
            usingItemTicksLeft_ = itemObj->getMaxUseTime();
        }
        // Java ServerPlayerInteractionManager.tryPlaceBlock ->
        // PLACED_BLOCK.trigger(player, pos, stack).
        if (context.placedX >= 0 && serverWorld_) {
            const std::uint16_t placedRaw = serverWorld_->getBlock(
                context.placedX, context.placedY, context.placedZ);
            const auto& placedDef = block::Blocks::fromRawId(placedRaw);
            const auto* placedEntry =
                block::Blocks::registry().get(placedDef.name);
            server::advancement::TriggerContext pctx = advancementContext();
            pctx.blockId = placedEntry
                ? static_cast<int>(placedEntry->rawId) : -1;
            pctx.blockName = placedDef.name;
            pctx.itemId = heldItemId;
            pctx.itemCount = heldItemCount;
            fireAdvancements("placed_block", pctx);
        }
        sendVitalsUpdate();
        sendEffectsUpdate();
    }
}




void IntegratedServer::handleInteractItem(
    const ::network::packet::c2s::play::PlayerInteractItemC2SPacket& packet) {
    if (!serverWorld_ || packet.hand < 0 || packet.hand > 1) return;

    // Java's doItemUse sends one packet per hand; the packet's hand field
    // selects main (selected hotbar slot) or off hand.
    const int hand = packet.hand;
    inventory::ItemStack stack;
    int slotIndex;
    {
        std::lock_guard<std::mutex> lock(inventoryMutex_);
        slotIndex = hand == 0 ? playerInventory_.getSelectedSlot()
                              : inventory::PlayerInventory::OFFHAND_INDEX;
        stack = playerInventory_.getSlotByIndex(slotIndex);
    }
    if (stack.isEmpty()) return;

    item::Item* itemObj = inventory::ItemRegistry::itemForId(stack.item);
    if (!itemObj) return;
    // Java ServerPlayerInteractionManager.interactItem: items on cooldown
    // ignore the interaction entirely.
    if (isItemOnCooldown(stack.item)) return;

    item::ItemUsageContext context;
    context.world = serverWorld_;
    context.stack = &stack;
    context.inventory = &playerInventory_;
    context.slot = slotIndex;
    context.hand = hand;
    {
        std::lock_guard<std::mutex> lock(playerStateMutex_);
        context.playerX = playerX_;
        context.playerY = playerY_;
        context.playerZ = playerZ_;
        context.yaw = playerYaw_;
        context.pitch = playerPitch_;
        context.vitals = &playerVitals_;
        context.creative = networkHandler_ && networkHandler_->gameModeId() == 1;
        context.fallFlying = playerFallFlying_;
    }
    context.notifyBlockChanged = [this](int x, int y, int z, std::uint16_t state) {
        sendBlockUpdate(x, y, z, state, playerDimension_);
    };
    context.launchFirework = [this](bool attached,
                                     const inventory::ItemStack& rocket,
                                     double x, double y, double z) {
        launchFireworkRocket(attached, rocket, x, y, z);
    };
    bool stackChanged = false;
    context.notifyStackChanged = [&stackChanged]() { stackChanged = true; };
    context.throwEyeOfEnder = [this]() { return throwEyeOfEnder(); };
    context.throwEnderPearl = [this]() { return throwEnderPearl(); };
    // Java BoatItem.use -> world.spawnEntity(boat).
    context.spawnBoat = [this](const std::string& boatType, double x,
                               double y, double z, float yaw) {
        return spawnBoatEntity(boatType, x, y, z, yaw);
    };
    // Java ServerPlayerEntity.openEditBookScreen: WrittenBookItem.use
    // asks the client to open the BookScreen for this hand.
    context.openWrittenBook = [this, hand]() {
        if (!networkHandler_) return;
        auto packet = std::make_shared<
            ::network::packet::s2c::play::OpenWrittenBookS2CPacket>();
        packet->hand = hand;
        networkHandler_->sendPacket(packet);
    };
    context.throwPotion = [this](const inventory::ItemStack& s) {
        return throwPotion(s);
    };
    context.applyPotionType = [this](const std::string& potionType) {
        std::string msg;
        for (const auto& g : item::potionEffectsFor(potionType))
            applyPlayerEffect(g.id, g.amplifier, g.durationTicks, msg);
        sendEffectsUpdate();
    };

    item::ActionResult result;
    {
        std::lock_guard<std::mutex> lock(inventoryMutex_);
        result = itemObj->use(context);
        playerInventory_.setSlotByIndex(slotIndex, stack);
    }
    if (stackChanged) sendInventorySync();
    if (result == item::ActionResult::SUCCESS) {
        // Java BucketItem.use -> FILLED_BUCKET.trigger (filling only).
        if (context.filledBucketItemId > 0) {
            server::advancement::TriggerContext fctx = advancementContext();
            fctx.itemId = context.filledBucketItemId;
            fireAdvancements("filled_bucket", fctx);
        }
        // Java ChorusFruitItem/EnderPearlItem: successful use starts the
        // item cooldown (sends CooldownUpdateS2CPacket to the client).
        const int cdTicks = itemObj->getUseCooldownTicks();
        if (cdTicks > 0) {
            setItemCooldown(stack.item,
                std::chrono::steady_clock::now() +
                    std::chrono::milliseconds(cdTicks * 50));
        }
        if (itemObj->getMaxUseTime() > 0) {
            std::lock_guard<std::mutex> lock(playerStateMutex_);
            usingItemId_ = stack.item;
            usingItemSlot_ = slotIndex;
            usingItemTicksLeft_ = itemObj->getMaxUseTime();
        }
        sendVitalsUpdate();
        sendEffectsUpdate();
    }
}




void IntegratedServer::updatePlayerPosition(double x, double y, double z,
                                            float yaw, float pitch, bool onGround) {
    // NOTE: animalLoop already advances animals every 50ms. Running
    // advanceAnimalsToNow here would serialize every movement packet
    // (20+/sec while walking) behind the animal thread's AI tick on
    // animalTickMutex_ — a major source of input-driven stalls.
    double oldX = 0.0, oldY = 0.0, oldZ = 0.0;
    float oldYaw = 0.0f, oldPitch = 0.0f;
    bool wasOnGround = false;
    {
        std::lock_guard<std::mutex> lock(playerStateMutex_);
        // Java ServerGamePacketListenerImpl: while a teleport awaits the
        // client's TeleportConfirm, movement packets are ignored — in-flight
        // pre-teleport moves would otherwise overwrite the authoritative
        // position and the collision check could rubber-band the player
        // back to the old spot. Timeout guards a lost confirm.
        if (awaitingTeleportId_ >= 0) {
            if (std::chrono::steady_clock::now() - awaitingTeleportAt_ <
                std::chrono::seconds(10)) {
                return;
            }
            awaitingTeleportId_ = -1;
        }
        prevPlayerX_ = playerX_;
        prevPlayerZ_ = playerZ_;
        oldX = playerX_;
        oldY = playerY_;
        oldZ = playerZ_;
        oldYaw = playerYaw_;
        oldPitch = playerPitch_;
        wasOnGround = playerOnGround_;
        playerX_ = x;
        playerY_ = y;
        playerZ_ = z;
        playerYaw_ = yaw;
        playerPitch_ = pitch;
        playerOnGround_ = onGround;
        // Java LivingEntity.travel: landing clears flag 7 — the position
        // packet's onGround bit is our landing signal.
        if (onGround) {
            playerFallFlying_ = false;
            fallFlyingTicks_ = 0;
        }
    }

    // Java ServerGamePacketListenerImpl "moved wrongly" check: when the
    // client's predicted position ends up inside solid blocks on the
    // SERVER's side of the world (a client-only ghost wall/block the server
    // never had), reject the move and teleport the player back to the last
    // good position instead of letting them clip into terrain. Only fires
    // when the new position collides but the old one didn't, so legitimate
    // moves are unaffected; spectators noclip.
    if (serverWorld_ && saveGameMode_ != "spectator") {
        // Java PlayerEntity.POSE_DIMENSIONS: the collision box follows
        // the pose — FALL_FLYING is 0.6x0.6 (prone), standing 0.6x1.8.
        // Using the standing height while gliding makes the box clip
        // the ground/ceiling and rubber-bands the player mid-flight.
        const double halfWidth = 0.3;
        double height = 1.8;
        {
            std::lock_guard<std::mutex> lock(playerStateMutex_);
            if (playerFallFlying_) height = 0.6;
        }
        const Math::Box newBox(x - halfWidth, y, z - halfWidth,
                               x + halfWidth, y + height, z + halfWidth);
        const Math::Box oldBox(oldX - halfWidth, oldY, oldZ - halfWidth,
                               oldX + halfWidth, oldY + height, oldZ + halfWidth);
        if (serverWorld_->collides(newBox) && !serverWorld_->collides(oldBox)) {
            {
                std::lock_guard<std::mutex> lock(playerStateMutex_);
                playerX_ = oldX;
                playerY_ = oldY;
                playerZ_ = oldZ;
                playerYaw_ = oldYaw;
                playerPitch_ = oldPitch;
            }
            auto correction =
                std::make_shared<::network::packet::s2c::play::PlayerPositionLookS2CPacket>();
            correction->x = oldX;
            correction->y = oldY;
            correction->z = oldZ;
            correction->yaw = oldYaw;
            correction->pitch = oldPitch;
            correction->teleportId = armTeleportConfirm();
            {
                std::lock_guard<std::mutex> sendLock(networkSendMutex_);
                if (networkHandler_) networkHandler_->sendPacket(correction);
            }
            ::util::Logger::debug("Net",
                "Rejected move into blocks at [" + std::to_string(static_cast<int>(x)) + ", " +
                std::to_string(static_cast<int>(y)) + ", " +
                std::to_string(static_cast<int>(z)) + "] — corrected to previous position");
            return;
        }
    }

    // Java ServerChunkManager streams chunks as the player crosses chunk
    // borders. The client only requests on recenter/view-distance/dimension
    // changes, so without this the leading edge of the view stayed empty
    // (and trailing chunks were dropped client-side) until the next
    // recenter — chunks that "only appear after rejoining".
    {
        const int chunkX = static_cast<int>(std::floor(x / 16.0));
        const int chunkZ = static_cast<int>(std::floor(z / 16.0));
        if (chunkX != lastStreamChunkX_ || chunkZ != lastStreamChunkZ_) {
            lastStreamChunkX_ = chunkX;
            lastStreamChunkZ_ = chunkZ;
            requestChunksAroundPlayer(x, z, lastViewDistance_);
        }
    }

    // Java Entity.fall + LivingEntity.handleFallDamage: fallDistance grows
    // while airborne and descending; landing beyond 3 blocks deals
    // ceil(fallDistance - 3) damage (jumpBoost is always 0 for us).
    // Java LivingEntity.travel: SLOW_FALLING zeroes fallDistance every
    // tick while descending, so slow-falling falls deal no damage.
    bool slowFalling = false;
    bool levitating = false;
    int jumpBoostAmp = -1;
    {
        std::lock_guard<std::mutex> lock(playerStateMutex_);
        slowFalling = effect::has(playerEffects_, effect::Id::SLOW_FALLING);
        levitating = effect::has(playerEffects_, effect::Id::LEVITATION);
        jumpBoostAmp =
            effect::amplifier(playerEffects_, effect::Id::JUMP_BOOST);
    }
    if (!onGround) {
        if (y < oldY) {
            // Java LivingEntity.travel: LEVITATION zeroes fallDistance
            // every tick just like SLOW_FALLING.
            if (slowFalling || levitating) fallDistance_ = 0.0;
            else fallDistance_ += oldY - y;
        }
    } else if (fallDistance_ > 0.0) {
        const double fall = fallDistance_;
        fallDistance_ = 0.0;
        // Java LivingEntity.causeFallDamage: no fall damage in water.
        bool inWater = false;
        if (serverWorld_ && saveGameMode_ != "creative" && saveGameMode_ != "spectator") {
            const int feetY = static_cast<int>(std::floor(y));
            const std::uint16_t feetId = serverWorld_->getBlock(
                static_cast<int>(std::floor(x)), feetY, static_cast<int>(std::floor(z)));
            const auto& feetDef = block::Blocks::fromRawId(feetId);
            inWater = feetDef.fluid && feetDef.name.find("water") != std::string::npos;
        }
        // Java LivingEntity.handleFallDamage: safe distance is 3 blocks
        // plus (jumpBoostAmp+1) — JUMP_BOOST softens falls directly.
        const double safeFall =
            3.0 + (jumpBoostAmp >= 0 ? jumpBoostAmp + 1 : 0);
        const double fallDamage = fall - safeFall;
        if (!inWater && fallDamage > 0.0 && saveGameMode_ != "creative" &&
            saveGameMode_ != "spectator") {
            float damage = static_cast<float>(std::ceil(fallDamage));
            {
                std::lock_guard<std::mutex> lock(playerStateMutex_);
                if (playerVitals_.health > 0.0f) {
                    damagePlayerLocked(damage, true, true,
                                       PlayerDamageKind::kFall);
                }
            }
            syncVitalsIfChanged();
        }
    }
    (void)wasOnGround;

    // Java FrostWalkerEnchantment: onGround entities freeze surface water
    // around their feet into frosted ice (melt scheduled via block ticks).
    if (onGround && serverWorld_) applyFrostWalker(x, y, z);

    // Update command source
    server::command::CommandSource source;
    source.worldSeed = worldSeed_;
    source.x = static_cast<int>(x);
    source.z = static_cast<int>(z);
    source.y = y;
    source.yaw = yaw;
    source.pitch = pitch;
    source.biomeAt = biomeLookup_;
    source.inventory = &playerInventory_;
    source.sendInventorySlot = [this](int slot, const inventory::ItemStack& stack) {
        auto packet = std::make_shared<::network::packet::s2c::play::ContainerSlotUpdateS2CPacket>();
        packet->syncId = 0;
        packet->slot = slot;
        packet->stack = stack;
        std::lock_guard<std::mutex> sendLock(networkSendMutex_);
        if (networkHandler_) networkHandler_->sendPacket(packet);
    };
    source.teleportPlayer = [this](double tx, double ty, double tz,
                                   float tyaw, float tpitch) {
        {
            std::lock_guard<std::mutex> lock(playerStateMutex_);
            playerX_ = tx;
            playerY_ = ty;
            playerZ_ = tz;
            playerYaw_ = tyaw;
            playerPitch_ = tpitch;
        }
        auto packet = std::make_shared<::network::packet::s2c::play::PlayerPositionLookS2CPacket>();
        packet->x = tx;
        packet->y = ty;
        packet->z = tz;
        packet->yaw = tyaw;
        packet->pitch = tpitch;
        packet->teleportId = armTeleportConfirm();
        std::lock_guard<std::mutex> sendLock(networkSendMutex_);
        if (networkHandler_) networkHandler_->sendPacket(packet);
        // A teleport can cross many chunks at once — the per-chunk-border
        // streaming trigger in updatePlayerPosition only fires on movement
        // packets, so stream the destination area explicitly (Java's
        // ServerPlayerEntity.teleport re-centres the chunk watcher).
        lastStreamChunkX_ = static_cast<int>(std::floor(tx / 16.0));
        lastStreamChunkZ_ = static_cast<int>(std::floor(tz / 16.0));
        requestChunksAroundPlayer(tx, tz, lastViewDistance_);
    };
    source.killPlayer = [this]() { killPlayer(); };
    source.killEntities = [this](const std::string& selector) -> int {
        AnimalSelector sel;
        if (!parseAnimalSelector(selector, sel)) return -1;
        ::world::Dimension dim;
        {
            std::lock_guard<std::mutex> lock(playerStateMutex_);
            dim = playerDimension_;
        }
        int killed = 0;
        {
            std::lock_guard<std::mutex> lock(animalsMutex_);
            for (auto& [id, animal] : animals_) {
                if (animal->getDimension() != dim || animal->isDead()) continue;
                if (sel.matches(id, animal->getTypeId())) {
                    animal->damage(1000.0f);
                    ++killed;
                }
            }
        }
        std::vector<int> killedItemIds;
        const bool itemScope = (sel.matchAll && !sel.hasType) ||
            (sel.hasType && sel.typeFilter == "item") ||
            (sel.idFilter >= kDroppedItemIdBase);
        if (itemScope) {
            std::lock_guard<std::mutex> lock(droppedItemsMutex_);
            for (auto it = droppedItems_.begin(); it != droppedItems_.end();) {
                const bool match = it->dimension == dim &&
                    ((sel.matchAll && !sel.hasType) ||
                     (sel.hasType && sel.typeFilter == "item") ||
                     (sel.idFilter >= 0 && it->item->getId() == sel.idFilter));
                if (match) {
                    killedItemIds.push_back(it->item->getId());
                    it = droppedItems_.erase(it);
                    ++killed;
                } else {
                    ++it;
                }
            }
        }
        if (!killedItemIds.empty()) {
            // pendingEntityDespawns_ is guarded by animalsMutex_; take it
            // only after droppedItemsMutex_ is released to keep lock order
            // consistent with dropLoot() (animals -> dropped items).
            std::lock_guard<std::mutex> alock(animalsMutex_);
            for (const int id : killedItemIds) pendingEntityDespawns_.push_back(id);
        }
        return killed;
    };
    // Java DamageCommand: /damage <target> <amount> — entity targets share
    // the killEntities selector; player targets go through damagePlayer.
    source.damageEntities = [this](const std::string& selector,
                                   float amount) -> int {
        AnimalSelector sel;
        if (!parseAnimalSelector(selector, sel)) return -1;
        ::world::Dimension dim;
        {
            std::lock_guard<std::mutex> lock(playerStateMutex_);
            dim = playerDimension_;
        }
        int damaged = 0;
        {
            std::lock_guard<std::mutex> lock(animalsMutex_);
            for (auto& [id, animal] : animals_) {
                if (animal->getDimension() != dim || animal->isDead()) continue;
                if (sel.matches(id, animal->getTypeId())) {
                    animal->damage(amount);
                    ++damaged;
                }
            }
        }
        return damaged;
    };
    source.damagePlayer = [this](float amount) {
        std::lock_guard<std::mutex> lock(playerStateMutex_);
        damagePlayerLocked(amount, true, true, PlayerDamageKind::kGeneric);
    };
    source.spawnEntity = [this](int typeId, double x, double y, double z) {
        const auto* def = entity::EntityTypes::byId(typeId);
        if (!def || def->category == entity::EntityTypeDefinition::Category::Item) {
            return false;
        }
        ::world::Dimension dimension;
        {
            std::lock_guard<std::mutex> lock(playerStateMutex_);
            dimension = playerDimension_;
        }
        std::int32_t entityId = 0;
        const bool isCrystal = def->identifier == "minecraft:ender_crystal";
        const bool showBottom = isCrystal &&
            crystalShowBottom(dimension, x, y, z);
        {
            std::lock_guard<std::mutex> lock(animalsMutex_);
            // Summoned ids start above the natural-spawn hash range and
            // skip any id already in use.
            entityId = 2000000000;
            while (animals_.find(entityId) != animals_.end()) ++entityId;
            auto animal = ::entity::EntityTypes::createEntity(
                typeId, entityId, x, y, z);
            if (isCrystal) {
                if (auto* crystal =
                        dynamic_cast<entity::EndCrystalEntity*>(animal.get()))
                    crystal->setShowBottom(showBottom);
            }
            animal->setDimension(dimension);
            animals_.emplace(entityId, std::move(animal));
        }
        auto packet = std::make_shared<::network::packet::s2c::play::EntitySpawnS2CPacket>();
        packet->id = entityId;
        packet->x = x;
        packet->y = y;
        packet->z = z;
        packet->entityData = typeId;
        packet->dimension = static_cast<int>(dimension);
        packet->showBottom = showBottom;
        {
            std::lock_guard<std::mutex> sendLock(networkSendMutex_);
            if (networkHandler_) networkHandler_->sendPacket(packet);
        }
        return true;
    };
    source.setDifficulty = [this](int difficulty) {
        difficulty_.store(std::clamp(difficulty, 0, 3));
    };
    source.getDifficulty = [this]() { return difficulty_.load(); };
    source.applyStatusEffect = [this](effect::Id id, int amplifier,
                                      int durationTicks,
                                      std::string& outMessage) {
        return applyPlayerEffect(id, amplifier, durationTicks, outMessage);
    };
    source.clearStatusEffect = [this](effect::Id id) {
        return clearPlayerEffect(id);
    };
    source.setTimeOfDay = [this](std::int64_t ticks) {
        // Java /time set: the value wraps into the 24000-tick day cycle.
        overworldTimeOfDay_ = ((ticks % 24000) + 24000) % 24000;
        sendWorldTimeUpdate();
    };
    source.addTimeOfDay = [this](std::int64_t delta) {
        const std::int64_t next =
            ((overworldTimeOfDay_.load() + delta) % 24000 + 24000) % 24000;
        overworldTimeOfDay_ = next;
        sendWorldTimeUpdate();
    };
    source.getTimeOfDay = [this]() { return overworldTimeOfDay_.load(); };
    source.getWorldAge = [this]() { return worldAgeTicks_.load(); };
    source.addExperiencePoints = [this](float points) {
        addExperience(points);
    };
    source.addExperienceLevels = [this](int levels) {
        {
            std::lock_guard<std::mutex> lock(playerStateMutex_);
            experienceLevel_ = std::max(0, experienceLevel_ + levels);
        }
        sendExperienceUpdate();
    };
    source.getExperienceLevel = [this]() {
        std::lock_guard<std::mutex> lock(playerStateMutex_);
        return experienceLevel_;
    };
    source.getSeed = [this]() { return worldSeed_; };
    source.setBlockAt = [this](int x, int y, int z, const std::string& spec,
                               int mode) {
        return setBlockForCommand(x, y, z, spec, mode);
    };
    source.fillBlocks = [this](int x1, int y1, int z1, int x2, int y2, int z2,
                               const std::string& spec, int mode) {
        return fillBlocksForCommand(x1, y1, z1, x2, y2, z2, spec, mode);
    };
    source.setSpawnPoint = [this](int x, int y, int z) {
        std::lock_guard<std::mutex> lock(playerStateMutex_);
        saveSpawnX_ = x;
        saveSpawnY_ = y;
        saveSpawnZ_ = z;
    };
    networkHandler_->setCommandSource(source);
}




void IntegratedServer::handleEntityInteract(int entityId) {
    if (!networkHandler_) return;
    advanceAnimalsToNow();
    double playerX = 0.0, playerY = 0.0, playerZ = 0.0;
    ::world::Dimension playerDim;
    {
        std::lock_guard<std::mutex> lock(playerStateMutex_);
        playerX = playerX_; playerY = playerY_; playerZ = playerZ_;
        playerDim = playerDimension_;
    }
    const double reachSq = 8.0 * 8.0; // Java merchant reach ~4.5, generous here
    // Java BoatEntity.interact: right-click boards the boat (single
    // rider). Checked in its own lock scope — boardVehicle re-locks
    // animalsMutex_ internally, so it must run after this block.
    bool boardBoat = false;
    {
        std::lock_guard<std::mutex> lock(animalsMutex_);
        const auto found = animals_.find(entityId);
        util::Logger::info("[Boat] interact id=" + std::to_string(entityId) +
            " found=" + (found != animals_.end() ? "1" : "0") +
            (found != animals_.end() && found->second
                 ? " dead=" + std::to_string(found->second->isDead() ? 1 : 0) +
                   " dim=" + std::to_string(static_cast<int>(found->second->getDimension())) +
                   " boat=" + (dynamic_cast<const entity::BoatEntity*>(found->second.get()) ? "1" : "0") +
                   " pos=(" + std::to_string(found->second->getX()) + "," +
                   std::to_string(found->second->getY()) + "," +
                   std::to_string(found->second->getZ()) + ")"
                 : "") +
            " playerDim=" + std::to_string(static_cast<int>(playerDim)) +
            " playerPos=(" + std::to_string(playerX) + "," +
            std::to_string(playerY) + "," + std::to_string(playerZ) + ")");
        if (found != animals_.end() && found->second &&
            !found->second->isDead() &&
            found->second->getDimension() == playerDim &&
            dynamic_cast<const entity::BoatEntity*>(found->second.get())) {
            const auto dx = found->second->getX() - playerX;
            const double dy = found->second->getY() - playerY;
            const double dz = found->second->getZ() - playerZ;
            if (dx * dx + dy * dy + dz * dz <= reachSq) {
                const auto now = std::chrono::steady_clock::now();
                auto& last = boatInteractCooldown_[entityId];
                if (last.time_since_epoch().count() == 0 ||
                    now - last >= std::chrono::milliseconds(500)) {
                    last = now;
                    boardBoat = true;
                }
            }
        }
    }
    if (boardBoat) {
        boardVehicle(entityId);
        return;
    }
    {
        std::lock_guard<std::mutex> lock(animalsMutex_);
        const auto found = animals_.find(entityId);
        if (found == animals_.end() || !found->second ||
            found->second->isDead()) return;
        const auto* animal = found->second.get();
        if (animal->getDimension() != playerDim) return;
        const auto* type = animal->getType();
        if (!type || type->identifier != "minecraft:villager") return;
        const double dx = animal->getX() - playerX;
        const double dy = animal->getY() - playerY;
        const double dz = animal->getZ() - playerZ;
        if (dx * dx + dy * dy + dz * dz > reachSq) return;
        // The client sends INTERACT_AT then INTERACT for one right-click;
        // collapse them into a single merchant open like Java's interactAt
        // fallthrough.
        const auto now = std::chrono::steady_clock::now();
        auto& last = villagerInteractCooldown_[entityId];
        if (last.time_since_epoch().count() != 0 &&
            now - last < std::chrono::milliseconds(500)) return;
        last = now;
        // Java VillagerEntity.interactMob: an empty offer list (unemployed
        // "none" or nitwit) means sayNo() — the head-roll emote — and NO
        // merchant screen.
        auto& state = villagerTradeState(entityId, 0, 0, 0);
        if (village::generateOffers(state, entityId).empty()) {
            auto emote = std::make_shared<
                ::network::packet::s2c::play::EntityEmoteS2CPacket>();
            emote->entityId = entityId;
            emote->emote = "no";
            std::lock_guard<std::mutex> sendLock(networkSendMutex_);
            if (networkHandler_) networkHandler_->sendPacket(emote);
            return;
        }
        sendMerchantOffers(entityId, state);
    }
}

bool IntegratedServer::spawnBoatEntity(const std::string& boatType,
                                       double x, double y, double z,
                                       float yaw) {
    const int typeId = entity::EntityTypes::idForIdentifier("minecraft:boat");
    if (typeId < 0) return false;
    ::world::Dimension dimension;
    {
        std::lock_guard<std::mutex> lock(playerStateMutex_);
        dimension = playerDimension_;
    }
    // Java BoatItem.use: doesNotCollide(box.expand(-0.1)) gate.
    entity::BoatEntity probe(typeId, 0, x, y, z);
    if (!serverWorld_ || serverWorld_->collides(probe.getBoundingBox()))
        return false;

    std::int32_t entityId = 0;
    {
        std::lock_guard<std::mutex> lock(animalsMutex_);
        entityId = 2000000000;
        while (animals_.find(entityId) != animals_.end()) ++entityId;
        auto boat = std::make_shared<entity::BoatEntity>(
            typeId, entityId, x, y, z);
        boat->setBoatType(boatType);
        boat->setVariant(boatType);
        boat->setRotation(yaw, 0.0f);
        boat->setDimension(dimension);
        animals_.emplace(entityId, std::move(boat));
    }
    auto packet = std::make_shared<::network::packet::s2c::play::EntitySpawnS2CPacket>();
    packet->id = entityId;
    packet->x = x;
    packet->y = y;
    packet->z = z;
    packet->entityData = typeId;
    packet->dimension = static_cast<int>(dimension);
    packet->yaw = static_cast<int>(std::floor(yaw * 256.0f / 360.0f));
    {
        std::lock_guard<std::mutex> sendLock(networkSendMutex_);
        if (networkHandler_) networkHandler_->sendPacket(packet);
    }
    // Wood type -> entity texture (renderer reads the variant).
    auto variant = std::make_shared<::network::packet::s2c::play::EntityVariantS2CPacket>();
    variant->entityId = entityId;
    variant->variant = boatType;
    {
        std::lock_guard<std::mutex> sendLock(networkSendMutex_);
        if (networkHandler_) networkHandler_->sendPacket(variant);
    }
    return true;
}

bool IntegratedServer::spawnEndCrystal(int blockX, int blockY, int blockZ) {
    const int crystalType = entity::EntityTypes::idForIdentifier(
        "minecraft:ender_crystal");
    if (crystalType < 0) return false;
    ::world::Dimension dimension;
    {
        std::lock_guard<std::mutex> lock(playerStateMutex_);
        dimension = playerDimension_;
    }
    const double x = blockX + 0.5;
    const double y = static_cast<double>(blockY) + 1.0;
    const double z = blockZ + 0.5;
    // Java EndCrystalItem.useOnBlock: the 1x2x1 box above the clicked
    // block must be empty of entities.
    const Math::Box box(static_cast<double>(blockX),
                        static_cast<double>(blockY) + 1.0,
                        static_cast<double>(blockZ),
                        static_cast<double>(blockX) + 1.0,
                        static_cast<double>(blockY) + 3.0,
                        static_cast<double>(blockZ) + 1.0);
    {
        std::lock_guard<std::mutex> lock(animalsMutex_);
        for (const auto& [id, animal] : animals_) {
            if (!animal || animal->isDead() ||
                animal->getDimension() != dimension) continue;
            if (animal->getBoundingBox().intersects(box)) return false;
        }
        std::int32_t entityId = 2000000000;
        while (animals_.find(entityId) != animals_.end()) ++entityId;
        auto crystal = std::make_shared<entity::EndCrystalEntity>(
            crystalType, entityId, x, y, z);
        // Java: enderCrystalEntity.setShowBottom(false) for placed
        // crystals (spike crystals keep SHOW_BOTTOM).
        crystal->setShowBottom(false);
        crystal->setDimension(dimension);
        crystal->setPosition(x, y, z, 0.0f, 0.0f);
        animals_.emplace(entityId, std::move(crystal));
        auto packet = std::make_shared<
            ::network::packet::s2c::play::EntitySpawnS2CPacket>();
        packet->id = entityId;
        packet->x = x; packet->y = y; packet->z = z;
        packet->entityData = crystalType;
        packet->dimension = static_cast<int>(dimension);
        packet->showBottom = false;
        std::lock_guard<std::mutex> sendLock(networkSendMutex_);
        if (networkHandler_) networkHandler_->sendPacket(packet);
    }
    // Java: world.dimension instanceof TheEndDimension ->
    // enderDragonFight.respawnDragon().
    if (dimension == ::world::Dimension::End) tryRespawnDragon();
    return true;
}

void IntegratedServer::sendPassengersUpdate(
    std::int32_t vehicleId, const std::vector<std::int32_t>& passengerIds) {
    if (!networkHandler_) return;
    auto packet = std::make_shared<
        ::network::packet::s2c::play::SetPassengersS2CPacket>();
    packet->vehicleId = vehicleId;
    packet->passengerIds = passengerIds;
    std::lock_guard<std::mutex> sendLock(networkSendMutex_);
    networkHandler_->sendPacket(packet);
}

void IntegratedServer::boardVehicle(int entityId) {
    // Java Entity.startRiding: single-rider boat; the player id is 1.
    constexpr std::int32_t kPlayerEntityId = 1;
    ::world::Dimension playerDim;
    {
        std::lock_guard<std::mutex> plock(playerStateMutex_);
        if (playerVehicleId_ == entityId) return; // already aboard
        playerDim = playerDimension_;
    }
    entity::BoatEntity* boat = nullptr;
    {
        std::lock_guard<std::mutex> alock(animalsMutex_);
        const auto it = animals_.find(entityId);
        if (it == animals_.end() || !it->second || it->second->isDead()) {
            util::Logger::info("[Boat] boardVehicle id=" + std::to_string(entityId) + " missing/dead");
            return;
        }
        auto* candidate = dynamic_cast<entity::BoatEntity*>(it->second.get());
        if (!candidate || candidate->getDimension() != playerDim) {
            util::Logger::info("[Boat] boardVehicle id=" + std::to_string(entityId) + " not-boat/dim");
            return;
        }
        // Java BoatEntity.interact: one rider; a second right-click is a
        // no-op (dismount is sneak, not re-click).
        if (candidate->hasPassengers()) {
            util::Logger::info("[Boat] boardVehicle id=" + std::to_string(entityId) + " hasPassengers");
            return;
        }
        candidate->addPassenger(kPlayerEntityId);
        boat = candidate;
    }
    double sx = 0.0, sy = 0.0, sz = 0.0;
    if (boat) boat->getSeatPosition(sx, sy, sz);
    {
        std::lock_guard<std::mutex> plock(playerStateMutex_);
        playerVehicleId_ = entityId;
        playerX_ = sx;
        playerY_ = sy;
        playerZ_ = sz;
        lastVehicleX_ = boat ? boat->getX() : sx;
        lastVehicleY_ = boat ? boat->getY() : sy;
        lastVehicleZ_ = boat ? boat->getZ() : sz;
    }
    sendPassengersUpdate(entityId, {kPlayerEntityId});
}

void IntegratedServer::dismountVehicle() {
    constexpr std::int32_t kPlayerEntityId = 1;
    std::int32_t vehicleId = -1;
    {
        std::lock_guard<std::mutex> plock(playerStateMutex_);
        vehicleId = playerVehicleId_;
        playerVehicleId_ = -1;
    }
    if (vehicleId < 0) return;
    {
        std::lock_guard<std::mutex> alock(animalsMutex_);
        const auto it = animals_.find(vehicleId);
        if (it != animals_.end() && it->second) {
            if (auto* boat =
                    dynamic_cast<entity::BoatEntity*>(it->second.get()))
                boat->removePassenger(kPlayerEntityId);
        }
    }
    // Step the player off to the side like Java's dismount offset.
    {
        std::lock_guard<std::mutex> plock(playerStateMutex_);
        playerX_ += 1.0;
    }
    sendPassengersUpdate(-1, {});
}

void IntegratedServer::handleVehicleMove(double x, double y, double z,
                                         float yaw, float pitch) {
    std::int32_t vehicleId = -1;
    {
        std::lock_guard<std::mutex> plock(playerStateMutex_);
        vehicleId = playerVehicleId_;
    }
    if (vehicleId < 0) return;

    // Java onVehicleMove sanity: reject implausible jumps (>10 blocks per
    // packet vs the last accepted position) — boats can't teleport.
    {
        std::lock_guard<std::mutex> plock(playerStateMutex_);
        const double dx = x - lastVehicleX_;
        const double dy = y - lastVehicleY_;
        const double dz = z - lastVehicleZ_;
        if (dx * dx + dy * dy + dz * dz > 100.0) return;
        lastVehicleX_ = x;
        lastVehicleY_ = y;
        lastVehicleZ_ = z;
    }

    // Mutate under animalsMutex_ — the animal thread ticks the same
    // entity concurrently.
    double sx = 0.0, sy = 0.0, sz = 0.0;
    bool applied = false;
    {
        std::lock_guard<std::mutex> alock(animalsMutex_);
        const auto it = animals_.find(vehicleId);
        if (it != animals_.end() && it->second && !it->second->isDead()) {
            if (auto* boat =
                    dynamic_cast<entity::BoatEntity*>(it->second.get())) {
                boat->setPosition(x, y, z);
                boat->setRotation(yaw, pitch);
                boat->getSeatPosition(sx, sy, sz);
                applied = true;
            }
        }
    }
    if (!applied) {
        // Vehicle vanished — drop the riding state.
        {
            std::lock_guard<std::mutex> plock(playerStateMutex_);
            playerVehicleId_ = -1;
        }
        sendPassengersUpdate(-1, {});
        return;
    }
    // The player rides at the seat — keep the authoritative player
    // position (chunk streaming, vitals, respawn) in sync.
    {
        std::lock_guard<std::mutex> plock(playerStateMutex_);
        playerX_ = sx;
        playerY_ = sy;
        playerZ_ = sz;
        playerYaw_ = yaw;
        playerPitch_ = pitch;
    }
}

void IntegratedServer::handleBoatPaddleState(bool leftPaddling,
                                             bool rightPaddling) {
    std::int32_t vehicleId = -1;
    {
        std::lock_guard<std::mutex> plock(playerStateMutex_);
        vehicleId = playerVehicleId_;
    }
    if (vehicleId < 0) return;
    std::lock_guard<std::mutex> alock(animalsMutex_);
    const auto it = animals_.find(vehicleId);
    if (it != animals_.end() && it->second) {
        if (auto* boat =
                dynamic_cast<entity::BoatEntity*>(it->second.get()))
            boat->setPaddleMovings(leftPaddling, rightPaddling);
    }
}

void IntegratedServer::handlePlayerInput(float /*sideways*/, float /*forward*/,
                                         bool /*jumping*/, bool sneaking) {
    // Java onPlayerInput -> player.setSneaking; sneak while riding is the
    // dismount key (handled via the sneak callback too).
    if (sneaking) {
        std::int32_t vehicleId = -1;
        {
            std::lock_guard<std::mutex> plock(playerStateMutex_);
            vehicleId = playerVehicleId_;
        }
        if (vehicleId >= 0) dismountVehicle();
    }
}

} // namespace server
