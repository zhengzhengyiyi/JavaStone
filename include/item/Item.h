#pragma once

#include "util/UseAction.h"

#include <cstdint>
#include <functional>
#include <memory>
#include <optional>

namespace inventory {
class ItemStack;
class PlayerInventory;
struct ItemDefinition;
}

namespace server::world {
class ServerWorld;
}

namespace block {
struct BlockDefinition;
}

namespace item {

// Java: ActionResult — PASS lets other hands/logic try, FAIL stops,
// SUCCESS consumed the interaction.
enum class ActionResult {
    PASS,
    FAIL,
    SUCCESS
};

// Java: FoodComponent (net.minecraft.item.FoodComponent).
struct FoodComponent {
    int hunger = 0;
    float saturationModifier = 0.0f;
    bool meat = false;
    bool alwaysEdible = false;
    bool snack = false;
    // Java FoodComponent.usingConvertsTo — item left in the slot after
    // eating (stews leave a bowl). 0 = the food is simply consumed.
    int usingConvertsToItem = 0;
};

// Player vitals the item may read/modify, like LivingEntity's food stats.
struct PlayerVitals {
    float health = 20.0f;
    float maxHealth = 20.0f;
    int foodLevel = 20;
    float saturation = 5.0f;
    // Java Entity.air / getMaxAir (player max air = 300 ticks).
    int air = 300;

    bool canConsume(bool alwaysEdible) const {
        return alwaysEdible || foodLevel < 20;
    }
};

// Java: ItemUsageContext — everything an item needs to act on the world.
// For useOnBlock the blockX/Y/Z/face/hit* fields carry the clicked block;
// for use() they are unused and the item raycasts from the player's eyes.
struct ItemUsageContext {
    server::world::ServerWorld* world = nullptr;
    inventory::ItemStack* stack = nullptr;          // held stack, mutable
    inventory::PlayerInventory* inventory = nullptr; // for bucket swaps
    int slot = -1;                                   // hotbar slot index
    int hand = 0;

    double playerX = 0.0;
    double playerY = 0.0;
    double playerZ = 0.0;
    float yaw = 0.0f;
    float pitch = 0.0f;
    bool creative = false;
    // Java LivingEntity.isFallFlying for the using player — FireworkItem.use
    // only succeeds while gliding (elytra). Server-maintained flag.
    bool fallFlying = false;
    // Current overworld rain (server weather state) — TridentItem.use
    // lets riptide tridents start only in water or rain.
    bool weatherRaining = false;

    int blockX = 0;
    int blockY = 0;
    int blockZ = 0;
    int face = 0;
    float hitX = 0.5f;
    float hitY = 0.5f;
    float hitZ = 0.5f;
    // BlockItem::useOnBlock records the cell the block was placed into
    // (-1 = no placement) so the server can fire placed_block.
    int placedX = -1;
    int placedY = -1;
    int placedZ = -1;
    // BucketItem::consumeOrSwap records the filled-bucket item id when the
    // use fills a bucket (-1 = none) so the server can fire filled_bucket.
    int filledBucketItemId = -1;

    PlayerVitals* vitals = nullptr;
    // Java PlayerEntity.abilities.invulnerable — creative/spectator
    // players can always consume food (canConsume short-circuit).
    bool invulnerable = false;
    // Sends a block update to the client (IntegratedServer::sendBlockUpdate).
    std::function<void(int, int, int, std::uint16_t)> notifyBlockChanged;
    // Sends the updated held stack to the client (slot sync packet).
    std::function<void()> notifyStackChanged;
    // EyeOfEnderItem: locates the nearest stronghold, spawns the homing
    // eye entity and returns true when one was found (server-only).
    std::function<bool()> throwEyeOfEnder;
    // EnderPearlItem: spawns the thrown pearl projectile (server-only).
    std::function<bool()> throwEnderPearl;
    // WrittenBookItem: server asks the client to open the read-only
    // BookScreen (Java ServerPlayerEntity.openEditBookScreen ->
    // OpenWrittenBookS2CPacket).
    std::function<void()> openWrittenBook;
    // PotionItem: applies a brewed potion's status effects by NBT
    // Potion string (server maps it through potionEffectsFor).
    // Java PotionUtil.getPotionEffects(stack): registry potion effects
    // plus CustomPotionEffects — the whole stack is passed so custom
    // effects and custom colors apply.
    std::function<void(const inventory::ItemStack& stack)> applyPotionType;
    // PotionItem (splash/lingering): spawns the thrown potion projectile
    // carrying the stack's potionType (server-only). Returns true when
    // the projectile was spawned.
    std::function<bool(const inventory::ItemStack& stack)> throwPotion;
    // ThrowableItem (snowball/egg/experience_bottle): spawns the thrown
    // item projectile — kind is "snowball", "egg" or
    // "experience_bottle" (server-only). Returns true on spawn.
    std::function<bool(const std::string& kind)> throwItemEntity;
    // EndCrystalItem.useOnBlock: validates the entity box, spawns the
    // crystal and triggers the dragon respawn check (server-only).
    // bx/by/bz = the clicked block; false = placement rejected.
    std::function<bool(int blockX, int blockY, int blockZ)> spawnEndCrystal;
    // BoatItem: spawns the boat entity at the raycast hit and consumes
    // the item (server-only). boatType is the wood name ("oak" ...).
    std::function<bool(const std::string& boatType, double x, double y,
                       double z, float yaw)> spawnBoat;
    // FireworkItem: launches the FireworkEntity rocket (server-only).
    // `attached` = Java wasShotByEntity (use() while fall flying — the
    // rocket follows the shooter); free rockets (useOnBlock) simulate
    // their ballistic tick from x/y/z. The stack carries the firework
    // NBT (Flight + Explosions) for lifeTime and burst damage.
    std::function<void(bool attached, const inventory::ItemStack& stack,
                       double x, double y, double z)> launchFirework;
};

/**
 * Item is the base class for every item, like Java's net.minecraft.item.Item.
 * Behaviour lives in subclasses (BlockItem, BucketItem, FoodItem, ...);
 * ItemRegistry::itemForId() returns the instance for an item id.
 */
class Item {
public:
    explicit Item(int id) : id_(id) {}
    virtual ~Item() = default;

    int getId() const { return id_; }
    virtual int getMaxCount() const;
    virtual util::UseAction getUseAction() const { return util::UseAction::NONE; }
    // Java: Item.getMaxUseTime — ticks the item may be "used" before
    // finishUsing fires (32 for food). 0 = instant.
    virtual int getMaxUseTime() const { return 0; }
    // Java ItemCooldownManager.set calls inside item use() — ticks the
    // item is locked after a successful use (chorus fruit / ender pearl
    // use 20). 0 = no cooldown.
    virtual int getUseCooldownTicks() const { return 0; }

    virtual bool isFood() const { return food_.has_value(); }
    virtual const FoodComponent* getFoodComponent() const {
        return food_ ? &*food_ : nullptr;
    }
    void setFoodComponent(FoodComponent food) { food_ = std::move(food); }

    // Java: Item.useOnBlock — right-click on a block.
    virtual ActionResult useOnBlock(ItemUsageContext& /*context*/) {
        return ActionResult::PASS;
    }

    // Java: Item.use — right-click in air / after useOnBlock PASSes.
    // Default implements the food "start eating" behaviour.
    virtual ActionResult use(ItemUsageContext& context);

    // Java: Item.finishUsing — called when maxUseTime elapses.
    // Default consumes one item and applies the food component.
    virtual void finishUsing(ItemUsageContext& context);

    // Java: Item.getMiningSpeed / Item.isEffectiveOn — tool-dependent block
    // breaking speed and the 30-vs-100 break-progress divisor.
    virtual float getMiningSpeed(const block::BlockDefinition& /*block*/) const {
        return 1.0f;
    }
    virtual bool isEffectiveOn(const block::BlockDefinition& /*block*/) const {
        return false;
    }

    // Java ArmorItem: which armor slot this equips into (-1 = not armor),
    // plus protection points and toughness for damage reduction.
    virtual int getArmorSlot() const { return -1; }
    virtual int getArmorPoints() const { return 0; }
    virtual float getArmorToughness() const { return 0.0f; }

    // Java's Items.register analogue: builds the right subclass for a
    // registry definition (block -> BlockItem, bucket -> BucketItem,
    // food table -> FoodItem, otherwise plain Item).
    static std::unique_ptr<Item> forDefinition(
        const inventory::ItemDefinition& def);

protected:
    int id_ = 0;
    std::optional<FoodComponent> food_;
};

} // namespace item
