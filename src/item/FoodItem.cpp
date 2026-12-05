#include "item/FoodItem.h"

#include "inventory/ItemRegistry.h"

#include <unordered_map>

namespace item {

namespace {

FoodComponent food(int hunger, float saturationModifier, bool meat = false,
                   bool alwaysEdible = false, bool snack = false) {
    return {hunger, saturationModifier, meat, alwaysEdible, snack};
}

const std::unordered_map<std::string, FoodComponent>& foodTable() {
    // Values from minecraftsource/net/minecraft/item/FoodComponents.java.
    static const std::unordered_map<std::string, FoodComponent> table = {
        {"minecraft:apple",             food(4, 0.3f)},
        {"minecraft:baked_potato",      food(5, 0.6f)},
        {"minecraft:beef",              food(3, 0.3f, true)},
        {"minecraft:beetroot",          food(1, 0.6f)},
        {"minecraft:beetroot_soup",     food(6, 0.6f)},
        {"minecraft:bread",             food(5, 0.6f)},
        {"minecraft:carrot",            food(3, 0.6f)},
        {"minecraft:chicken",           food(2, 0.3f, true)},
        {"minecraft:chorus_fruit",      food(4, 0.3f, false, true)},
        {"minecraft:cookie",            food(2, 0.1f)},
        {"minecraft:cooked_beef",       food(8, 0.8f, true)},
        {"minecraft:cooked_chicken",    food(6, 0.6f, true)},
        {"minecraft:cooked_mutton",     food(6, 0.8f, true)},
        {"minecraft:cooked_porkchop",   food(8, 0.8f, true)},
        {"minecraft:cooked_rabbit",     food(5, 0.6f, true)},
        {"minecraft:dried_kelp",        food(1, 0.3f, false, false, true)},
        {"minecraft:golden_apple",      food(4, 1.2f, false, true)},
        {"minecraft:golden_carrot",     food(6, 1.2f)},
        {"minecraft:melon_slice",       food(2, 0.3f)},
        {"minecraft:mushroom_stew",     food(6, 0.6f)},
        {"minecraft:mutton",            food(2, 0.3f, true)},
        {"minecraft:porkchop",          food(3, 0.3f, true)},
        {"minecraft:potato",            food(1, 0.3f)},
        {"minecraft:poisonous_potato",  food(2, 0.3f)},
        {"minecraft:pumpkin_pie",       food(8, 0.3f)},
        {"minecraft:rabbit",            food(3, 0.3f, true)},
        {"minecraft:rabbit_stew",       food(10, 0.6f)},
        {"minecraft:rotten_flesh",      food(4, 0.1f, true)},
        {"minecraft:spider_eye",        food(2, 0.8f)},
        {"minecraft:suspicious_stew",   food(6, 0.6f)},
        {"minecraft:sweet_berries",     food(2, 0.1f)},
    };
    return table;
}

} // namespace

int FoodItem::getUseCooldownTicks() const {
    if (const auto* def = inventory::ItemRegistry::byId(id_);
        def && def->identifier == "minecraft:chorus_fruit")
        return 20;
    return 0;
}

std::optional<FoodComponent> foodComponentFor(const std::string& identifier) {
    const auto it = foodTable().find(identifier);
    if (it == foodTable().end()) return std::nullopt;
    return it->second;
}

} // namespace item
