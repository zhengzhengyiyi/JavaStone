#include "server/IntegratedServer.h"
#include "server/IntegratedServerInternal.h"
#include "server/IntegratedServerInternal.h"
#include "server/IntegratedServerInternal.h"
#include "entity/EntityType.h"
#include "entity/BoatEntity.h"
#include "entity/HorseEntity.h"
#include "util/text/TextPackage.h"
#include "entity/EndCrystalEntity.h"
#include "entity/ItemFrameEntity.h"
#include "entity/FireballEntity.h"
#include "enchantment/Enchantment.h"
#include "item/Item.h"
#include "item/FoodItem.h"
#include "item/PotionBrewing.h"
#include "item/PotionUtil.h"
#include "util/Logger.h"
#include "server/command/LocateCommand.h"
#include "server/command/BlockNames.h"
#include "server/command/CommandSyntaxException.h"
#include "server/command/EntitySelectorReader.h"
#include "server/advancement/AdvancementManager.h"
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
#include "network/packet/ChatMessageS2CPacket.h"
#include "network/packet/TitleS2CPacket.h"
#include "network/packet/OpenChestS2CPacket.h"
#include "network/packet/OpenCraftingTableS2CPacket.h"
#include "network/packet/OpenEnchantingTableS2CPacket.h"
#include "network/packet/OpenWrittenBookS2CPacket.h"
#include "network/packet/CooldownUpdateS2CPacket.h"
#include "network/packet/CraftingResultS2CPacket.h"
#include "network/packet/OpenMerchantS2CPacket.h"
#include "network/packet/ExperienceBarUpdateS2CPacket.h"
#include "network/packet/EntityVariantS2CPacket.h"
#include "network/packet/ItemFrameUpdateS2CPacket.h"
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
#include <optional>
#include <thread>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

using namespace ::network::packet::s2c::play;

namespace server {
namespace {

// Java SpreadPlayersCommand.Pile: a candidate landing spot relaxed until
// it sits at least spreadDistance from every other pile.
struct SpreadPile {
    double x = 0.0;
    double z = 0.0;

    double getDistance(const SpreadPile& other) const {
        const double dx = x - other.x;
        const double dz = z - other.z;
        return std::sqrt(dx * dx + dz * dz);
    }

    void normalize() {
        const double len = absolute();
        if (len > 0.0) { x /= len; z /= len; }
    }

    double absolute() const { return std::sqrt(x * x + z * z); }

    void subtract(const SpreadPile& other) { x -= other.x; z -= other.z; }

    bool clamp(double minX, double minZ, double maxX, double maxZ) {
        bool clamped = false;
        if (x < minX) { x = minX; clamped = true; }
        else if (x > maxX) { x = maxX; clamped = true; }
        if (z < minZ) { z = minZ; clamped = true; }
        else if (z > maxZ) { z = maxZ; clamped = true; }
        return clamped;
    }

    static bool isAirBlock(server::world::ServerWorld& world, int x, int y, int z) {
        const auto& def = block::Blocks::fromRawId(world.getBlock(x, y, z));
        return def.name == "minecraft:air" ||
               def.name == "minecraft:cave_air" ||
               def.name == "minecraft:void_air";
    }

    // Java Pile.getY: scans down from maxHeight for the first
    // air/air/solid transition (standing surface).
    int getY(server::world::ServerWorld& world, int maxHeight) const {
        const int bx = static_cast<int>(std::floor(x));
        const int bz = static_cast<int>(std::floor(z));
        for (int y = maxHeight - 1; y >= 0; --y) {
            if (!isAirBlock(world, bx, y, bz) &&
                isAirBlock(world, bx, y + 1, bz) &&
                isAirBlock(world, bx, y + 2, bz)) {
                return y + 1;
            }
        }
        return maxHeight + 1;
    }

    // Java Pile.isSafe: the block under the landing spot must be below
    // maxHeight and neither liquid nor fire.
    bool isSafe(server::world::ServerWorld& world, int maxHeight) const {
        const int y = getY(world, maxHeight) - 1;
        if (y >= maxHeight) return false;
        const int bx = static_cast<int>(std::floor(x));
        const int bz = static_cast<int>(std::floor(z));
        const auto& def =
            block::Blocks::fromRawId(world.getBlock(bx, y, bz));
        return !def.fluid && def.name != "minecraft:fire" &&
               def.name != "minecraft:soul_fire";
    }

    void setPileLocation(std::mt19937& rng,
                         double minX, double minZ, double maxX, double maxZ) {
        std::uniform_real_distribution<double> distX(minX, maxX);
        std::uniform_real_distribution<double> distZ(minZ, maxZ);
        x = distX(rng);
        z = distZ(rng);
    }
};

// Flattens a Java text-component JSON string into §-formatted text for
// the plain-message channel. Non-JSON input passes through unchanged.
std::string flattenTextComponent(const std::string& json) {
    if (json.empty() || json.front() != '{') return json;
    try {
        auto text = Texts::Text::Serializer::fromJson(json);
        if (text) return text->asFormattedString();
    } catch (...) {
    }
    return json;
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
    // Java tryBreakBlock: world.removeBlock must succeed before
    // afterBreak drops loot — in debug worlds setBlockState is rejected,
    // so nothing drops and the block stays in place.
    if (serverWorld_->setBlock(packet.blockX, packet.blockY, packet.blockZ, 0)) {
        // Java Block.afterBreak -> player.addExhaustion(0.005f) —
        // invulnerable (creative/spectator) players accumulate nothing.
        addPlayerExhaustion(0.005f);
        // Java: breaking a block rolls its loot table and spawns item
        // entities. Creative/spectator players don't collect drops.
        if (saveGameMode_ != "creative" && saveGameMode_ != "spectator") {
            inventory::ItemStack held;
            {
                std::lock_guard<std::mutex> lock(inventoryMutex_);
                held = playerInventory_.main[playerInventory_.getSelectedSlot()];
            }
            dropBlockLoot(targetId, packet.blockX + 0.5, packet.blockY + 0.5,
                          packet.blockZ + 0.5, &held);
        }
        sendBlockUpdate(packet.blockX, packet.blockY, packet.blockZ, 0, playerDimension_);
        // Java WorldEventS2CPacket 2001: block-break crack particles.
        sendWorldEvent(2001, packet.blockX, packet.blockY, packet.blockZ,
                       static_cast<int>(targetId), playerDimension_);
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
                // Debug worlds reject every write — only broadcast the
                // new state when the write actually landed.
                if (serverWorld_->setBlock(x, y, z, next))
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
        // Java HopperBlock.activate -> HopperBlockEntity container (5
        // slots, Registry.CONTAINER "hopper").
        if (doorName == "minecraft:hopper") {
            openHopper(playerDimension_, packet.blockX, packet.blockY,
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
        // Java RespawnAnchorBlock: glowstone charges 0..4. In the Nether,
        // a charged anchor sets the respawn point; in the Overworld/End,
        // it detonates like Java's bad respawn point block.
        if (doorName == "minecraft:respawn_anchor") {
            const std::string key = block::Blocks::stateKeyOf(
                static_cast<block::BlockId>(doorId));
            int charges = 0;
            std::size_t chargePos = key.find("charges=");
            if (chargePos != std::string::npos) {
                try { charges = std::stoi(key.substr(chargePos + 8)); }
                catch (...) { charges = 0; }
            }

            // Desired server behavior: glowstone can charge an anchor in any
            // dimension. Dimension rules apply when the anchor is USED, not
            // when it is charged.

            inventory::ItemStack held;
            {
                std::lock_guard<std::mutex> lock(inventoryMutex_);
                held = packet.hand == 1
                    ? playerInventory_.offHand[0]
                    : playerInventory_.getMainHandStack();
            }
            const auto* heldDef = held.isEmpty()
                ? nullptr : inventory::ItemRegistry::byId(held.item);
            if (heldDef && heldDef->identifier == "minecraft:glowstone" && charges < 4) {
                std::unordered_map<std::string, std::string> props;
                props["charges"] = std::to_string(charges + 1);
                const std::uint16_t next = static_cast<std::uint16_t>(
                    block::Blocks::stateId(doorName, props));
                if (serverWorld_->setBlock(packet.blockX, packet.blockY,
                                           packet.blockZ, next))
                    sendBlockUpdate(packet.blockX, packet.blockY, packet.blockZ,
                                    next, playerDimension_);

                if (!(networkHandler_ && networkHandler_->gameModeId() == 1)) {
                    {
                        std::lock_guard<std::mutex> lock(inventoryMutex_);
                        inventory::ItemStack updated = held;
                        --updated.count;
                        if (updated.count <= 0) updated = inventory::ItemStack{};
                        if (packet.hand == 1)
                            playerInventory_.offHand[0] = updated;
                        else
                            playerInventory_.setStack(selectedSlot, updated);
                    }
                    // sendInventorySync() locks inventoryMutex_ itself;
                    // call it only after the update scope has released it.
                    sendInventorySync();
                }
                return;
            }

            if (playerDimension_ == ::world::Dimension::Nether) {
                if (charges > 0) {
                    std::lock_guard<std::mutex> lock(playerStateMutex_);
                    saveSpawnX_ = packet.blockX;
                    saveSpawnY_ = packet.blockY + 1;
                    saveSpawnZ_ = packet.blockZ;
                    anchorRespawnValid_ = true;
                    anchorRespawnX_ = packet.blockX;
                    anchorRespawnY_ = packet.blockY;
                    anchorRespawnZ_ = packet.blockZ;
                }
                return;
            }

            // Java RespawnAnchorBlock: charge=0 in an invalid dimension does
            // not explode. Only charged anchors explode on use.
            if (charges > 0) {
                const std::uint16_t liveId = serverWorld_->getBlock(
                    packet.blockX, packet.blockY, packet.blockZ);
                if (block::Blocks::fromRawId(liveId).name != doorName)
                    return;
                const std::string liveKey = block::Blocks::stateKeyOf(
                    static_cast<block::BlockId>(liveId));
                int liveCharges = 0;
                const std::size_t livePos = liveKey.find("charges=");
                if (livePos != std::string::npos) {
                    try { liveCharges = std::stoi(liveKey.substr(livePos + 8)); }
                    catch (...) { liveCharges = 0; }
                }
                if (liveCharges <= 0) return;

                const std::string blastKey =
                    std::to_string(static_cast<int>(playerDimension_)) + ":" +
                    std::to_string(packet.blockX) + ":" +
                    std::to_string(packet.blockY) + ":" +
                    std::to_string(packet.blockZ);
                {
                    std::lock_guard<std::mutex> lock(playerStateMutex_);
                    if (!explodingRespawnAnchors_.insert(blastKey).second)
                        return;
                    anchorRespawnValid_ = false;
                    anchorRespawnX_ = 0;
                    anchorRespawnY_ = 0;
                    anchorRespawnZ_ = 0;
                }

                if (serverWorld_->setBlock(packet.blockX, packet.blockY,
                                           packet.blockZ, 0))
                    sendBlockUpdate(packet.blockX, packet.blockY, packet.blockZ,
                                    0, playerDimension_);
                explodeAt(packet.blockX + 0.5, packet.blockY + 0.5,
                          packet.blockZ + 0.5, 5.0f);

                {
                    std::lock_guard<std::mutex> lock(playerStateMutex_);
                    explodingRespawnAnchors_.erase(blastKey);
                }
            }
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

            if (serverWorld_->setBlock(packet.blockX, packet.blockY,
                                       packet.blockZ, 0))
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
        context.invulnerable = playerAbilities_.invulnerable;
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
    context.throwItemEntity = [this](const std::string& kind) {
        return throwItemEntity(kind);
    };
    context.applyPotionType = [this](const inventory::ItemStack& stack) {
        std::string msg;
        for (const auto& g : item::potionEffectsForStack(stack))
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
        context.invulnerable = playerAbilities_.invulnerable;
        context.creative = networkHandler_ && networkHandler_->gameModeId() == 1;
        context.fallFlying = playerFallFlying_;
        context.weatherRaining = weatherRaining_;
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
    context.throwItemEntity = [this](const std::string& kind) {
        return throwItemEntity(kind);
    };
    context.applyPotionType = [this](const inventory::ItemStack& stack) {
        std::string msg;
        for (const auto& g : item::potionEffectsForStack(stack))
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
            // Java ItemCooldownManager.set(item, durationTicks).
            setItemCooldown(stack.item, cdTicks);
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
    // Java LivingEntity.travel: falls in fluids never reach Entity.fall(),
    // so fallDistance must not grow while the player is in or on water —
    // swimming down, sinking, or riding boat waves would otherwise bank
    // "fall damage" that lands the moment they climb out. Boat passengers
    // hover ~0.5-1.5 above the surface, so probe a few depths below feet.
    auto blockIsWater = [this](double wx, double wy, double wz) {
        if (!serverWorld_) return false;
        const std::uint16_t id = serverWorld_->getBlock(
            static_cast<int>(std::floor(wx)), static_cast<int>(std::floor(wy)),
            static_cast<int>(std::floor(wz)));
        const auto& def = block::Blocks::fromRawId(id);
        return def.fluid && def.name.find("water") != std::string::npos;
    };
    auto nearWater = [&](double wx, double wy, double wz) {
        return blockIsWater(wx, wy, wz) || blockIsWater(wx, wy + 1.0, wz) ||
               blockIsWater(wx, wy - 0.6, wz) || blockIsWater(wx, wy - 1.6, wz);
    };
    if (!onGround) {
        if (y < oldY) {
            // Java LivingEntity.travel: LEVITATION zeroes fallDistance
            // every tick just like SLOW_FALLING.
            if (slowFalling || levitating) fallDistance_ = 0.0;
            else if (!nearWater(x, y, z))
                fallDistance_ += oldY - y;
        }
    } else if (fallDistance_ > 0.0) {
        const double fall = fallDistance_;
        fallDistance_ = 0.0;
        // Java LivingEntity.causeFallDamage: no fall damage in water —
        // check feet AND head so climbing out of water (feet on ground,
        // torso still wet) doesn't take damage either.
        bool inWater = blockIsWater(x, y, z) || blockIsWater(x, y + 1.0, z);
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

    // Update command source — /locate and friends resolve structures in
    // the player's current dimension, which may carry its own seed.
    server::command::CommandSource source;
    source.worldSeed = seedForDimension(playerDimension_);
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
    source.teleportEntities = [this](const std::string& selector,
                                     double x, double y, double z,
                                     std::optional<float> yaw,
                                     std::optional<float> pitch) -> int {
        // Java TeleportCommand -> EntityArgumentType.entities(): every
        // match moves; players go through the position-look packet,
        // animals/items get a plain setPosition. Rotation is per-entity
        // unless overridden.
        const ResolvedSelector resolved = resolveSelectorEntities(selector);
        if (!resolved.ok) return -1;
        float selfYaw = 0.0f, selfPitch = 0.0f;
        {
            std::lock_guard<std::mutex> lock(playerStateMutex_);
            selfYaw = playerYaw_;
            selfPitch = playerPitch_;
        }
        int moved = 0;
        for (const auto& e : resolved.entities) {
            const float useYaw =
                yaw.value_or(e.isPlayer ? selfYaw : e.yaw);
            const float usePitch =
                pitch.value_or(e.isPlayer ? selfPitch : e.pitch);
            if (e.isPlayer) {
                {
                    std::lock_guard<std::mutex> lock(playerStateMutex_);
                    playerX_ = x; playerY_ = y; playerZ_ = z;
                    playerYaw_ = useYaw; playerPitch_ = usePitch;
                }
                auto packet = std::make_shared<
                    ::network::packet::s2c::play::
                        PlayerPositionLookS2CPacket>();
                packet->x = x; packet->y = y; packet->z = z;
                packet->yaw = useYaw; packet->pitch = usePitch;
                packet->teleportId = armTeleportConfirm();
                {
                    std::lock_guard<std::mutex> sendLock(networkSendMutex_);
                    if (networkHandler_) networkHandler_->sendPacket(packet);
                }
                lastStreamChunkX_ = static_cast<int>(std::floor(x / 16.0));
                lastStreamChunkZ_ = static_cast<int>(std::floor(z / 16.0));
                requestChunksAroundPlayer(x, z, lastViewDistance_);
                ++moved;
                continue;
            }
            if (e.id < kDroppedItemIdBase) {
                std::lock_guard<std::mutex> lock(animalsMutex_);
                auto it = animals_.find(e.id);
                if (it != animals_.end() && it->second &&
                    !it->second->isDead()) {
                    it->second->setPosition(x, y, z, useYaw, usePitch);
                    it->second->resetMotion();  // Java teleport stops momentum
                    ++moved;
                }
            } else {
                std::lock_guard<std::mutex> lock(droppedItemsMutex_);
                for (auto& entry : droppedItems_) {
                    if (entry.item && entry.item->getId() == e.id &&
                        static_cast<int>(entry.dimension) == e.dimension) {
                        entry.item->setPosition(x, y, z);
                        ++moved;
                        break;
                    }
                }
            }
        }
        return moved;
    };
    source.killEntities = [this](const std::string& selector) -> int {
        // Java KillCommand -> EntityArgumentType.entities(): the full
        // selector grammar (@p/@a/@r/@s/@e[...], name, uuid).
        const ResolvedSelector resolved = resolveSelectorEntities(selector);
        if (!resolved.ok) return -1;
        int killed = 0;
        std::vector<int> killedItemIds;
        bool playerMatched = false;
        {
            std::lock_guard<std::mutex> lock(animalsMutex_);
            for (const auto& e : resolved.entities) {
                if (e.isPlayer) {
                    playerMatched = true;
                    continue;
                }
                if (e.id >= kDroppedItemIdBase) continue; // items below
                auto it = animals_.find(e.id);
                if (it != animals_.end() && it->second &&
                    !it->second->isDead()) {
                    it->second->damage(1000.0f);
                    ++killed;
                }
            }
        }
        {
            std::lock_guard<std::mutex> lock(droppedItemsMutex_);
            for (auto it = droppedItems_.begin();
                 it != droppedItems_.end();) {
                const bool match =
                    std::any_of(resolved.entities.begin(),
                                resolved.entities.end(),
                                [&](const server::command::SelectorEntity& e) {
                                    return !e.isPlayer &&
                                        e.id >= kDroppedItemIdBase &&
                                        e.id == it->item->getId() &&
                                        e.dimension ==
                                            static_cast<int>(it->dimension);
                                });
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
        if (playerMatched) {
            // Java /kill @a kills the executor too.
            killPlayer();
            ++killed;
        }
        return killed;
    };
    // Java DamageCommand: /damage <target> <amount> — entity targets share
    // the killEntities selector; player targets go through damagePlayer.
    source.damageEntities = [this](const std::string& selector,
                                   float amount) -> int {
        const ResolvedSelector resolved = resolveSelectorEntities(selector);
        if (!resolved.ok) return -1;
        int damaged = 0;
        bool playerMatched = false;
        {
            std::lock_guard<std::mutex> lock(animalsMutex_);
            for (const auto& e : resolved.entities) {
                if (e.isPlayer) {
                    playerMatched = true;
                    continue;
                }
                if (e.id >= kDroppedItemIdBase) continue;
                auto it = animals_.find(e.id);
                if (it != animals_.end() && it->second &&
                    !it->second->isDead()) {
                    it->second->damage(amount);
                    ++damaged;
                }
            }
        }
        if (playerMatched) {
            {
                std::lock_guard<std::mutex> lock(playerStateMutex_);
                damagePlayerLocked(amount, true, true,
                                   PlayerDamageKind::kGeneric);
            }
            ++damaged;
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
    // Java EffectCommand -> EntityArgumentType.entities(): every living
    // match (player + animals) is affected; non-living matches (dropped
    // items) are skipped like Java's `instanceof LivingEntity` check.
    source.giveEffectEntities = [this](const std::string& selector,
                                       effect::Id id, int amplifier,
                                       int durationTicks) -> int {
        const ResolvedSelector resolved = resolveSelectorEntities(selector);
        if (!resolved.ok) return -1;
        int applied = 0;
        bool playerMatched = false;
        {
            std::lock_guard<std::mutex> lock(animalsMutex_);
            for (const auto& e : resolved.entities) {
                if (e.isPlayer) {
                    playerMatched = true;
                    continue;
                }
                if (e.id >= kDroppedItemIdBase) continue;
                auto it = animals_.find(e.id);
                if (it != animals_.end() && it->second &&
                    !it->second->isDead() &&
                    it->second->applyMobEffect(id, amplifier,
                                               durationTicks)) {
                    ++applied;
                }
            }
        }
        if (playerMatched) {
            std::string msg;
            if (applyPlayerEffect(id, amplifier, durationTicks, msg))
                ++applied;
        }
        return applied;
    };
    source.clearEffectEntities = [this](const std::string& selector,
                                        std::optional<effect::Id> id) -> int {
        const ResolvedSelector resolved = resolveSelectorEntities(selector);
        if (!resolved.ok) return -1;
        int cleared = 0;
        bool playerMatched = false;
        {
            std::lock_guard<std::mutex> lock(animalsMutex_);
            for (const auto& e : resolved.entities) {
                if (e.isPlayer) {
                    playerMatched = true;
                    continue;
                }
                if (e.id >= kDroppedItemIdBase) continue;
                auto it = animals_.find(e.id);
                if (it == animals_.end() || !it->second ||
                    it->second->isDead())
                    continue;
                const bool removed = id.has_value()
                    ? it->second->removeMobEffect(*id)
                    : it->second->clearMobEffects();
                if (removed) ++cleared;
            }
        }
        if (playerMatched) {
            bool removed = false;
            {
                std::lock_guard<std::mutex> lock(playerStateMutex_);
                if (id.has_value()) {
                    removed = effect::clear(playerEffects_, *id);
                } else {
                    removed = !playerEffects_.empty();
                    playerEffects_.clear();
                }
                if (removed) effectsDirty_ = true;
            }
            if (removed) {
                effectsDirty_ = false;
                fireAdvancements("effects_changed", advancementContext());
                sendEffectsUpdate();
                ++cleared;
            }
        }
        return cleared;
    };
    // Java TellRawCommand: the raw text-component JSON goes to each
    // players() match as a chat message; the flattened §-string fills
    // the plain-text channel.
    source.tellRawPlayers = [this](const std::string& selector,
                                   const std::string& json) -> int {
        const ResolvedSelector resolved =
            resolveSelectorEntities(selector, true);
        if (!resolved.ok) return -1;
        int sent = 0;
        for (const auto& e : resolved.entities) {
            if (!e.isPlayer) continue;
            auto packet =
                std::make_shared<::network::packet::s2c::play::
                                 ChatMessageS2CPacket>();
            packet->componentJson = json;
            packet->message = flattenTextComponent(json);
            packet->type = 0;
            {
                std::lock_guard<std::mutex> sendLock(networkSendMutex_);
                if (networkHandler_) networkHandler_->sendPacket(packet);
            }
            ++sent;
        }
        return sent;
    };
    // Java TitleCommand: TitleS2CPacket to each players() match.
    source.titlePlayers = [this](const std::string& selector, int action,
                                 const std::string& title, int fadeIn,
                                 int stay, int fadeOut) -> int {
        const ResolvedSelector resolved =
            resolveSelectorEntities(selector, true);
        if (!resolved.ok) return -1;
        int sent = 0;
        for (const auto& e : resolved.entities) {
            if (!e.isPlayer) continue;
            auto packet =
                std::make_shared<::network::packet::s2c::play::
                                 TitleS2CPacket>();
            packet->action = action;
            packet->title = action <= ::network::packet::s2c::play::
                                      TitleS2CPacket::ACTIONBAR
                ? flattenTextComponent(title) : std::string();
            packet->fadeInTicks = fadeIn;
            packet->stayTicks = stay;
            packet->fadeOutTicks = fadeOut;
            {
                std::lock_guard<std::mutex> sendLock(networkSendMutex_);
                if (networkHandler_) networkHandler_->sendPacket(packet);
            }
            ++sent;
        }
        return sent;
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
    // Java ExperienceCommand: add/set/query over players() targets.
    // unit 0=points 1=levels -1=query; set replaces the value.
    source.xpCommand = [this](const std::string& target, int amount,
                              int unit, bool set) -> int {
        const ResolvedSelector resolved =
            resolveSelectorEntities(target, true);
        if (!resolved.ok) return -1;
        int applied = 0;
        int queryValue = -1;
        for (const auto& e : resolved.entities) {
            if (!e.isPlayer) continue;
            if (unit >= 2) {
                // Java xp query: levels -> experienceLevel, points ->
                // floor(progress * nextLevelExperience).
                std::lock_guard<std::mutex> lock(playerStateMutex_);
                if (unit == 3) {
                    queryValue = experienceLevel_;
                } else {
                    queryValue = static_cast<int>(std::floor(
                        experienceProgress_ *
                        static_cast<float>(
                            nextLevelExperience(experienceLevel_))));
                }
                ++applied;
                continue;
            }
            if (unit == 1) {
                if (set) {
                    std::lock_guard<std::mutex> lock(playerStateMutex_);
                    experienceLevel_ = std::max(0, amount);
                    experienceProgress_ = 0.0f;
                    sendExperienceUpdate();
                } else {
                    addExperienceLevels(amount);
                }
            } else {
                if (set) {
                    // Java setExperiencePoints: progress within the
                    // current level; fails at/above nextLevelExperience.
                    std::lock_guard<std::mutex> lock(playerStateMutex_);
                    const int next = nextLevelExperience(experienceLevel_);
                    if (amount >= next) {
                        // Java SET_POINT_INVALID_EXCEPTION — every
                        // target failed the setter.
                        return applied == 0 ? -2 : applied;
                    }
                    experienceProgress_ =
                        static_cast<float>(amount) /
                        static_cast<float>(next);
                    sendExperienceUpdate();
                } else {
                    addExperience(static_cast<float>(amount));
                }
            }
            ++applied;
        }
        return unit >= 2 ? queryValue : applied;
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
    source.cloneBlocks = [this](int x1, int y1, int z1, int x2, int y2,
                                int z2, int destX, int destY, int destZ,
                                int filterMode,
                                const std::string& filterSpec,
                                int overlapMode) {
        return cloneBlocksForCommand(x1, y1, z1, x2, y2, z2,
                                     destX, destY, destZ, filterMode,
                                     filterSpec, overlapMode);
    };
    source.spreadPlayers = [this](double cx, double cz,
                                  float spreadDistance, float maxRange,
                                  int maxHeight, bool respectTeams,
                                  const std::string& targets) {
        return spreadPlayersForCommand(cx, cz, spreadDistance, maxRange,
                                       maxHeight, respectTeams, targets);
    };
    source.replaceBlockItem = [this](int x, int y, int z, int slot,
                                     int itemId, int count) {
        return replaceBlockItemForCommand(x, y, z, slot, itemId, count);
    };
    source.setWeather = [this](bool raining, bool thundering,
                               std::int64_t clearAfterTicks) {
        setWeatherForCommand(raining, thundering, clearAfterTicks);
    };
    source.setDefaultGameMode = [this](int gameModeId) {
        setDefaultGameModeForCommand(gameModeId);
    };
    source.bossBarCommand = [this](int op, const std::string& barId,
                                   const std::string& text, int number,
                                   int color, int style, bool flag,
                                   const std::string& players) {
        return bossBarForCommand(op, barId, text, number, color, style,
                                 flag, players);
    };
    source.advancementCommand = [this](const std::string& action,
                                       const std::string& targets,
                                       const std::string& spec,
                                       const std::string& criterion) {
        return advancementForCommand(action, spec, criterion);
    };
    source.lootCommand = [this](const std::string& mode,
                                const std::string& target,
                                const std::string& table, double x, double y,
                                double z) {
        return lootForCommand(mode, target, table, x, y, z);
    };
    source.recipeCommand = [this](const std::string& action,
                                  const std::string& target,
                                  const std::vector<std::string>& ids) {
        return recipeForCommand(action, target, ids);
    };
    source.saveAllWorld = [this]() { return saveAllWorldForCommand(); };
    source.setAutosaveEnabled = [this](bool enabled) {
        setAutosaveEnabledForCommand(enabled);
    };
    source.setIdleTimeout = [this](int minutes) {
        setIdleTimeoutForCommand(minutes);
    };
    // Java EntityArgumentType.players()/entities() for every command that
    // takes a target: full selector grammar resolved against the live
    // world snapshot.
    source.resolveSelector = [this](const std::string& selector,
                                    bool playersOnly) {
        server::command::SelectorResult out;
        const ResolvedSelector resolved =
            resolveSelectorEntities(selector, playersOnly);
        out.ok = resolved.ok;
        out.matched = resolved.ok && !resolved.entities.empty();
        out.errorKey = resolved.errorKey;
        out.entities = std::move(resolved.entities);
        return out;
    };
    networkHandler_->setCommandSource(source);
}



server::IntegratedServer::ResolvedSelector
IntegratedServer::resolveSelectorEntities(const std::string& selector,
                                          bool playersOnly) {
    ResolvedSelector out;
    server::command::SelectorContext ctx;
    // Singleplayer host is opped — Java cheats-enabled worlds grant the
    // integrated player permission level 4 (selectors need level 2).
    ctx.permissionLevel = 4;

    ::world::Dimension dim = ::world::Dimension::Overworld;
    double px = 0.0, py = 0.0, pz = 0.0;
    float pyaw = 0.0f, ppitch = 0.0f;
    int xpLevel = 0;
    std::string gameMode = "survival";
    {
        std::lock_guard<std::mutex> lock(playerStateMutex_);
        dim = playerDimension_;
        px = playerX_; py = playerY_; pz = playerZ_;
        pyaw = playerYaw_; ppitch = playerPitch_;
        xpLevel = experienceLevel_;
        gameMode = saveGameMode_;
    }
    ctx.senderDimension = static_cast<int>(dim);

    // Java gamemode ids: 0 survival, 1 creative, 2 adventure, 3 spectator.
    static const std::map<std::string, int> kGameModes = {
        {"survival", 0}, {"creative", 1}, {"adventure", 2},
        {"spectator", 3}};
    const auto gmIt = kGameModes.find(gameMode);

    // The player is a world entity in Java — include it in the candidate
    // set so @e[@a]-style selectors see it, and mirror it as the sender.
    server::command::SelectorEntity player;
    player.id = -1;
    player.isPlayer = true;
    player.isLiving = true;
    player.alive = true;
    player.name = networkHandler_ ? networkHandler_->playerName()
                                  : std::string();
    player.typeId = "minecraft:player";
    player.x = px; player.y = py; player.z = pz;
    player.yaw = pyaw; player.pitch = ppitch;
    player.gameMode = gmIt == kGameModes.end() ? -1 : gmIt->second;
    player.experienceLevel = xpLevel;
    player.dimension = ctx.senderDimension;
    player.width = 0.6f;
    player.height = 1.8f;
    ctx.hasSender = !player.name.empty();
    ctx.sender = player;
    ctx.entities.push_back(player);

    {
        std::lock_guard<std::mutex> lock(animalsMutex_);
        for (const auto& [id, animal] : animals_) {
            if (!animal || animal->isDead()) continue;
            server::command::SelectorEntity e;
            e.id = id;
            e.isLiving = true;
            e.alive = true;
            const auto* def = entity::EntityTypes::byId(animal->getTypeId());
            e.typeId = def ? def->identifier : std::string();
            e.name = def ? def->displayName : std::string();
            e.x = animal->getX(); e.y = animal->getY(); e.z = animal->getZ();
            e.yaw = animal->getYaw(); e.pitch = animal->getPitch();
            e.dimension = static_cast<int>(animal->getDimension());
            e.width = 0.6f;
            e.height = static_cast<float>(animal->getHeight());
            ctx.entities.push_back(std::move(e));
        }
    }
    {
        std::lock_guard<std::mutex> lock(droppedItemsMutex_);
        for (const auto& entry : droppedItems_) {
            if (!entry.item) continue;
            server::command::SelectorEntity e;
            e.id = entry.item->getId();
            e.isLiving = false;   // Java ItemEntity is not a LivingEntity
            e.alive = true;
            e.typeId = "minecraft:item";
            e.x = entry.item->getX(); e.y = entry.item->getY();
            e.z = entry.item->getZ();
            e.yaw = entry.item->getYaw(); e.pitch = entry.item->getPitch();
            e.dimension = static_cast<int>(entry.dimension);
            e.width = 0.25f;
            e.height = 0.25f;
            ctx.entities.push_back(std::move(e));
        }
    }

    // Java playerManager.getPlayer(name): exact-name lookup over players.
    ctx.findPlayerByName = [&ctx](const std::string& name)
        -> const server::command::SelectorEntity* {
        for (const auto& e : ctx.entities) {
            if (e.isPlayer && e.name == name) return &e;
        }
        return nullptr;
    };
    // Entities carry no UUIDs in our model — uuid= targets never resolve.
    ctx.findEntityByUuid = [](const std::string&)
        -> const server::command::SelectorEntity* { return nullptr; };
    ctx.advancementExists = [](const std::string& id) {
        return server::advancement::AdvancementManager::find(id) != nullptr;
    };
    ctx.advancementIsDone = [this](const server::command::SelectorEntity&,
                                   const std::string& id) {
        std::lock_guard<std::recursive_mutex> lock(advancementsMutex_);
        return advancements_.isDone(id);
    };
    ctx.advancementCriterionObtained =
        [this](const server::command::SelectorEntity&,
               const std::string& id, const std::string& criterion)
        -> std::optional<bool> {
        std::lock_guard<std::recursive_mutex> lock(advancementsMutex_);
        return advancements_.criterionObtained(id, criterion);
    };

    try {
        server::command::StringReader reader(selector);
        server::command::EntitySelectorReader parser(reader);
        const server::command::EntitySelector sel = parser.read();
        const std::string denied = sel.checkSourcePermission(ctx);
        if (!denied.empty()) {
            out.errorKey = denied;
            out.errorInput = selector;
            return out;
        }
        // Java EntityArgumentType.players() parse check: a selector that
        // includes non-players (@e, @e[type=...]) is rejected outright —
        // "Only players may be affected" — rather than resolving empty.
        if (playersOnly && sel.includesNonPlayers() &&
            !sel.isSenderOnly()) {
            out.errorKey = "argument.entity.selector.not_allowed";
            out.errorInput = selector;
            return out;
        }
        // Java EntityArgumentType: players() -> getPlayers, entities()
        // -> getEntities (includesNonPlayers routes internally).
        const auto matched = playersOnly ? sel.getPlayers(ctx)
                                       : sel.getEntities(ctx);
        for (const auto* e : matched) {
            out.entities.push_back(*e);
        }
        out.ok = true;
    } catch (const server::command::CommandSyntaxException& e) {
        out.errorKey = e.key();
        out.errorInput = e.input();
        out.errorArg = e.arg();
    }
    return out;
}

server::command::CommandResult IntegratedServer::spreadPlayersForCommand(
    double centerX, double centerZ, float spreadDistance,
    float maxRange, int maxHeight, bool respectTeams,
    const std::string& targets) {
    // Java SpreadPlayersCommand: collect the matched entities, relax
    // "piles" inside the maxRange box until neighbours sit at least
    // spreadDistance apart, then teleport each entity onto its pile.
    ::world::Dimension dim;
    double playerX = 0.0, playerY = 0.0, playerZ = 0.0;
    float playerYaw = 0.0f, playerPitch = 0.0f;
    {
        std::lock_guard<std::mutex> lock(playerStateMutex_);
        dim = playerDimension_;
        playerX = playerX_;
        playerY = playerY_;
        playerZ = playerZ_;
        playerYaw = playerYaw_;
        playerPitch = playerPitch_;
    }
    world::ServerWorld* world = worldFor(dim);
    if (!world) return {false, "Spreadplayers requires a world."};

    // Java SpreadPlayersCommand -> EntityArgumentType.entities(): the
    // full selector grammar; matches may include the player, animals
    // and dropped items.
    const ResolvedSelector resolved = resolveSelectorEntities(targets);
    if (!resolved.ok || resolved.entities.empty()) {
        return {false, "No entities found"};
    }
    enum class TargetKind { Player, Animal, Item };
    struct Target {
        TargetKind kind;
        int id;
    };
    std::vector<Target> matched;
    for (const auto& e : resolved.entities) {
        if (e.isPlayer) {
            matched.push_back({TargetKind::Player, -1});
        } else if (e.id >= kDroppedItemIdBase) {
            matched.push_back({TargetKind::Item, e.id});
        } else {
            matched.push_back({TargetKind::Animal, e.id});
        }
    }
    if (matched.empty()) {
        return {false, "No entities found"};
    }

    const double minX = centerX - maxRange;
    const double minZ = centerZ - maxRange;
    const double maxX = centerX + maxRange;
    const double maxZ = centerZ + maxRange;

    // Java getPileCountRespectingTeams: players key on their scoreboard
    // team, everything else on null — with no teams every entity shares
    // one pile, so respectTeams collapses to a single pile here.
    const int pileCount = respectTeams ? 1
                                     : static_cast<int>(matched.size());
    std::vector<SpreadPile> piles(pileCount);
    std::mt19937 rng(static_cast<std::uint32_t>(
        std::chrono::steady_clock::now().time_since_epoch().count()));
    for (auto& pile : piles) {
        pile.setPileLocation(rng, minX, minZ, maxX, maxZ);
    }

    // Java spread(): up to 10000 relaxation iterations — piles repulse
    // neighbours closer than spreadDistance, clamp into the box, and
    // relocate when their landing spot is unsafe (liquid/fire/too high).
    double minDist = std::numeric_limits<double>::max();
    int iterations = 0;
    bool converged = false;
    for (; iterations < 10000 && !converged; ++iterations) {
        converged = true;
        minDist = std::numeric_limits<double>::max();
        for (int k = 0; k < pileCount; ++k) {
            SpreadPile& pile = piles[static_cast<std::size_t>(k)];
            SpreadPile repulse;
            int neighbours = 0;
            for (int m = 0; m < pileCount; ++m) {
                if (k == m) continue;
                const SpreadPile& other = piles[static_cast<std::size_t>(m)];
                const double dist = pile.getDistance(other);
                minDist = std::min(dist, minDist);
                if (dist >= spreadDistance) continue;
                ++neighbours;
                repulse.x += other.x - pile.x;
                repulse.z += other.z - pile.z;
            }
            if (neighbours > 0) {
                repulse.x /= neighbours;
                repulse.z /= neighbours;
                const double len = repulse.absolute();
                if (len > 0.0) {
                    repulse.normalize();
                    pile.subtract(repulse);
                } else {
                    pile.setPileLocation(rng, minX, minZ, maxX, maxZ);
                }
                converged = false;
            }
            if (pile.clamp(minX, minZ, maxX, maxZ)) converged = false;
        }
        if (!converged) continue;
        for (auto& pile : piles) {
            if (pile.isSafe(*world, maxHeight)) continue;
            pile.setPileLocation(rng, minX, minZ, maxX, maxZ);
            converged = false;
        }
    }
    if (iterations >= 10000) {
        if (minDist == std::numeric_limits<double>::max()) minDist = 0.0;
        char buf[64];
        std::snprintf(buf, sizeof(buf), "%.2f", minDist);
        return {false, "Failed to spread " +
            std::to_string(pileCount) + " " +
            (respectTeams ? "teams" : "entities") + " around " +
            std::to_string(static_cast<int>(centerX)) + ", " +
            std::to_string(static_cast<int>(centerZ)) +
            " (closest piles " + buf + " apart)"};
    }
    if (minDist == std::numeric_limits<double>::max()) minDist = 0.0;

    // Java getMinDistance: teleport each entity onto its pile (floor+0.5
    // like entity.teleport) and average the nearest-pile distance.
    double distanceSum = 0.0;
    int pileIndex = 0;
    for (const auto& target : matched) {
        const SpreadPile& pile =
            piles[respectTeams ? 0 : static_cast<std::size_t>(pileIndex++)];
        const double tx = std::floor(pile.x) + 0.5;
        const double ty = pile.getY(*world, maxHeight);
        const double tz = std::floor(pile.z) + 0.5;
        double nearest = std::numeric_limits<double>::max();
        for (const auto& other : piles) {
            if (&other == &pile) continue;
            nearest = std::min(nearest, pile.getDistance(other));
        }
        distanceSum += nearest == std::numeric_limits<double>::max()
            ? 0.0 : nearest;

        if (target.kind == TargetKind::Player) {
            {
                std::lock_guard<std::mutex> lock(playerStateMutex_);
                playerX_ = tx;
                playerY_ = ty;
                playerZ_ = tz;
            }
            auto packet =
                std::make_shared<::network::packet::s2c::play::PlayerPositionLookS2CPacket>();
            packet->x = tx;
            packet->y = ty;
            packet->z = tz;
            packet->yaw = playerYaw;
            packet->pitch = playerPitch;
            packet->teleportId = armTeleportConfirm();
            {
                std::lock_guard<std::mutex> sendLock(networkSendMutex_);
                if (networkHandler_) networkHandler_->sendPacket(packet);
            }
            lastStreamChunkX_ = static_cast<int>(std::floor(tx / 16.0));
            lastStreamChunkZ_ = static_cast<int>(std::floor(tz / 16.0));
            requestChunksAroundPlayer(tx, tz, lastViewDistance_);
        } else if (target.kind == TargetKind::Animal) {
            std::lock_guard<std::mutex> lock(animalsMutex_);
            auto it = animals_.find(target.id);
            if (it != animals_.end() && it->second && !it->second->isDead()) {
                it->second->setPosition(tx, ty, tz);
                it->second->resetMotion();
            }
        } else {
            // Dropped item: Java teleports the entity like anything else.
            std::lock_guard<std::mutex> lock(droppedItemsMutex_);
            for (auto& entry : droppedItems_) {
                if (entry.item && entry.item->getId() == target.id) {
                    entry.item->setPosition(tx, ty, tz);
                    entry.item->setVelocity(0.0, 0.0, 0.0);
                }
            }
        }
    }
    const double average = matched.size() < 2
        ? 0.0 : distanceSum / static_cast<double>(matched.size());
    char buf[64];
    std::snprintf(buf, sizeof(buf), "%.2f", average);
    return {true, "Spread " + std::to_string(matched.size()) + " " +
        (respectTeams ? "teams" : "entities") + " around " +
        std::to_string(static_cast<int>(centerX)) + ", " +
        std::to_string(static_cast<int>(centerZ)) +
        " (average distance " + buf + ")"};
}



namespace {

// Rideable vehicles share the passenger/seat API but no common base —
// BoatEntity and HorseEntity (Java BoatEntity / AbstractHorseEntity).
entity::BoatEntity* asBoat(entity::PassiveAnimalEntity* e) {
    return dynamic_cast<entity::BoatEntity*>(e);
}
entity::HorseEntity* asHorse(entity::PassiveAnimalEntity* e) {
    return dynamic_cast<entity::HorseEntity*>(e);
}
bool isRideable(const entity::PassiveAnimalEntity* e) {
    return e && (dynamic_cast<const entity::BoatEntity*>(e) ||
                 dynamic_cast<const entity::HorseEntity*>(e));
}
bool rideableHasPassengers(entity::PassiveAnimalEntity* e) {
    if (auto* b = asBoat(e)) return b->hasPassengers();
    if (auto* h = asHorse(e)) return h->hasPassengers();
    return false;
}
void rideableAddPassenger(entity::PassiveAnimalEntity* e,
                          std::int32_t id) {
    if (auto* b = asBoat(e)) b->addPassenger(id);
    else if (auto* h = asHorse(e)) h->addPassenger(id);
}
void rideableRemovePassenger(entity::PassiveAnimalEntity* e,
                             std::int32_t id) {
    if (auto* b = asBoat(e)) b->removePassenger(id);
    else if (auto* h = asHorse(e)) h->removePassenger(id);
}
void rideableSeatPosition(entity::PassiveAnimalEntity* e,
                          double& x, double& y, double& z) {
    if (auto* b = asBoat(e)) b->getSeatPosition(x, y, z);
    else if (auto* h = asHorse(e)) h->getSeatPosition(x, y, z);
    else { x = e->getX(); y = e->getY(); z = e->getZ(); }
}

} // namespace

void IntegratedServer::handleEntityInteract(int entityId, int hand, int type) {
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
    // Java ItemFrameEntity.interact: an EMPTY frame takes the held stack
    // (one item, held decrements unless creative); a FILLED frame just
    // rotates its item. Always consumes the click. The client sends
    // INTERACT_AT *and* INTERACT per click, but ItemFrameEntity never
    // overrides interactAt — Java's server no-ops on the former, so only
    // INTERACT may drive the frame logic here.
    if (type == 2) {
        // fall through to boat/villager handling
    } else {
    entity::ItemFrameEntity* frame = nullptr;
        bool frameHasItem = false;
        int frameRotation = 0;
        {
            std::lock_guard<std::mutex> lock(animalsMutex_);
            const auto found = animals_.find(entityId);
            if (found != animals_.end() && found->second &&
                !found->second->isDead() &&
                found->second->getDimension() == playerDim &&
                dynamic_cast<entity::ItemFrameEntity*>(
                    found->second.get())) {
                auto* candidate =
                    dynamic_cast<entity::ItemFrameEntity*>(
                        found->second.get());
                const double dx = candidate->getX() - playerX;
                const double dy = candidate->getY() - playerY;
                const double dz = candidate->getZ() - playerZ;
                if (dx * dx + dy * dy + dz * dz <= reachSq) {
                    frame = candidate;
                    frameHasItem = frame->hasItem();
                    frameRotation = frame->getRotation();
                }
            }
        }
        if (frame) {
            if (frameHasItem) {
                {
                    std::lock_guard<std::mutex> lock(animalsMutex_);
                    if (auto it = animals_.find(entityId);
                        it != animals_.end() && it->second.get() == frame)
                        frame->setRotation(frameRotation + 1);
                }
                auto update =
                    std::make_shared<::network::packet::s2c::play::
                        ItemFrameUpdateS2CPacket>();
                update->entityId = entityId;
                update->itemId = -1;
                update->count = 0;
                update->mapId = -1;
                update->rotation = (frameRotation + 1) % 8;
                std::lock_guard<std::mutex> sendLock(networkSendMutex_);
                networkHandler_->sendPacket(update);
                return;
            }
            // Empty frame: read the held stack for the interact hand
            // (0 = main hotbar selection, 1 = off-hand).
            inventory::ItemStack held;
            int heldIndex = -1;
            {
                std::lock_guard<std::mutex> lock(inventoryMutex_);
                if (hand == 1) {
                    held = playerInventory_.offHand[0];
                    heldIndex =
                        inventory::PlayerInventory::OFFHAND_INDEX;
                } else {
                    const int slot = playerInventory_.getSelectedSlot();
                    if (slot >= 0 &&
                        slot < inventory::PlayerInventory::MAIN_SIZE)
                        held = playerInventory_.main[slot];
                    heldIndex = slot;
                }
            }
            if (held.isEmpty() || heldIndex < 0) return;
            const int heldItemId = held.item;
            bool placed = false;
            {
                std::lock_guard<std::mutex> lock(animalsMutex_);
                const auto it = animals_.find(entityId);
                if (it != animals_.end() && it->second.get() == frame &&
                    !frame->hasItem()) {
                    // Java setHeldItemStack caps the frame stack at 1.
                    frame->setHeldItem(heldItemId, 1, -1);
                    placed = true;
                }
            }
            if (!placed) return;
            const bool creative =
                networkHandler_->gameModeId() == 1;
            if (!creative) {
                {
                    std::lock_guard<std::mutex> lock(inventoryMutex_);
                    inventory::ItemStack updated = held;
                    --updated.count;
                    if (updated.count <= 0 || updated.item <= 0)
                        updated = inventory::ItemStack{};
                    playerInventory_.setSlotByIndex(heldIndex, updated);
                }
                sendInventorySync();
            }
            auto update =
                std::make_shared<::network::packet::s2c::play::
                    ItemFrameUpdateS2CPacket>();
            update->entityId = entityId;
            update->itemId = heldItemId;
            update->count = 1;
            update->mapId = -1;
            update->rotation = frameRotation;
            std::lock_guard<std::mutex> sendLock(networkSendMutex_);
            networkHandler_->sendPacket(update);
            return;
        }
    }
    // Java AbstractHorseEntity.interactMob / HorseEntity.interactMob —
    // the logic lives in IntegratedServer::tryHorseInteract (EntityManager.cpp,
    // next to the rest of the animal/vehicle server code).
    bool boardHorse = false;
    if (tryHorseInteract(entityId, hand, type, playerX, playerY, playerZ,
                         playerDim, reachSq, boardHorse)) {
        if (boardHorse) {
            boardVehicle(entityId);
            return;
        }
        return;
    }
    // Java BoatEntity.interact: right-click boards the boat (single
    // rider). Checked in its own lock scope — boardVehicle re-locks
    // animalsMutex_ internally, so it must run after this block.
    bool boardBoat = false;
    {
        std::lock_guard<std::mutex> lock(animalsMutex_);
        const auto found = animals_.find(entityId);
        // util::Logger::info("[Boat] interact id=" + std::to_string(entityId) +
        //     " found=" + (found != animals_.end() ? "1" : "0") +
        //     (found != animals_.end() && found->second
        //          ? " dead=" + std::to_string(found->second->isDead() ? 1 : 0) +
        //            " dim=" + std::to_string(static_cast<int>(found->second->getDimension())) +
        //            " boat=" + (dynamic_cast<const entity::BoatEntity*>(found->second.get()) ? "1" : "0") +
        //            " pos=(" + std::to_string(found->second->getX()) + "," +
        //            std::to_string(found->second->getY()) + "," +
        //            std::to_string(found->second->getZ()) + ")"
        //          : "") +
        //     " playerDim=" + std::to_string(static_cast<int>(playerDim)) +
        //     " playerPos=(" + std::to_string(playerX) + "," +
        //     std::to_string(playerY) + "," + std::to_string(playerZ) + ")");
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
    if (type != 2) {
        bool isPiglin = false;
        bool traded = false;
        std::string piglinVariant;
        int heldSlot = -1;
        {
            std::scoped_lock lock(animalsMutex_, inventoryMutex_);
            const auto found = animals_.find(entityId);
            if (found != animals_.end() && found->second &&
                !found->second->isDead() &&
                found->second->getDimension() == playerDim &&
                found->second->getType() &&
                found->second->getType()->identifier == "minecraft:piglin") {
                const double dx = found->second->getX() - playerX;
                const double dy = found->second->getY() - playerY;
                const double dz = found->second->getZ() - playerZ;
                if (dx * dx + dy * dy + dz * dz <= reachSq) {
                    isPiglin = true;
                    heldSlot = hand == 1
                        ? inventory::PlayerInventory::OFFHAND_INDEX
                        : playerInventory_.getSelectedSlot();
                    if (heldSlot >= 0 && heldSlot <
                            inventory::PlayerInventory::SLOT_COUNT) {
                        auto held = playerInventory_.getSlotByIndex(heldSlot);
                        const auto* heldDef = held.isEmpty()
                            ? nullptr
                            : inventory::ItemRegistry::byId(held.item);
                        if (heldDef && heldDef->identifier ==
                                "minecraft:gold_ingot" &&
                            !found->second->isPiglinAdmiring()) {
                            const auto now =
                                std::chrono::steady_clock::now();
                            auto& last = piglinInteractCooldown_[entityId];
                            if (last.time_since_epoch().count() == 0 ||
                                now - last >=
                                    std::chrono::seconds(6)) {
                                last = now;
                                --held.count;
                                if (held.count <= 0)
                                    held = inventory::ItemStack{};
                                playerInventory_.setSlotByIndex(heldSlot,
                                                                held);
                                found->second->startPiglinAdmiring();
                                piglinVariant = found->second->getVariant();
                                traded = true;
                            }
                        }
                    }
                }
            }
        }
        if (isPiglin) {
            if (traded) {
                sendInventorySync();
                auto variant = std::make_shared<
                    ::network::packet::s2c::play::EntityVariantS2CPacket>();
                variant->entityId = entityId;
                variant->variant = piglinVariant;
                std::lock_guard<std::mutex> sendLock(networkSendMutex_);
                if (networkHandler_) networkHandler_->sendPacket(variant);
            }
            return;
        }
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
    // Java Entity.startRiding: single-rider vehicles (boats, horses);
    // the player id is 1.
    constexpr std::int32_t kPlayerEntityId = 1;
    ::world::Dimension playerDim;
    {
        std::lock_guard<std::mutex> plock(playerStateMutex_);
        if (playerVehicleId_ == entityId) return; // already aboard
        playerDim = playerDimension_;
    }
    entity::PassiveAnimalEntity* vehicle = nullptr;
    {
        std::lock_guard<std::mutex> alock(animalsMutex_);
        const auto it = animals_.find(entityId);
        if (it == animals_.end() || !it->second || it->second->isDead()) {
            util::Logger::info("[Boat] boardVehicle id=" + std::to_string(entityId) + " missing/dead");
            return;
        }
        auto* candidate = it->second.get();
        if (!isRideable(candidate) || candidate->getDimension() != playerDim) {
            util::Logger::info("[Boat] boardVehicle id=" + std::to_string(entityId) + " not-rideable/dim");
            return;
        }
        // Java BoatEntity.interact: one rider; a second right-click is a
        // no-op (dismount is sneak, not re-click).
        if (rideableHasPassengers(candidate)) {
            util::Logger::info("[Boat] boardVehicle id=" + std::to_string(entityId) + " hasPassengers");
            return;
        }
        rideableAddPassenger(candidate, kPlayerEntityId);
        vehicle = candidate;
    }
    double sx = 0.0, sy = 0.0, sz = 0.0;
    if (vehicle) rideableSeatPosition(vehicle, sx, sy, sz);
    {
        std::lock_guard<std::mutex> plock(playerStateMutex_);
        playerVehicleId_ = entityId;
        playerX_ = sx;
        playerY_ = sy;
        playerZ_ = sz;
        lastVehicleX_ = vehicle ? vehicle->getX() : sx;
        lastVehicleY_ = vehicle ? vehicle->getY() : sy;
        lastVehicleZ_ = vehicle ? vehicle->getZ() : sz;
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
        if (it != animals_.end() && it->second)
            rideableRemovePassenger(it->second.get(), kPlayerEntityId);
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
        if (it != animals_.end() && it->second && !it->second->isDead() &&
            isRideable(it->second.get())) {
            // Java moves the vehicle by the packet delta through its own
            // collision (entity.move(MovementType.PLAYER, delta)); our
            // client-authoritative stream instead reports absolute
            // positions, so clamp the step to a plausible per-tick
            // vehicle distance. The 10-block sanity above still rejects
            // teleports; this stops a diverged client from flinging the
            // vehicle into the generation frontier faster than the chunk
            // streamer keeps up (each tick's collision query would then
            // generate terrain inline under animalsMutex_).
            constexpr double kMaxStepPerPacket = 1.0;
            auto* vehicle = it->second.get();
            double tx = x, ty = y, tz = z;
            const double dx = x - vehicle->getX();
            const double dy = y - vehicle->getY();
            const double dz = z - vehicle->getZ();
            const double dist = std::sqrt(dx * dx + dy * dy + dz * dz);
            if (dist > kMaxStepPerPacket && dist > 1.0e-9) {
                const double scale = kMaxStepPerPacket / dist;
                tx = vehicle->getX() + dx * scale;
                ty = vehicle->getY() + dy * scale;
                tz = vehicle->getZ() + dz * scale;
            }
            vehicle->setPosition(tx, ty, tz);
            vehicle->setRotation(yaw, pitch);
            rideableSeatPosition(vehicle, sx, sy, sz);
            applied = true;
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

void IntegratedServer::handlePlayerInput(float sideways, float forward,
                                         bool jumping, bool sneaking) {
    // Java onPlayerInput -> player.setSneaking; sneak while riding is the
    // dismount key (handled via the sneak callback too).
    std::int32_t vehicleId = -1;
    {
        std::lock_guard<std::mutex> plock(playerStateMutex_);
        vehicleId = playerVehicleId_;
    }
    if (vehicleId >= 0) {
        // Java ridden horse travel reads the rider's move inputs every
        // tick — feed them to HorseEntity's control override.
        std::lock_guard<std::mutex> alock(animalsMutex_);
        const auto it = animals_.find(vehicleId);
        if (it != animals_.end() && it->second) {
            if (auto* horse = asHorse(it->second.get()))
                horse->setRiderInput(sideways, forward, jumping);
        }
    }
    if (sneaking && vehicleId >= 0) dismountVehicle();
}

void IntegratedServer::setDefaultGameModeForCommand(int gameModeId) {
    if (gameModeId < 0 || gameModeId > 3) return;
    defaultGameModeId_ = gameModeId;
}

void IntegratedServer::setWeatherForCommand(bool raining, bool thundering,
                                            std::int64_t clearAfterTicks) {
    weatherClearTick_ = clearAfterTicks > 0
        ? worldAgeTicks_.load() + clearAfterTicks
        : -1;
    weatherRaining_ = raining;
    weatherThundering_ = thundering;
    // Java GameEvent reasons the client already maps: 1/2 rain edges,
    // 7/8 streamed rain/thunder levels.
    sendGameStateEvent(raining ? 1 : 2, 0.0f);
    sendGameStateEvent(7, raining ? 1.0f : 0.0f);
    sendGameStateEvent(8, thundering ? 1.0f : 0.0f);
}

// /bossbar — Java BossBarCommand state machine over commandBossBars_.
// op codes match CommandSource::bossBarCommand.
server::command::CommandResult IntegratedServer::bossBarForCommand(
    int op, const std::string& barId, const std::string& text,
    int number, int color, int style, bool flag,
    const std::string& players) {
    (void)players;  // membership arrives pre-resolved via `flag`
    using Packet = ::network::packet::s2c::play::BossBarS2CPacket;
    auto sendRaw = [&](std::int64_t uuid, std::uint8_t action,
                       const std::string& t, float h, int c, int s) {
        if (!networkHandler_) return;
        auto packet = std::make_shared<Packet>();
        packet->uuid = uuid;
        packet->action = action;
        packet->title = t;
        packet->health = h;
        packet->color = static_cast<std::uint8_t>(c);
        packet->style = static_cast<std::uint8_t>(s);
        std::lock_guard<std::mutex> sendLock(networkSendMutex_);
        networkHandler_->sendPacket(packet);
    };
    auto fraction = [](const CommandBossBar& b) {
        if (b.maxValue <= 0) return 0.0f;
        return std::clamp(static_cast<float>(b.value) /
                              static_cast<float>(b.maxValue),
                          0.0f, 1.0f);
    };
    // Java ServerBossBar.addPlayer/removePlayer/setVisible packet rules:
    // membership add or visible->true sends ADD (full state) to members;
    // membership remove or visible->false sends REMOVE. `shown` tracks
    // whether the client currently holds the bar.
    auto addToPlayer = [&](CommandBossBar& bar) {
        bar.hasPlayer = true;
        sendRaw(bar.uuid, Packet::ADD, bar.title, fraction(bar),
                bar.color, bar.style);
        bar.shown = true;
    };
    auto removeFromPlayer = [&](CommandBossBar& bar) {
        bar.hasPlayer = false;
        sendRaw(bar.uuid, Packet::REMOVE, "", 0.0f, 0, 0);
        bar.shown = false;
    };
    auto findBar = [&](const std::string& id) -> CommandBossBar* {
        const auto it = commandBossBars_.find(id);
        return it == commandBossBars_.end() ? nullptr : &it->second;
    };

    switch (op) {
    case 0: { // add <id> <name> — Java: duplicate id is an error; the
             // new bar has an EMPTY player set (invisible until
             // `set players`), value 0, max 100, visible, WHITE/PROGRESS.
        if (commandBossBars_.count(barId)) {
            return {false, "Boss bar '" + barId + "' already exists"};
        }
        CommandBossBar bar;
        bar.uuid = nextCommandBossBarUuid_++;
        bar.title = text;
        commandBossBars_[barId] = bar;
        return {true, "Added boss bar " + barId};
    }
    case 1: { // remove <id>
        const auto it = commandBossBars_.find(barId);
        if (it == commandBossBars_.end()) {
            return {false, "Unknown boss bar '" + barId + "'"};
        }
        if (it->second.hasPlayer) {
            sendRaw(it->second.uuid, Packet::REMOVE, "", 0.0f, 0, 0);
        }
        commandBossBars_.erase(it);
        return {true, "Removed boss bar " + barId};
    }
    case 2: { // list
        if (commandBossBars_.empty()) {
            return {true, "There are no boss bars"};
        }
        std::string out = "Boss bars:";
        for (const auto& [id, bar] : commandBossBars_) {
            out += " " + id + "(\"" + bar.title + "\")";
        }
        return {true, out};
    }
    case 3: case 4: case 5: case 6: case 7: case 8: {
        CommandBossBar* bar = findBar(barId);
        if (!bar) return {false, "Unknown boss bar '" + barId + "'"};
        switch (op) {
        case 3: // set name
            if (bar->title == text) {
                return {false, "Boss bar name unchanged"};
            }
            bar->title = text;
            if (bar->shown) {
                sendRaw(bar->uuid, Packet::UPDATE_NAME, text,
                        fraction(*bar), bar->color, bar->style);
            }
            return {true, "Set name of boss bar " + barId};
        case 4: // set color
            if (bar->color == color) {
                return {false, "Boss bar color unchanged"};
            }
            bar->color = color;
            if (bar->shown) {
                sendRaw(bar->uuid, Packet::UPDATE_COLOR, "",
                        fraction(*bar), color, bar->style);
            }
            return {true, "Set color of boss bar " + barId};
        case 5: // set style
            if (bar->style == style) {
                return {false, "Boss bar style unchanged"};
            }
            bar->style = style;
            if (bar->shown) {
                sendRaw(bar->uuid, Packet::UPDATE_STYLE, "",
                        fraction(*bar), bar->color, style);
            }
            return {true, "Set style of boss bar " + barId};
        case 6: // set value (absolute int; packet carries fraction)
            bar->value = number;
            if (bar->shown) {
                sendRaw(bar->uuid, Packet::UPDATE_PROGRESS, "",
                        fraction(*bar), bar->color, bar->style);
            }
            return {true, "Set value of boss bar " + barId + " to " +
                              std::to_string(number)};
        case 7: // set max (>=1)
            bar->maxValue = number;
            if (bar->shown) {
                sendRaw(bar->uuid, Packet::UPDATE_PROGRESS, "",
                        fraction(*bar), bar->color, bar->style);
            }
            return {true, "Set max of boss bar " + barId + " to " +
                              std::to_string(number)};
        case 8: { // set visible
            if (bar->visible == flag) {
                return {false, std::string("Boss bar visibility unchanged (") +
                                  (flag ? "visible" : "hidden") + ")"};
            }
            bar->visible = flag;
            if (bar->hasPlayer) {
                if (flag) {
                    sendRaw(bar->uuid, Packet::ADD, bar->title,
                            fraction(*bar), bar->color, bar->style);
                    bar->shown = true;
                } else {
                    sendRaw(bar->uuid, Packet::REMOVE, "", 0.0f, 0, 0);
                    bar->shown = false;
                }
            }
            return {true, std::string("Boss bar ") + barId +
                              (flag ? " is now visible" : " is now hidden")};
        }
        }
        return {false, "Unknown bossbar op"};
    }
    case 9: { // set players — flag = resolved membership (single player)
        CommandBossBar* bar = findBar(barId);
        if (!bar) return {false, "Unknown boss bar '" + barId + "'"};
        if (bar->hasPlayer == flag) {
            return {false, "Boss bar players unchanged"};
        }
        if (flag) {
            addToPlayer(*bar);   // Java addPlayer sends ADD unconditionally
        } else {
            removeFromPlayer(*bar);
        }
        return {true, flag ? "Boss bar " + barId + " shown to player"
                          : "Boss bar " + barId + " hidden from player"};
    }
    case 10: case 11: case 12: case 13: { // get value|max|visible|players
        const CommandBossBar* bar = findBar(barId);
        if (!bar) return {false, "Unknown boss bar '" + barId + "'"};
        switch (op) {
        case 10: return {true, std::to_string(bar->value)};
        case 11: return {true, std::to_string(bar->maxValue)};
        case 12: return {true, bar->visible ? "visible" : "hidden"};
        default:
            return {true, bar->hasPlayer
                              ? "1 player (" +
                                    (networkHandler_
                                         ? networkHandler_->playerName()
                                         : std::string("player")) +
                                    ")"
                              : "no players"};
        }
    }
    default:
        return {false, "Unknown bossbar op"};
    }
}

namespace {

std::string normalizeAdvId(const std::string& id) {
    return id.rfind("minecraft:", 0) == 0 ? id : "minecraft:" + id;
}

// Collects the AdvancementDef set a grant/revoke applies to, following
// Java's only/through/until/everything modifiers.
std::vector<const server::advancement::AdvancementDef*>
advancementTargets(const std::string& spec) {
    using server::advancement::AdvancementDef;
    using server::advancement::AdvancementManager;
    std::vector<std::string> toks;
    {
        std::istringstream iss(spec);
        std::string t;
        while (iss >> t) toks.push_back(t);
    }
    std::string mode = "only";
    std::string id;
    if (!toks.empty() &&
        (toks[0] == "only" || toks[0] == "through" || toks[0] == "until" ||
         toks[0] == "from" || toks[0] == "everything")) {
        mode = toks[0];
        if (toks.size() > 1) id = toks[1];
    } else if (!toks.empty()) {
        id = toks[0];
    }
    if (id == "*") mode = "everything";

    std::vector<const AdvancementDef*> out;
    if (mode == "everything" || (id.empty() && mode != "only")) {
        for (const auto& [key, def] : AdvancementManager::all())
            out.push_back(&def);
        return out;
    }
    const AdvancementDef* def =
        AdvancementManager::find(normalizeAdvId(id));
    if (!def) return out;

    // Java Selection: ONLY=(false,false) just the advancement;
    // UNTIL=(true,false) ancestors+self; FROM=(false,true) self+children;
    // THROUGH=(true,true) ancestors+self+children. Ancestors are added
    // walking up from the parent, then the def, then a DFS of children.
    if (mode == "only") {
        out.push_back(def);
        return out;
    }
    if (mode == "through" || mode == "until") {
        for (const AdvancementDef* cur = def->parent; cur;
             cur = cur->parent)
            out.push_back(cur);
    }
    out.push_back(def);
    if (mode == "until") return out;
    std::vector<const AdvancementDef*> stack;
    for (const AdvancementDef* child : def->children) stack.push_back(child);
    while (!stack.empty()) {
        const AdvancementDef* cur = stack.back();
        stack.pop_back();
        out.push_back(cur);
        for (const AdvancementDef* child : cur->children)
            stack.push_back(child);
    }
    return out;
}

} // namespace

server::command::CommandResult IntegratedServer::advancementForCommand(
    const std::string& action, const std::string& spec,
    const std::string& criterion) {
    auto targets = advancementTargets(spec);
    if (targets.empty()) {
        return {false, "Unknown advancement: " + spec};
    }
    if (action == "test") {
        if (targets.size() != 1) {
            return {false, "Usage: /advancement test <id>"};
        }
        const bool done = advancements_.isDone(targets.front()->id);
        return {true, std::string("Player ") +
                          (done ? "has" : "has not") +
                          " completed advancement " + targets.front()->id};
    }
    std::lock_guard<std::recursive_mutex> lock(advancementsMutex_);
    auto addXp = [this](int xp) {
        addExperience(static_cast<float>(xp));
    };
    auto unlockRecipe = [this](const std::string& recipeId) {
        unlockedAdvancementRecipes_.insert(recipeId);
    };
    // Java executeCriterion: `only <adv> <criterion>` grant/revokes one
    // criterion; unknown criteria are a command error.
    if (!criterion.empty()) {
        if (targets.size() != 1) {
            return {false, "Criterion requires `only <advancement>`"};
        }
        const auto* def = targets.front();
        bool known = false;
        for (const auto& crit : def->criteria) {
            if (crit.name == criterion) { known = true; break; }
        }
        if (!known) {
            return {false, "Unknown criterion '" + criterion + "' for " +
                              def->id};
        }
        const bool changed = action == "grant"
            ? advancements_.grantCriterion(*def, criterion, addXp,
                                           unlockRecipe)
            : advancements_.revokeCriterion(*def, criterion);
        if (!changed) {
            return {false, std::string("commands.advancement.") + action +
                              ".criterion failure"};
        }
        return {true, std::string("commands.advancement.") + action +
                          ".criterion success: " + criterion +
                          " (" + def->id + ")"};
    }
    int changed = 0;
    for (const auto* def : targets) {
        if (action == "grant") {
            for (const auto& crit : def->criteria) {
                if (advancements_.grantCriterion(*def, crit.name,
                                                 addXp, unlockRecipe))
                    ++changed;
            }
        } else {  // revoke
            const bool wasDone = advancements_.isDone(def->id);
            advancements_.revoke(*def);
            if (wasDone) ++changed;
        }
    }
    return {true, action == "grant"
                      ? "Granted " + std::to_string(changed) +
                            " advancement criterion(s)"
                      : "Revoked " + std::to_string(changed) +
                            " advancement(s)"};
}

server::command::CommandResult IntegratedServer::lootForCommand(
    const std::string& mode, const std::string& target,
    const std::string& table, double x, double y, double z) {
    (void)target;  // players() already resolved to the one player
    const std::string tableName =
        table.rfind("minecraft:", 0) == 0 ? table.substr(10) : table;
    const auto drops = ::world::LootTables::roll(tableName);
    if (drops.empty()) {
        return {false, "Loot table '" + tableName + "' produced no drops"};
    }
    if (mode == "spawn") {
        for (const auto& drop : drops)
            dropItemStack(drop.itemId, drop.count, x, y, z);
        return {true, "Dropped " + std::to_string(drops.size()) +
                          " loot stack(s)"};
    }
    // give: insert into the player inventory like /give does — merge
    // into matching stacks, then empty slots; overflow drops at feet.
    int inserted = 0;
    std::vector<std::pair<int, inventory::ItemStack>> changed;
    for (const auto& drop : drops) {
        const auto* def = inventory::ItemRegistry::byId(drop.itemId);
        if (!def) continue;
        int remaining = drop.count;
        const int maxStack = def->maxCount;
        for (int slot = 0;
             slot < inventory::PlayerInventory::MAIN_SIZE && remaining > 0;
             ++slot) {
            inventory::ItemStack stack =
                playerInventory_.getSlotByIndex(slot);
            if (stack.item != drop.itemId || stack.count >= maxStack)
                continue;
            const int moved = std::min(maxStack - stack.count, remaining);
            stack.count += moved;
            remaining -= moved;
            playerInventory_.setSlotByIndex(slot, stack);
            changed.emplace_back(slot, stack);
        }
        for (int slot = 0;
             slot < inventory::PlayerInventory::MAIN_SIZE && remaining > 0;
             ++slot) {
            inventory::ItemStack stack =
                playerInventory_.getSlotByIndex(slot);
            if (stack.item != 0) continue;
            const int moved = std::min(maxStack, remaining);
            stack = inventory::ItemStack(drop.itemId, moved);
            remaining -= moved;
            playerInventory_.setSlotByIndex(slot, stack);
            changed.emplace_back(slot, stack);
        }
        inserted += drop.count - remaining;
        if (remaining > 0) {
            double px = 0.0, py = 0.0, pz = 0.0;
            {
                std::lock_guard<std::mutex> plock(playerStateMutex_);
                px = playerX_; py = playerY_; pz = playerZ_;
            }
            dropItemStack(drop.itemId, remaining, px, py, pz);
        }
    }
    if (!changed.empty()) {
        for (const auto& [slot, stack] : changed) {
            auto packet =
                std::make_shared<
                    ::network::packet::s2c::play::ContainerSlotUpdateS2CPacket>();
            packet->syncId = 0;
            packet->slot = slot;
            packet->stack = stack;
            std::lock_guard<std::mutex> sendLock(networkSendMutex_);
            if (networkHandler_) networkHandler_->sendPacket(packet);
        }
    }
    return {true, "Gave " + std::to_string(inserted) + " item(s) from '" +
                      tableName + "'"};
}

server::command::CommandResult IntegratedServer::recipeForCommand(
    const std::string& action, const std::string& target,
    const std::vector<std::string>& ids) {
    (void)target;  // players() already resolved to the one player
    int changed = 0;
    if (ids.size() == 1 && ids[0] == "*") {
        // Java "give *" unlocks every recipe — without an enumerable
        // recipe registry we can only re-assert known unlocks; treat *
        // as unlocking nothing new but succeeding (PARTIAL).
        return {true, "Recipe " + action + " applied"};
    }
    {
        std::lock_guard<std::recursive_mutex> lock(advancementsMutex_);
        for (const std::string& raw : ids) {
            const std::string id =
                raw.rfind("minecraft:", 0) == 0 ? raw : "minecraft:" + raw;
            if (action == "give") {
                if (unlockedAdvancementRecipes_.insert(id).second)
                    ++changed;
            } else {
                if (unlockedAdvancementRecipes_.erase(id) > 0) ++changed;
            }
        }
    }
    return {true, "Recipe " + action + " applied to " +
                      std::to_string(changed) + " recipe(s)"};
}

server::command::CommandResult IntegratedServer::saveAllWorldForCommand() {
    // saveBasicData() takes saveBasicDataMutex_ itself — calling it
    // directly keeps /save-all and the autosave thread serialized.
    saveBasicData();
    return {true, "Saved the game"};
}

void IntegratedServer::setAutosaveEnabledForCommand(bool enabled) {
    autosaveEnabled_.store(enabled);
}

void IntegratedServer::setIdleTimeoutForCommand(int minutes) {
    idleTimeoutMinutes_ = minutes;
}

} // namespace server
