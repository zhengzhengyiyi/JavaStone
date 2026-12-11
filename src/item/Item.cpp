#include "item/Item.h"
#include "inventory/ItemRegistry.h"
#include "inventory/ItemStack.h"
#include "item/BlockItem.h"
#include "item/BucketItem.h"
#include "item/FoodItem.h"
#include "item/ArmorItem.h"
#include "item/FlintAndSteelItem.h"
#include "item/EyeOfEnderItem.h"
#include "item/EnderPearlItem.h"
#include "item/BowItem.h"
#include "item/ThrowableItem.h"
#include "item/EndCrystalItem.h"
#include "item/PotionItem.h"
#include "item/BookItem.h"
#include "item/ToolItem.h"
#include "item/ElytraItem.h"
#include "item/FireworkItem.h"
#include "item/BoatItem.h"
#include "item/TridentItem.h"
#include "item/ShieldItem.h"

#include <algorithm>

namespace item {

int Item::getMaxCount() const {
    if (const inventory::ItemDefinition* def =
            inventory::ItemRegistry::byId(id_))
        return def->maxCount;
    return 64;
}

ActionResult Item::use(ItemUsageContext& context) {
    // Java Item.use: food items start the eating use-action when the
    // player can consume (foodLevel < 20, or alwaysEdible).
    if (isFood() && context.vitals &&
        context.vitals->canConsume(food_->alwaysEdible))
        return ActionResult::SUCCESS;
    return ActionResult::PASS;
}

void Item::finishUsing(ItemUsageContext& context) {
    if (!food_ || !context.stack || !context.vitals) return;
    // Java LivingEntity.eatFood: consume one, then add hunger and
    // saturation (hunger * saturationModifier * 2, capped at foodLevel*2).
    if (!context.creative) {
        if (context.stack->count > 1) {
            --context.stack->count;
        } else {
            *context.stack = inventory::ItemStack();
        }
        // Java MushroomStewItem/SuspiciousStewItem.finishUsing: eating a
        // stew leaves a bowl in the slot instead of emptying it.
        if (context.stack->isEmpty() && food_->usingConvertsToItem != 0) {
            *context.stack = inventory::ItemStack(food_->usingConvertsToItem, 1);
        }
    }
    PlayerVitals& vitals = *context.vitals;
    vitals.foodLevel = std::min(20, vitals.foodLevel + food_->hunger);
    vitals.saturation = std::min(
        static_cast<float>(vitals.foodLevel) * 2.0f,
        vitals.saturation + food_->hunger * food_->saturationModifier * 2.0f);
    if (context.notifyStackChanged) context.notifyStackChanged();
}

std::unique_ptr<Item> Item::forDefinition(
    const inventory::ItemDefinition& def) {
    const std::string& id = def.identifier;
    if (def.block) return std::make_unique<BlockItem>(def.id);
    if (id == "minecraft:water_bucket")
        return std::make_unique<BucketItem>(def.id, "minecraft:water");
    if (id == "minecraft:lava_bucket")
        return std::make_unique<BucketItem>(def.id, "minecraft:lava");
    if (id == "minecraft:bucket")
        return std::make_unique<BucketItem>(def.id, std::nullopt);
    if (id == "minecraft:flint_and_steel")
        return std::make_unique<FlintAndSteelItem>(def.id);
    if (id == "minecraft:ender_eye")
        return std::make_unique<EyeOfEnderItem>(def.id);
    if (id == "minecraft:ender_pearl")
        return std::make_unique<EnderPearlItem>(def.id);
    // Java BowItem: draw-and-release arrow firing.
    if (id == "minecraft:bow")
        return std::make_unique<BowItem>(def.id);
    // Java TridentItem: SPEAR use action, charge for at least 10 ticks.
    if (id == "minecraft:trident")
        return std::make_unique<TridentItem>(def.id);
    // Java ShieldItem: BLOCK use action, raises to block frontal damage.
    if (id == "minecraft:shield")
        return std::make_unique<ShieldItem>(def.id);
    // Java SnowballItem/EggItem/ExperienceBottleItem (ThrownItemEntity).
    if (id == "minecraft:snowball")
        return std::make_unique<ThrowableItem>(def.id, "snowball");
    if (id == "minecraft:egg")
        return std::make_unique<ThrowableItem>(def.id, "egg");
    if (id == "minecraft:experience_bottle")
        return std::make_unique<ThrowableItem>(def.id, "experience_bottle");
    if (id == "minecraft:end_crystal")
        return std::make_unique<EndCrystalItem>(def.id);
    if (id == "minecraft:writable_book")
        return std::make_unique<WritableBookItem>(def.id);
    if (id == "minecraft:written_book")
        return std::make_unique<WrittenBookItem>(def.id);
    // Java PotionItem/SplashPotionItem/LingeringPotionItem: all drinkable.
    if (id == "minecraft:potion" || id == "minecraft:splash_potion" ||
        id == "minecraft:lingering_potion")
        return std::make_unique<PotionItem>(def.id);
    // Java BoatItem: "<wood>_boat" ids spawn BoatEntity of that type.
    const std::string itemShortName = id.substr(id.find(':') + 1);
    if (itemShortName.size() > 5 &&
        itemShortName.compare(itemShortName.size() - 5, 5, "_boat") == 0) {
        const std::string wood =
            itemShortName.substr(0, itemShortName.size() - 5);
        return std::make_unique<BoatItem>(def.id, wood);
    }
    // Java ElytraItem: chest equipment for fall flying (no armor points).
    if (id == "minecraft:elytra")
        return std::make_unique<ElytraItem>(def.id);
    // Java FireworkItem: elytra boost + block-launched rocket.
    if (id == "minecraft:firework_rocket")
        return std::make_unique<FireworkItem>(def.id);
    // Java ArmorItem: "<material>_<slot>" names. Protection values are
    // Java's ArmorMaterial.protectionAmounts per slot (head,chest,legs,feet)
    // and toughness from ArmorMaterial.toughness.
    static const struct ArmorMaterialInfo {
        const char* prefix;
        int protection[4];
        float toughness;
    } kArmorMaterials[] = {
        {"leather",   {1, 3, 2, 1}, 0.0f},
        {"chainmail", {2, 5, 4, 1}, 0.0f},
        {"iron",      {2, 6, 5, 2}, 0.0f},
        {"golden",    {2, 5, 3, 1}, 0.0f},
        {"diamond",   {3, 8, 6, 3}, 2.0f},
        {"turtle",    {2, 6, 5, 2}, 0.0f},
    };
    static const char* const kArmorSuffixes[] = {
        "helmet", "chestplate", "leggings", "boots"};
    const std::string shortName = id.substr(id.find(':') + 1);
    for (const auto& mat : kArmorMaterials) {
        for (int slot = 0; slot < 4; ++slot) {
            if (shortName == std::string(mat.prefix) + "_" + kArmorSuffixes[slot]) {
                return std::make_unique<ArmorItem>(
                    def.id, slot, mat.protection[slot], mat.toughness);
            }
        }
    }
    // Java ToolMaterials + PickaxeItem/AxeItem/ShovelItem/SwordItem/ShearsItem.
    // Hoes stay plain Item: HoeItem does not override mining speed/effectiveness.
    static const struct ToolMaterialInfo {
        const char* prefix;
        float speed;
        int level;
    } kToolMaterials[] = {
        {"wooden", 2.0f, 0}, {"stone", 4.0f, 1}, {"iron", 6.0f, 2},
        {"golden", 12.0f, 0}, {"diamond", 8.0f, 3},
    };
    static const struct ToolSuffixInfo {
        const char* suffix;
        ToolItem::Kind kind;
    } kToolSuffixes[] = {
        {"pickaxe", ToolItem::Kind::PICKAXE},
        {"axe", ToolItem::Kind::AXE},
        {"shovel", ToolItem::Kind::SHOVEL},
        {"sword", ToolItem::Kind::SWORD},
    };
    if (shortName == "shears") {
        return std::make_unique<ToolItem>(def.id, ToolItem::Kind::SHEARS,
                                          1.0f, 0);
    }
    for (const auto& mat : kToolMaterials) {
        for (const auto& tool : kToolSuffixes) {
            if (shortName ==
                std::string(mat.prefix) + "_" + tool.suffix) {
                return std::make_unique<ToolItem>(def.id, tool.kind,
                                                  mat.speed, mat.level);
            }
        }
    }
    if (auto food = foodComponentFor(id))
        return std::make_unique<FoodItem>(def.id, std::move(*food));
    return std::make_unique<Item>(def.id);
}

} // namespace item
