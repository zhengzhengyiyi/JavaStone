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


void IntegratedServer::openAnvil(::world::Dimension dimension, int x, int y,
                                 int z) {
    const int dimInt = static_cast<int>(dimension);
    const auto key = std::make_tuple(dimInt, x, y, z);
    std::array<inventory::ItemStack, 3> snapshot;
    {
        std::lock_guard<std::mutex> lock(anvilMutex_);
        AnvilData& data = anvils_[key];
        snapshot[0] = data.inputs[0];
        snapshot[1] = data.inputs[1];
        snapshot[2] = data.result;
        data.synced[0] = data.inputs[0];
        data.synced[1] = data.inputs[1];
        data.synced[2] = data.result;
        data.syncedCost = data.levelCost;
        data.syncedValid = true;
        openAnvilKey_ = key;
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
        std::lock_guard<std::mutex> lock(brewingMutex_);
        openBrewingKey_.reset();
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
    packet->containerSlots = 3;
    packet->containerType = 7; // Registry.CONTAINER "anvil"
    packet->title = "Anvil";
    packet->items.assign(snapshot.begin(), snapshot.end());
    {
        std::lock_guard<std::mutex> lock(networkSendMutex_);
        if (networkHandler_) networkHandler_->sendPacket(packet);
    }
}



// Java AnvilContainer.updateResult: material/same-item repair, enchantment
// merging (books and same-item tools), rename, level cost, prior-work and
// "Too Expensive" rules. Prior-work repair cost (AnvilRepairCost NBT) is
// not modeled — every stack counts as fresh.
void IntegratedServer::updateAnvilResult(AnvilData& data) {
    data.result = inventory::ItemStack{};
    data.levelCost = 0;
    data.rightConsumed = 0;

    const auto& left = data.inputs[0];
    const auto& right = data.inputs[1];
    if (left.isEmpty()) return;

    const int maxDamage = inventory::itemMaxDamage(left.item);
    const bool creative = networkHandler_ &&
        networkHandler_->gameModeId() == 1;
    inventory::ItemStack out = left;
    int opCost = 0;   // Java 'i' — repair/enchant/rename operation cost

    // Enchantments live in storedEnchantments on enchanted books and in
    // enchantments everywhere else (Java EnchantmentHelper.getEnchantments).
    auto enchList = [](inventory::ItemStack& s) -> std::vector<enchantment::Slot>& {
        const auto* def = inventory::ItemRegistry::byId(s.item);
        return (def && def->identifier == "minecraft:enchanted_book")
            ? s.storedEnchantments : s.enchantments;
    };
    auto levelOf = [&](const std::vector<enchantment::Slot>& list, int id) {
        for (const auto& e : list) if (e.id == id) return e.level;
        return 0;
    };

    if (!right.isEmpty()) {
        const auto* rightDef = inventory::ItemRegistry::byId(right.item);
        const bool rightBook = rightDef &&
            rightDef->identifier == "minecraft:enchanted_book" &&
            !right.storedEnchantments.empty();
        const auto* leftDef = inventory::ItemRegistry::byId(left.item);
        const bool leftBook = leftDef &&
            leftDef->identifier == "minecraft:enchanted_book";

        if (maxDamage > 0 &&
            inventory::anvilMaterialRepairsItem(left.item, right.item)) {
            // Java canRepair branch: material restores up to maxDamage/4
            // per item; no enchantment merging happens here.
            if (left.damage <= 0) return;
            int damage = left.damage;
            int used = 0;
            while (damage > 0 && used < right.count) {
                const int chunk = std::min(damage, maxDamage / 4);
                if (chunk <= 0) break;
                damage -= chunk;
                ++used;
            }
            if (used == 0) return;
            out.damage = damage;
            opCost += used;
            data.rightConsumed = used;
        } else {
            const bool sameDamageable = right.item == left.item && maxDamage > 0;
            if (!rightBook && !sameDamageable) return; // result stays empty

            // Same-item damage combine (Java: damageable && !book).
            if (maxDamage > 0 && !rightBook) {
                const int remainingLeft = maxDamage - left.damage;
                const int bonus = (maxDamage - right.damage) +
                                  maxDamage * 12 / 100;
                int newDamage = maxDamage - (remainingLeft + bonus);
                if (newDamage < 0) newDamage = 0;
                if (newDamage < left.damage) {
                    out.damage = newDamage;
                    opCost += 2;
                }
            }

            // Java enchantment merge: map2 = right's enchantments
            // (stored for books, regular otherwise).
            const std::vector<enchantment::Slot>& rightEnchants = rightBook
                ? right.storedEnchantments : right.enchantments;
            if (!rightEnchants.empty()) {
                auto& dst = enchList(out);
                bool anyApplied = false;
                bool anyRejected = false;
                for (const auto& incoming : rightEnchants) {
                    if (incoming.id < 0 || incoming.id >= enchantment::COUNT ||
                        incoming.level <= 0) continue;
                    const enchantment::Def& def = enchantment::def(incoming.id);
                    const int q = levelOf(dst, incoming.id);
                    int r = (q == incoming.level)
                        ? incoming.level + 1
                        : std::max(incoming.level, q);
                    // Java bl4: acceptable on the left item, always true
                    // for enchanted_book targets and creative players.
                    bool acceptable = leftBook || creative ||
                        enchantment::isAcceptableItem(incoming.id, left.item);
                    // Same-family enchant already present -> reject the
                    // incoming one (+1 cost per conflict, Java ++i).
                    for (const auto& e : dst) {
                        if (e.id == incoming.id) continue;
                        if (!enchantment::compatible(incoming.id, e.id)) {
                            acceptable = false;
                            ++opCost;
                        }
                    }
                    if (!acceptable) {
                        anyRejected = true;
                        continue;
                    }
                    anyApplied = true;
                    if (r > def.maxLevel) r = def.maxLevel;
                    auto it = std::find_if(dst.begin(), dst.end(),
                        [&](const enchantment::Slot& s) {
                            return s.id == incoming.id; });
                    if (it != dst.end()) it->level = r;
                    else dst.push_back({incoming.id, r});
                    // Java cost: weight table * level, halved for book
                    // right inputs (min 1).
                    int s;
                    switch (def.weight) {
                        case 10: s = 1; break;
                        case 5:  s = 2; break;
                        case 2:  s = 4; break;
                        default: s = 8; break;
                    }
                    if (rightBook) s = std::max(1, s / 2);
                    opCost += s * r;
                    if (left.count > 1) opCost = 40;
                }
                // Java: rejected enchants only -> no result.
                if (anyRejected && !anyApplied) return;
            }
            // Merge path consumes the whole right stack (field_7776 == 0).
            data.rightConsumed = right.count;
        }
    }

    // Java rename: blank field strips a custom name; a different name
    // costs 1. Comparison is against the current display name.
    const bool blank =
        data.rename.find_first_not_of(" \t") == std::string::npos;
    if (blank) {
        if (!left.customName.empty()) {
            out.customName.clear();
            opCost += 1;
        }
    } else {
        std::string display = left.customName;
        if (display.empty()) {
            if (const auto* def = inventory::ItemRegistry::byId(left.item))
                display = def->displayName;
        }
        if (data.rename != display) {
            out.customName = data.rename;
            opCost += 1;
        }
    }

    // Java: no operations -> no result.
    if (opCost <= 0) return;

    data.result = out;
    data.levelCost = opCost;
    // Java: at 40+ levels the result is "Too Expensive!" unless creative.
    if (data.levelCost >= 40 && !creative) {
        data.result = inventory::ItemStack{};
    }
}



// Push changed anvil slots + level-cost property to the open client
// (private sync id 1, same channel as the furnace).
// Caller must hold anvilMutex_.
void IntegratedServer::syncAnvil(
    const std::tuple<int, int, int, int>& key) {
    if (!networkHandler_) return;
    auto it = anvils_.find(key);
    if (it == anvils_.end() || !openAnvilKey_ || *openAnvilKey_ != key)
        return;
    AnvilData& data = it->second;
    const inventory::ItemStack cur[3] = {data.inputs[0], data.inputs[1],
                                         data.result};
    for (int s = 0; s < 3; ++s) {
        const auto& prev = data.synced[s];
        const bool same = cur[s].item == prev.item &&
                          cur[s].count == prev.count &&
                          cur[s].damage == prev.damage &&
                          cur[s].customName == prev.customName;
        if (same) continue;
        data.synced[s] = cur[s];
        auto packet = std::make_shared<
            ::network::packet::s2c::play::ContainerSlotUpdateS2CPacket>();
        packet->syncId = 1;
        packet->slot = s;
        packet->stack = cur[s];
        std::lock_guard<std::mutex> sendLock(networkSendMutex_);
        networkHandler_->sendPacket(packet);
    }
    if (data.syncedCost != data.levelCost) {
        data.syncedCost = data.levelCost;
        auto packet = std::make_shared<
            ::network::packet::s2c::play::ContainerPropertyUpdateS2CPacket>();
        packet->syncId = 1;
        packet->propertyId = 0;
        packet->value = data.levelCost;
        std::lock_guard<std::mutex> sendLock(networkSendMutex_);
        networkHandler_->sendPacket(packet);
    }
    data.syncedValid = true;
}



void IntegratedServer::handleRenameItem(const std::string& name) {
    std::lock_guard<std::mutex> lock(anvilMutex_);
    if (!openAnvilKey_) return;
    auto it = anvils_.find(*openAnvilKey_);
    if (it == anvils_.end()) return;
    AnvilData& data = it->second;
    if (data.rename == name) return;
    data.rename = name;
    updateAnvilResult(data);
    syncAnvil(*openAnvilKey_);
}

} // namespace server
