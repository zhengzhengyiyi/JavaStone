#pragma once

// File-local helpers shared by the IntegratedServer*.cpp translation
// units. These were the anonymous-namespace utilities of the original
// monolithic IntegratedServer.cpp; they live in `namespace server` as
// inline functions so member functions can keep calling them unqualified.

#include <algorithm>
#include <cstdint>
#include <random>
#include <string>
#include <unordered_map>

#include "block/BlockClass.h"
#include "block/Blocks.h"
#include "entity/EntityType.h"
#include "inventory/ItemRegistry.h"
#include "inventory/ItemStack.h"
#include "inventory/PlayerInventory.h"
#include "server/command/BlockNames.h"
#include "village/VillagerData.h"

namespace server {

inline bool isNetherPortalBlock(std::uint16_t blockId) {
    return block::Blocks::fromRawId(blockId).name == "minecraft:nether_portal";
}

inline bool isEndPortalBlock(std::uint16_t blockId) {
    return block::Blocks::fromRawId(blockId).name == "minecraft:end_portal";
}

// Villager-trade inventory helpers: Java MerchantScreen pulls buy items
// from anywhere in the player inventory and delivers the sell stack.
// Only the 36 main slots participate (armor/offhand excluded, matching
// Java's tradeable inventory).
inline int countInventoryItem(const inventory::PlayerInventory& inv, int itemId) {
    int total = 0;
    for (const auto& stack : inv.main)
        if (!stack.isEmpty() && stack.item == itemId) total += stack.count;
    return total;
}

inline bool removeInventoryItem(inventory::PlayerInventory& inv, int itemId, int count) {
    if (countInventoryItem(inv, itemId) < count) return false;
    int remaining = count;
    for (auto& stack : inv.main) {
        if (stack.isEmpty() || stack.item != itemId) continue;
        const int take = std::min(stack.count, remaining);
        stack.count -= take;
        remaining -= take;
        if (stack.count <= 0) stack = inventory::ItemStack{};
        if (remaining <= 0) break;
    }
    return true;
}

inline void addInventoryItem(inventory::PlayerInventory& inv, int itemId, int count) {
    const int maxStack = inventory::ItemRegistry::byId(itemId)
        ? inventory::ItemRegistry::byId(itemId)->maxCount : 64;
    // Merge into existing stacks first (Java ItemEntity merge behavior).
    for (auto& stack : inv.main) {
        if (count <= 0) break;
        if (stack.isEmpty() || stack.item != itemId || stack.count >= maxStack)
            continue;
        const int space = maxStack - stack.count;
        const int add = std::min(space, count);
        stack.count += add;
        count -= add;
    }
    for (auto& stack : inv.main) {
        if (count <= 0) break;
        if (!stack.isEmpty()) continue;
        const int add = std::min(maxStack, count);
        stack = inventory::ItemStack(itemId, add);
        count -= add;
    }
}

// Java spawns villagers unemployed; the brain's WORK activity walks them
// to an unclaimed job-site POI and claims it (claimJobSite assigns the
// profession). ~10% roll nitwit at spawn like Java's unemployed share —
// nitwits never claim sites. Seeded by entity id for determinism.
inline village::VillagerProfession rollVillagerProfession(int entityId) {
    std::mt19937 rng(static_cast<std::uint32_t>(entityId) * 2654435761u +
                     0x9e3779b9u);
    std::uniform_int_distribution<int> roll(0, 99);
    if (roll(rng) < 10) return village::VillagerProfession::Nitwit;
    return village::VillagerProfession::None;
}

// Java MobEntity.experiencePoints: HostileEntity drops 5, BlazeEntity 10,
// GhastEntity 5, WitchEntity 5; passive mobs drop none.
inline float mobExperiencePoints(const entity::EntityTypeDefinition& type) {
    if (type.category != entity::EntityTypeDefinition::Category::Monster)
        return 0.0f;
    // Java EnderDragonEntity drops XP orbs worth 12000 (first kill) or
    // 500 — awarded separately in the dead-entity sweep, not here.
    if (type.identifier == "minecraft:ender_dragon") return 0.0f;
    if (type.identifier == "minecraft:blaze") return 10.0f;
    return 5.0f;
}

// Resolves a "/setblock"-style spec ("name[prop=val,...]") to a block
// state id. Returns 0 when the name isn't a real block — stateId()
// auto-registers unknown names as variants, so validity is checked
// against the class table / registry first.
inline std::uint16_t commandBlockState(const std::string& spec, bool& ok) {
    ok = false;
    std::string name;
    std::unordered_map<std::string, std::string> props;
    server::command::parseBlockStateArg(spec, name, props);
    if (!block::blockClassFor(name) && !block::Blocks::contains(name)) {
        return 0;
    }
    const block::BlockId id = block::Blocks::stateId(name, props);
    if (id == block::BlockId::AIR && name != "minecraft:air" &&
        name != "minecraft:cave_air" && name != "minecraft:void_air") {
        return 0;
    }
    ok = true;
    return static_cast<std::uint16_t>(id);
}

inline bool isLapisStack(const inventory::ItemStack& stack) {
    if (stack.isEmpty()) return false;
    const auto* def = inventory::ItemRegistry::byId(stack.item);
    return def && def->identifier == "minecraft:lapis_lazuli";
}

inline bool isBookStack(const inventory::ItemStack& stack) {
    if (stack.isEmpty()) return false;
    const auto* def = inventory::ItemRegistry::byId(stack.item);
    return def && def->identifier == "minecraft:book";
}

inline int enchantedBookItemId() {
    if (const auto* def =
            inventory::ItemRegistry::byIdentifier("minecraft:enchanted_book"))
        return def->id;
    return 0;
}

} // namespace server
