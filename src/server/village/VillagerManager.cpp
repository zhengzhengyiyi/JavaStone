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

// ---- Villager trading (Java VillagerEntity + MerchantContainer) ----
// Caller must hold animalsMutex_ for villagerTradeState/sendMerchantOffers.

void IntegratedServer::assignVillagerTradeState(int entityId) {
    std::lock_guard<std::mutex> lock(animalsMutex_);
    if (villagerTrades_.count(entityId)) return;
    village::VillagerTradeState state;
    state.type = villagerTypeFor(entityId);
    state.profession = rollVillagerProfession(entityId);
    state.offerUses.assign(
        village::offerUsesSize(state.profession, state.level), 0);
    villagerTrades_.emplace(entityId, std::move(state));
}



village::VillagerTradeState& IntegratedServer::villagerTradeState(
    int entityId, double, double, double) {
    // Caller must hold animalsMutex_.
    auto it = villagerTrades_.find(entityId);
    if (it != villagerTrades_.end()) return it->second;
    // Lazily create (e.g. villagers spawned before this feature or loaded
    // from an old save): assign a fresh profession like assignVillagerTradeState.
    village::VillagerTradeState state;
    state.type = villagerTypeFor(entityId);
    state.profession = rollVillagerProfession(entityId);
    state.offerUses.assign(
        village::offerUsesSize(state.profession, state.level), 0);
    return villagerTrades_.emplace(entityId, std::move(state)).first->second;
}



void IntegratedServer::sendVillagerVariant(int entityId) {
    // Caller must hold animalsMutex_. Java composites villager.png +
    // type/{type}.png + profession/{profession}.png +
    // profession_level/{level}.png — the variant string carries
    // "type/profession/level" (profession may be empty for the
    // unemployed, who still wear their type outfit).
    std::string skin;
    auto it = villagerTrades_.find(entityId);
    if (it != villagerTrades_.end()) {
        const auto& state = it->second;
        skin = std::string(village::typeSkinName(state.type)) + "/" +
               village::professionSkinName(state.profession) + "/" +
               std::to_string(state.level);
    }
    auto packet = std::make_shared<
        ::network::packet::s2c::play::EntityVariantS2CPacket>();
    packet->entityId = entityId;
    packet->variant = skin;
    std::lock_guard<std::mutex> sendLock(networkSendMutex_);
    if (networkHandler_) networkHandler_->sendPacket(packet);
}



std::string IntegratedServer::villagerTitle(int entityId) {
    const auto it = villagerTrades_.find(entityId);
    if (it == villagerTrades_.end()) return "Villager";
    const auto prof = it->second.profession;
    if (prof == village::VillagerProfession::Nitwit) return "Nitwit";
    if (prof == village::VillagerProfession::None) return "Villager";
    return village::professionDisplayName(prof);
}



// ---- Villager POI job sites (Java PoiManager + VillagerEntity brain) ----
// All three run on the animal thread with animalsMutex_ already held.

village::VillagerType IntegratedServer::villagerTypeFor(int entityId) {
    // Caller must hold animalsMutex_.
    if (!biomeLookup_) return village::VillagerType::Plains;
    const auto it = animals_.find(entityId);
    if (it == animals_.end() || !it->second) return village::VillagerType::Plains;
    const auto& biome = biomeLookup_(
        static_cast<int>(std::floor(it->second->getX())),
        static_cast<int>(std::floor(it->second->getZ())));
    return village::villagerTypeForBiome(biome.name);
}



bool IntegratedServer::villagerNeedsJob(int entityId) {
    auto& state = villagerTradeState(entityId, 0, 0, 0);
    return state.profession == village::VillagerProfession::None;
}



std::optional<Math::Vec3d> IntegratedServer::findJobSite(
    double x, double y, double z, double maxDist) {
    if (!serverWorld_) return std::nullopt;
    const int cx = static_cast<int>(std::floor(x));
    const int cy = static_cast<int>(std::floor(y));
    const int cz = static_cast<int>(std::floor(z));
    const int r = static_cast<int>(std::ceil(maxDist));
    const double maxDistSq = maxDist * maxDist;
    double bestSq = maxDistSq;
    std::optional<Math::Vec3d> best;
    std::uint16_t blockId = 0;
    // Job sites sit on the surface/inside buildings: ±10 vertically is
    // generous (Java POIs are section-indexed, effectively unlimited).
    // Columns (bx,bz) are outermost so one chunk probe skips 21 lookups.
    for (int bx = cx - r; bx <= cx + r; ++bx) {
        for (int bz = cz - r; bz <= cz + r; ++bz) {
            if (!serverWorld_->getBlockIfLoaded(
                    bx, std::clamp(cy, 0, 255), bz, blockId))
                continue;
            for (int by = std::max(0, cy - 10);
                 by <= std::min(255, cy + 10); ++by) {
                const double dx = bx + 0.5 - x;
                const double dy = by + 0.5 - y;
                const double dz = bz + 0.5 - z;
                const double distSq = dx * dx + dy * dy + dz * dz;
                if (distSq >= bestSq) continue;
                if (claimedJobSites_.count({bx, by, bz})) continue;
                if (!serverWorld_->getBlockIfLoaded(bx, by, bz, blockId))
                    continue;
                if (!village::isJobSiteBlock(
                        block::Blocks::fromRawId(blockId).name)) continue;
                bestSq = distSq;
                best = Math::Vec3d(bx + 0.5, by + 0.5, bz + 0.5);
            }
        }
    }
    return best;
}



bool IntegratedServer::claimJobSite(int entityId, const Math::Vec3d& pos) {
    const int bx = static_cast<int>(std::floor(pos.x));
    const int by = static_cast<int>(std::floor(pos.y));
    const int bz = static_cast<int>(std::floor(pos.z));
    if (claimedJobSites_.count({bx, by, bz})) return false;
    std::uint16_t blockId = 0;
    if (!serverWorld_ ||
        !serverWorld_->getBlockIfLoaded(bx, by, bz, blockId)) return false;
    const auto profession = village::professionForJobBlock(
        block::Blocks::fromRawId(blockId).name);
    if (profession == village::VillagerProfession::None) return false;
    claimedJobSites_[{bx, by, bz}] = entityId;
    auto& state = villagerTradeState(entityId, 0, 0, 0);
    if (state.profession == village::VillagerProfession::Nitwit) {
        // Java: nitwits never take jobs — shouldn't happen (the goal only
        // runs for unemployed villagers) but guard anyway.
        claimedJobSites_.erase({bx, by, bz});
        return false;
    }
    state.profession = profession;
    // Java fillRecipes: profession change re-rolls the offer list; per-offer
    // uses reset since spec ordinals differ between professions.
    state.offerUses.assign(
        village::offerUsesSize(profession, state.level), 0);
    // Profession change -> new villager skin (Java tracked data).
    sendVillagerVariant(entityId);
    return true;
}



bool IntegratedServer::setDoorOpenState(int x, int y, int z, bool open) {
    if (!serverWorld_) return false;
    // Runs on the animal thread with animalsMutex_ held — never trigger
    // worldgen here (unloaded frontier == not a door).
    std::uint16_t id = 0;
    if (!serverWorld_->getBlockIfLoaded(x, y, z, id)) return false;
    const auto& def = block::Blocks::fromRawId(id);
    const std::string& name = def.name;
    // Java DoorInteractGoal.isWoodenDoor: DoorBlock with Material.WOOD —
    // every *_door except iron_door in 1.14.4.
    if (name.size() < 5 ||
        name.compare(name.size() - 5, 5, "_door") != 0 ||
        name == "minecraft:iron_door") return false;

    const auto setHalf = [&](int hx, int hy, int hz) {
        std::uint16_t hid = 0;
        if (!serverWorld_->getBlockIfLoaded(hx, hy, hz, hid)) return;
        if (block::Blocks::fromRawId(hid).name != name) return;
        const std::string key = block::Blocks::stateKeyOf(
            static_cast<block::BlockId>(hid));
        if (key.empty()) return;
        std::unordered_map<std::string, std::string> props;
        std::size_t start = 0;
        while (start <= key.size()) {
            const std::size_t sep = key.find(';', start);
            const std::string kv = key.substr(
                start, sep == std::string::npos ? std::string::npos : sep - start);
            const std::size_t eq = kv.find('=');
            if (eq != std::string::npos)
                props[kv.substr(0, eq)] = kv.substr(eq + 1);
            if (sep == std::string::npos) break;
            start = sep + 1;
        }
        props["open"] = open ? "true" : "false";
        const std::uint16_t next = static_cast<std::uint16_t>(
            block::Blocks::stateId(name, props));
        if (serverWorld_->setBlockIfLoaded(hx, hy, hz, next)) {
            sendBlockUpdate(hx, hy, hz, next, playerDimension_);
        }
    };
    setHalf(x, y, z);
    // Doors are two blocks tall — apply to the other half as well.
    const std::string key = block::Blocks::stateKeyOf(static_cast<block::BlockId>(id));
    setHalf(x, y + (key.find("half=upper") != std::string::npos ? -1 : 1), z);
    return true;
}

} // namespace server
