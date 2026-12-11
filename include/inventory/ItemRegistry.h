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
    // Namespaced block name when the block model has real element geometry
    // (frames, slabs, stairs) — drawItemIcon renders it via the baked-model
    // path instead of the cube approximation. Empty = use block/sprite.
    std::string blockModelName;
    // Beds are Java builtin/entity items: the block model supplies the GUI
    // geometry, while first/third-person rendering uses the 64x64 entity skin.
    bool bedModel = false;
    std::string bedTexture;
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
// In-hand display transform like Java ItemRenderer.getHeldItemModel:
// the trident always uses the builtin/entity trident_in_hand model
// (trident_throwing while the use action is active, which only changes
// the third-person pose); every other item uses its regular model.
ItemDisplayTransform heldItemDisplayTransform(int itemId, bool leftHand,
                                              bool thirdPerson, bool inUse);

// Java FuelRegistry values in ticks: how long one item burns in a furnace.
// 0 = not fuel. Shared by the server's furnace tick and the client GUI's
// shift-click quick-move (fuel stacks route to the fuel slot).
int fuelBurnTimeTicks(int itemId);

// Java Item.getMaxDamage for damageable items (tools, armor, bows...);
// 0 = the item has no durability (not anvil-repairable by damage).
int itemMaxDamage(int itemId);

// Java Item.getMaxStackSize: 64 for most items, 16 for pearls/snowballs/
// eggs/bottles/signs/banners/beds/buckets, 1 for damageable gear,
// books, potions, music discs, boats, minecarts and other unstackables.
int itemMaxStackCount(int itemId);

// Java anvil material repair (Item.canRepair / getRepairIngredient):
// true when materialId is a valid repair material for targetId.
// Same-item stack repair is handled separately by the caller.
bool anvilMaterialRepairsItem(int targetId, int materialId);

// Java EntityAttributes.ATTACK_DAMAGE / ATTACK_SPEED totals for the
// held item: base values (1.0 damage, 4.0 speed) plus the item's
// attribute modifier. SwordItem/AxeItem/MiningToolItem/HoeItem/
// TridentItem contribute modifiers; everything else is the bare hand.
struct CombatAttributes {
    float attackDamage = 1.0f;
    float attackSpeed = 4.0f;
};
CombatAttributes combatAttributesForItem(int itemId);
// Java PlayerEntity.getAttackCooldownProgressPerTick equivalent:
// ticks needed for a full attack-cooldown charge = 20 / attackSpeed.
float attackCooldownTicks(const CombatAttributes& attrs);
// True for items Java classes as SwordItem (sweep attacks apply).
bool isSwordItem(int itemId);
// True for items with main-hand attack attribute modifiers (swords, axes,
// pickaxes, shovels, hoes, trident) — Java shows "When in main hand:"
// attribute lines in their tooltip.
bool hasAttackAttributes(int itemId);

} // namespace inventory
