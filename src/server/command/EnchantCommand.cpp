#include "server/command/EnchantCommand.h"
#include "server/command/CommandArgs.h"

#include "enchantment/Enchantment.h"
#include "inventory/ItemRegistry.h"

#include <algorithm>
#include <sstream>

namespace server::command {

CommandResult EnchantCommand::execute(const CommandSource& source,
                                      const std::vector<std::string>& arguments) {
    // Java grammar: enchant <targets> <enchantment> [level]
    if (arguments.size() < 2 || arguments.size() > 3) {
        return {false, "Usage: /enchant <targets> <enchantment> [level]"};
    }

    // Targets: Java EntityArgumentType.entities() — full selector
    // grammar; only living entities with a main-hand stack can be
    // enchanted (players in our model).
    const std::string& target = arguments[0];
    std::vector<SelectorEntity> targets;
    std::string targetError;
    if (!resolveEntityTargets(source, target, targets, targetError)) {
        return {false, targetError};
    }

    // Enchantment argument: registry name, with or without the
    // "minecraft:" namespace prefix.
    std::string enchName = arguments[1];
    if (enchName.rfind("minecraft:", 0) == 0)
        enchName = enchName.substr(std::string("minecraft:").size());
    const enchantment::Def* enchDef = enchantment::defByName(enchName);
    if (!enchDef) {
        return {false, "Unknown enchantment: " + arguments[1]};
    }
    // defByName returns a pointer into the kDefs table; recover the id by
    // index arithmetic against def(0).
    const int enchIndex = static_cast<int>(enchDef - &enchantment::def(0));

    int level = 1;
    if (arguments.size() == 3) {
        try {
            level = std::stoi(arguments[2]);
        } catch (const std::exception&) {
            return {false, "Invalid level: " + arguments[2]};
        }
        if (level < 0) {
            return {false, "Level must be at least 0"};
        }
    }
    // Java EnchantCommand: only the upper bound is validated
    // (FAILED_LEVEL_EXCEPTION when level > getMaximumLevel()).
    if (level > enchDef->maxLevel) {
        return {false, std::to_string(level) + " is higher than the maximum level of " +
                            std::to_string(enchDef->maxLevel) +
                            " supported by that enchantment"};
    }

    // Java EnchantCommand iterates living targets; only the player has
    // an enchantable main-hand stack in our model. A lone non-player
    // target fails like Java's FAILED_ENTITY_EXCEPTION.
    const SelectorEntity* playerTarget = nullptr;
    for (const auto& e : targets) {
        if (e.isPlayer) { playerTarget = &e; break; }
    }
    if (!playerTarget) {
        if (targets.size() == 1) {
            const std::string who = targets.front().name.empty()
                ? "entity" : targets.front().name;
            return {false, who + " is not a valid enchantment target"};
        }
        return {false, "Enchanting failed"};
    }
    if (!source.inventory) {
        return {false, "Cannot enchant items for targets"};
    }

    // Java EnchantCommand: the MAIN HAND stack is the target.
    inventory::ItemStack stack = source.inventory->getMainHandStack();
    const std::string playerName =
        source.playerName.empty() ? target : playerTarget->name;
    if (stack.isEmpty()) {
        return {false, playerName + " is not holding any item"};
    }

    const inventory::ItemDefinition* itemDef =
        inventory::ItemRegistry::byId(stack.item);
    const std::string itemName =
        itemDef ? itemDef->displayName : std::to_string(stack.item);
    const bool isBook =
        itemDef && itemDef->identifier == "minecraft:enchanted_book";

    // Java enchantment.isAcceptableItem(itemStack). Enchanted books accept
    // any real enchantment (stored on StoredEnchantments — a QoL
    // extension; vanilla 1.14.4's type check rejects books outright).
    // Plain books are rejected: Enchantments NBT on them does nothing.
    bool acceptable;
    if (isBook) {
        acceptable = enchDef->target != enchantment::Target::NONE;
    } else if (itemDef && itemDef->identifier == "minecraft:book") {
        acceptable = false;
    } else {
        acceptable = enchantment::isAcceptableItem(enchIndex, stack.item);
    }

    // Java EnchantmentHelper.contains(stackEnchants, new): fails when any
    // existing enchant is not "different" — same id or a declared conflict.
    const auto& existing = isBook ? stack.storedEnchantments
                                  : stack.enchantments;
    bool compatibleAll = true;
    for (const auto& e : existing) {
        if (!enchantment::compatible(e.id, enchIndex)) {
            compatibleAll = false;
            break;
        }
    }
    if (!acceptable || !compatibleAll) {
        return {false, itemName + " cannot support that enchantment"};
    }

    if (isBook) {
        enchantment::addStoredEnchantment(stack, enchIndex, level);
    } else {
        enchantment::addEnchantment(stack, enchIndex, level);
    }

    const int slot = source.inventory->getSelectedSlot();
    source.inventory->setSlotByIndex(slot, stack);
    if (source.sendInventorySlot) source.sendInventorySlot(slot, stack);

    return {true, "Applied enchantment " +
                      enchantment::displayName(enchIndex, level) + " to " +
                      playerName + "'s item"};
}

std::vector<std::string> EnchantCommand::suggest(const std::string& command, int /*cursorPos*/,
                                                 const CommandSource& source) {
    std::istringstream iss(command);
    std::string token;
    std::vector<std::string> args;
    while (iss >> token) args.push_back(token);

    const std::string prefix = args.empty() ? "/enchant" : args[0];
    std::vector<std::string> suggestions;
    const auto isTarget = [&](const std::string& value) {
        return value == "@s" || value == "@p" || value == "@a" || value == "@r" ||
               (!source.playerName.empty() && value == source.playerName);
    };
    if (args.size() == 1) {
        for (const char* target : {"@s", "@p", "@a", "@r"}) {
            suggestions.push_back(prefix + " " + target + " ");
        }
    } else if (args.size() == 2) {
        if (isTarget(args[1])) {
            for (int i = 0; i < enchantment::COUNT; ++i) {
                suggestions.push_back(prefix + " " + args[1] + " " +
                                      enchantment::def(i).name);
            }
        } else {
            for (const char* target : {"@s", "@p", "@a", "@r"}) {
                suggestions.push_back(prefix + " " + target + " ");
            }
        }
    } else if (args.size() == 3) {
        // Level position: only suggest when arg2 is a valid target.
        if (isTarget(args[1])) {
            for (const char* level : {"1", "2", "3", "4", "5"}) {
                suggestions.push_back(prefix + " " + args[1] + " " + args[2] +
                                      " " + level);
            }
        }
    }
    return suggestions;
}

} // namespace server::command
