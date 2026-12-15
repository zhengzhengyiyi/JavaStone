#include "server/command/ReplaceItemCommand.h"
#include "server/command/BlockNames.h"
#include "server/command/CommandArgs.h"
#include "inventory/ItemRegistry.h"
#include "inventory/PlayerInventory.h"

#include <algorithm>
#include <cctype>
#include <string>

namespace server::command {

namespace {

// Java ItemSlotArgumentType names -> our unified PlayerInventory index
// (0-35 main, 36-39 armor, 40 off-hand). Returns -1 for slots that don't
// exist here (container.*, enderchest.*, villager.*, horse.*).
int entitySlotIndex(const std::string& slot,
                    const inventory::PlayerInventory* inventory) {
    if (slot == "weapon" || slot == "weapon.mainhand") {
        return inventory ? inventory->getSelectedSlot() : -1;
    }
    if (slot == "weapon.offhand") {
        return inventory::PlayerInventory::OFFHAND_INDEX;
    }
    if (slot == "armor.head") return inventory::PlayerInventory::ARMOR_BASE + 0;
    if (slot == "armor.chest") return inventory::PlayerInventory::ARMOR_BASE + 1;
    if (slot == "armor.legs") return inventory::PlayerInventory::ARMOR_BASE + 2;
    if (slot == "armor.feet") return inventory::PlayerInventory::ARMOR_BASE + 3;
    const auto parseIndexed = [](const std::string& prefix,
                                 const std::string& value,
                                 int base, int max) -> int {
        if (value.compare(0, prefix.size(), prefix) != 0) return -2;
        const std::string num = value.substr(prefix.size());
        if (num.empty() ||
            !std::all_of(num.begin(), num.end(),
                         [](char c) { return std::isdigit(c); })) {
            return -2;
        }
        const int index = std::stoi(num);
        return index >= 0 && index <= max ? base + index : -1;
    };
    if (slot.compare(0, 7, "hotbar.") == 0) {
        return parseIndexed("hotbar.", slot, 0, 8);
    }
    if (slot.compare(0, 10, "inventory.") == 0) {
        return parseIndexed("inventory.", slot, 9, 35);
    }
    return -1;
}

// container.N -> chest slot N (0-26). Other names aren't applicable to
// our chest-only block inventories.
int blockSlotIndex(const std::string& slot) {
    if (slot.compare(0, 10, "container.") != 0) return -1;
    const std::string num = slot.substr(10);
    if (num.empty() ||
        !std::all_of(num.begin(), num.end(),
                     [](char c) { return std::isdigit(c); })) {
        return -1;
    }
    const int index = std::stoi(num);
    return index >= 0 && index < 27 ? index : -1;
}

} // namespace

CommandResult ReplaceItemCommand::execute(const CommandSource& source,
                                          const std::vector<std::string>& arguments) {
    if (arguments.size() < 4) {
        return {false, "Usage: /replaceitem entity <targets> <slot> <item> [count]\n"
                       "       /replaceitem block <x> <y> <z> <slot> <item> [count]"};
    }
    const std::string& mode = arguments[0];

    if (mode == "entity") {
        // Grammar: entity <targets> <slot> <item> [count]
        // Java: targets is EntityArgumentType.entities(); only entities
        // that can hold the slot (players in our model) are modified.
        if (arguments.size() != 4 && arguments.size() != 5) {
            return {false, "Usage: /replaceitem entity <targets> <slot> <item> [count]"};
        }
        std::vector<SelectorEntity> targets;
        std::string targetError;
        if (!resolveEntityTargets(source, arguments[1], targets, targetError)) {
            return {false, targetError};
        }
        if (std::none_of(targets.begin(), targets.end(),
                         [](const SelectorEntity& e) { return e.isPlayer; })) {
            return {false, "Cannot replace items on targets"};
        }
        if (!source.inventory) {
            return {false, "Cannot replace items on targets"};
        }
        const int slot = entitySlotIndex(arguments[2], source.inventory);
        if (slot < 0) {
            return {false, "Slot not applicable for entity: " + arguments[2]};
        }
        const inventory::ItemDefinition* def =
            inventory::ItemRegistry::byNameOrId(arguments[3]);
        if (!def) {
            return {false, "Unknown item: " + arguments[3]};
        }
        int count = 1;
        if (arguments.size() == 5) {
            try {
                count = std::stoi(arguments[4]);
            } catch (const std::exception&) {
                return {false, "Invalid count: " + arguments[4]};
            }
            // Java IntegerArgumentType.integer(1): no upper bound.
            if (count < 1) {
                return {false, "Count must be at least 1"};
            }
        }
        source.inventory->setSlotByIndex(slot, inventory::ItemStack(def->id, count));
        if (source.sendInventorySlot) {
            source.sendInventorySlot(slot, source.inventory->getSlotByIndex(slot));
        }
        const std::string targetName =
            source.playerName.empty() ? arguments[1] : source.playerName;
        return {true, "Replaced slot " + arguments[2] + " on " + targetName +
                          " with " + def->displayName};
    }

    if (mode == "block") {
        // Grammar: block <x> <y> <z> <slot> <item> [count]
        if (arguments.size() != 6 && arguments.size() != 7) {
            return {false, "Usage: /replaceitem block <x> <y> <z> <slot> <item> [count]"};
        }
        if (!source.replaceBlockItem) {
            return {false, "Replaceitem block requires a server source."};
        }
        const int slot = blockSlotIndex(arguments[4]);
        if (slot < 0) {
            return {false, "Slot not applicable for block: " + arguments[4]};
        }
        const inventory::ItemDefinition* def =
            inventory::ItemRegistry::byNameOrId(arguments[5]);
        if (!def) {
            return {false, "Unknown item: " + arguments[5]};
        }
        int count = 1;
        if (arguments.size() == 7) {
            try {
                count = std::stoi(arguments[6]);
            } catch (const std::exception&) {
                return {false, "Invalid count: " + arguments[6]};
            }
            // Java IntegerArgumentType.integer(1): no upper bound.
            if (count < 1) {
                return {false, "Count must be at least 1"};
            }
        }
        try {
            const int x = static_cast<int>(parseCoordinateArg(arguments[1], source.x));
            const int y = static_cast<int>(parseCoordinateArg(arguments[2], source.y));
            const int z = static_cast<int>(parseCoordinateArg(arguments[3], source.z));
            return source.replaceBlockItem(x, y, z, slot, def->id, count);
        } catch (const std::exception&) {
            return {false, "Invalid coordinates or item"};
        }
    }

    return {false, "Usage: /replaceitem entity|block ..."};
}

std::vector<std::string> ReplaceItemCommand::suggest(const std::string& command,
                                                     int /*cursorPos*/,
                                                     const CommandSource& source) {
    const auto args = splitCommandArgs(command);
    std::vector<std::string> suggestions;
    std::string head = args.empty() ? "/replaceitem" : args[0];
    for (size_t i = 1; i < args.size(); ++i) head += " " + args[i];

    static const char* kEntitySlots[] = {
        "weapon", "weapon.mainhand", "weapon.offhand",
        "armor.head", "armor.chest", "armor.legs", "armor.feet",
        "hotbar.0", "hotbar.1", "hotbar.2", "inventory.0",
    };
    static const char* kBlockSlots[] = {"container.0", "container.1", "container.2"};

    if (args.size() == 1) {
        suggestions.push_back(head + " entity ");
        suggestions.push_back(head + " block ");
    } else if (args.size() == 2 && (args[1] == "entity" || args[1] == "block")) {
        const bool entity = args[1] == "entity";
        const std::string prefix = "/replaceitem " + args[1] + " ";
        if (entity) {
            for (const char* target : {"@s", "@p", "@a", "@r"}) {
                suggestions.push_back(prefix + target + " ");
            }
            if (!source.playerName.empty()) {
                suggestions.push_back(prefix + source.playerName + " ");
            }
        } else {
            suggestions.push_back(prefix + "~ ~ ~ ");
        }
    } else if (args.size() == 3 && args[1] == "entity") {
        for (const char* slot : kEntitySlots) {
            suggestions.push_back("/replaceitem entity " + std::string(args[2]) + " " + slot);
        }
    } else if (args.size() == 4 && args[1] == "entity") {
        for (const auto& identifier : inventory::ItemRegistry::identifiers()) {
            suggestions.push_back("/replaceitem entity " + args[2] + " " + args[3] +
                                  " " + identifier);
        }
    } else if (args.size() == 3 && args[1] == "block") {
        for (const char* slot : kBlockSlots) {
            suggestions.push_back("/replaceitem block ~ ~ ~ " + std::string(slot));
        }
    } else if (args.size() == 4 && args[1] == "block") {
        suggestions.push_back("/replaceitem block " + args[2] + " " + args[3] +
                              " container.0");
    }
    (void)head;
    return suggestions;
}

} // namespace server::command
