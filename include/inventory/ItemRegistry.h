#pragma once

#include "block/Blocks.h"
#include "util/Registry.h"

#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace item { class Item; }

namespace inventory {

/**
 * ItemDefinition mirrors Java's Item registry entry.
 * Items either map to a placeable block (block holds the namespaced block
 * name, resolved through Blocks::fromName like Java's block registry) or
 * carry a flat itemTexture icon (tools, food, misc).
 */
struct ItemDefinition {
    int id = 0;
    std::string identifier;   // namespaced id, e.g. "minecraft:dirt"
    std::string displayName;  // e.g. "Dirt"
    std::optional<std::string> block;  // namespaced placeable block name
    std::string itemTexture;  // flat icon asset path, empty when block is set
    int maxCount = 64;
    std::string creativeTab;  // Java ItemGroup keys, e.g. "building", "food"
};

/**
 * ItemRegistry is the single source of truth for items, like Java's Registries.ITEM.
 * Command suggestions, the creative inventory, and /give all read from this table.
 */
class ItemRegistry {
public:
    // The item registry — Java's Registries.ITEM. Seeded from the static
    // item table; registerItem() is the Registry.register equivalent and
    // returns the stored definition.
    static util::Registry<ItemDefinition>& registry();
    static ItemDefinition& registerItem(ItemDefinition def);
    static std::vector<ItemDefinition> all();
    static const ItemDefinition* byId(int id);
    // The item behaviour object for an id (Java: ItemStack.getItem()).
    // Lazily built via item::Item::forDefinition; never null for valid ids.
    static item::Item* itemForId(int id);
    static const ItemDefinition* byIdentifier(std::string_view identifier);
    // Accepts "minecraft:dirt", "dirt", or a decimal item id (for /give parsing).
    static const ItemDefinition* byNameOrId(std::string_view name);
    static std::string displayNameForId(int id);
    static std::vector<std::string> identifiers();
    // Points the registry at the assets root so item icons can be resolved
    // from the model JSONs under assets/minecraft/models/item (client only).
    static void initialize(const std::filesystem::path& assetRoot);
};

// Kept for existing call sites; resolves through ItemRegistry.
std::optional<std::uint16_t> blockIdForItem(int itemId);

// Texture triple (top, xSide, zSide) for rendering a block as an item icon.
struct BlockIconTextures {
    std::string top;
    std::string xSide;
    std::string zSide;
};
BlockIconTextures blockIconTextures(block::BlockId id);

// Resolved icon for an item, driven by its model JSON like Java's ModelLoader:
// parent "block/..." renders as a textured block cube, anything else with a
// textures.layer0 renders as a flat sprite. Falls back to the registry's
// block/itemTexture fields when no usable model JSON exists.
struct ItemIcon {
    bool blockCube = false;
    BlockIconTextures block;
    std::string sprite; // asset path like "minecraft/textures/item/dirt.png"
};
ItemIcon iconForItem(int itemId);

// First-person display transform from the item model JSON chain, like Java's
// ModelTransformation display.firstperson_righthand/lefthand. rotation is in
// degrees (XYZ euler), translation in pixels (1/16 block), scale is raw.
struct ItemDisplayTransform {
    float rotation[3] = {0.0f, 0.0f, 0.0f};
    float translation[3] = {0.0f, 0.0f, 0.0f};
    float scale[3] = {1.0f, 1.0f, 1.0f};
    bool valid = false;
};
ItemDisplayTransform firstPersonDisplayTransform(int itemId, bool leftHand);
// Same lookup for display.thirdperson_righthand/lefthand (falls back to
// "thirdperson"), used for items held by other players.
ItemDisplayTransform thirdPersonDisplayTransform(int itemId, bool leftHand);

// Java FuelRegistry values in ticks: how long one item burns in a furnace.
// 0 = not fuel. Shared by the server's furnace tick and the client GUI's
// shift-click quick-move (fuel stacks route to the fuel slot).
int fuelBurnTimeTicks(int itemId);

// Java Item.getMaxDamage for damageable items (tools, armor, bows...);
// 0 = the item has no durability (not anvil-repairable by damage).
int itemMaxDamage(int itemId);

// Java anvil material repair (Item.canRepair / getRepairIngredient):
// true when materialId is a valid repair material for targetId.
// Same-item stack repair is handled separately by the caller.
bool anvilMaterialRepairsItem(int targetId, int materialId);

} // namespace inventory
