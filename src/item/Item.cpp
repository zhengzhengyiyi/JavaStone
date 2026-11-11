#include "item/Item.h"
#include "inventory/ItemRegistry.h"
#include "inventory/ItemStack.h"
#include "item/BlockItem.h"
#include "item/BucketItem.h"
#include "item/FoodItem.h"
#include "item/ArmorItem.h"
#include "item/FlintAndSteelItem.h"
#include "item/EyeOfEnderItem.h"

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
    if (auto food = foodComponentFor(id))
        return std::make_unique<FoodItem>(def.id, std::move(*food));
    return std::make_unique<Item>(def.id);
}

} // namespace item
