#include "server/command/ClearCommand.h"
#include "inventory/ItemRegistry.h"

#include <algorithm>
#include <sstream>

namespace server::command {

namespace {
bool isSelfTarget(const std::string& target, const CommandSource& source) {
    return target == "@s" || target == "@p" || target == "@a" || target == "@r" ||
           (!source.playerName.empty() && target == source.playerName);
}
} // namespace

CommandResult ClearCommand::execute(const CommandSource& source,
                                    const std::vector<std::string>& arguments) {
    // Java grammar: clear [<targets>] [<item>] [<maxCount>]. Our parser
    // also accepts the item directly without a target for convenience.
    if (arguments.size() > 3) {
        return {false, "Usage: /clear [<targets>] [<item>] [<maxCount>]"};
    }
    if (!source.inventory) {
        return {false, "Cannot clear the inventory of targets"};
    }

    std::size_t index = 0;
    if (index < arguments.size() && isSelfTarget(arguments[index], source)) {
        ++index;
    } else if (index < arguments.size() &&
               arguments[index].rfind('@', 0) == 0) {
        return {false, "No player was found"};
    }

    int itemId = -1;
    int maxCount = -1; // -1 = unlimited (Java's absent maxCount)
    if (index < arguments.size()) {
        const inventory::ItemDefinition* def =
            inventory::ItemRegistry::byNameOrId(arguments[index]);
        if (!def) {
            // Could be a stray target we didn't recognize — report the
            // same way Java does for an unknown item.
            return {false, "Unknown item: " + arguments[index]};
        }
        itemId = def->id;
        ++index;
    }
    if (index < arguments.size()) {
        try {
            maxCount = std::stoi(arguments[index]);
        } catch (const std::exception&) {
            return {false, "Invalid count: " + arguments[index]};
        }
        if (maxCount < 0) {
            return {false, "Count must be at least 0"};
        }
        ++index;
    }
    if (index != arguments.size()) {
        return {false, "Usage: /clear [<targets>] [<item>] [<maxCount>]"};
    }

    int removed = 0;
    std::vector<std::pair<int, inventory::ItemStack>> changed;
    for (int slot = 0; slot < inventory::PlayerInventory::SLOT_COUNT; ++slot) {
        if (maxCount >= 0 && removed >= maxCount) break;
        inventory::ItemStack stack = source.inventory->getSlotByIndex(slot);
        if (stack.isEmpty()) continue;
        if (itemId >= 0 && stack.item != itemId) continue;
        int take = stack.count;
        if (maxCount >= 0) take = std::min(take, maxCount - removed);
        removed += take;
        stack.count -= take;
        if (stack.count <= 0) stack = inventory::ItemStack();
        source.inventory->setSlotByIndex(slot, stack);
        changed.emplace_back(slot, stack);
        if (maxCount >= 0 && removed >= maxCount) break;
    }

    for (const auto& [slot, stack] : changed) {
        if (source.sendInventorySlot) source.sendInventorySlot(slot, stack);
    }

    const std::string targetName =
        source.playerName.empty() ? "player" : source.playerName;
    std::ostringstream message;
    if (removed == 0) {
        message << "No items were cleared";
        if (itemId >= 0 && maxCount == 0)
            message << " (count was 0)";
    } else if (itemId < 0) {
        message << "Cleared the inventory of " << targetName;
    } else {
        const inventory::ItemDefinition* def =
            inventory::ItemRegistry::byId(itemId);
        message << "Cleared " << removed << " "
                << (def ? def->displayName : arguments[index - 1])
                << " from " << targetName;
    }
    return {true, message.str()};
}

std::vector<std::string> ClearCommand::suggest(const std::string& command,
                                               int /*cursorPos*/,
                                               const CommandSource& source) {
    std::istringstream iss(command);
    std::string token;
    std::vector<std::string> args;
    while (iss >> token) args.push_back(token);

    std::vector<std::string> suggestions;
    const auto isTarget = [&](const std::string& value) {
        return value == "@s" || value == "@p" || value == "@a" || value == "@r" ||
               (!source.playerName.empty() && value == source.playerName);
    };
    const std::string prefix = args.empty() ? "/clear" : args[0];
    if (args.size() == 1) {
        for (const char* target : {"@s", "@p", "@a", "@r"})
            suggestions.push_back(prefix + " " + target + " ");
        for (const std::string& identifier : inventory::ItemRegistry::identifiers())
            suggestions.push_back(prefix + " " + identifier);
    } else if (args.size() == 2) {
        if (isTarget(args[1])) {
            for (const std::string& identifier : inventory::ItemRegistry::identifiers())
                suggestions.push_back(prefix + " " + args[1] + " " + identifier);
        } else {
            for (const char* count : {"1", "16", "64"})
                suggestions.push_back(prefix + " " + args[1] + " " + count);
        }
    } else if (args.size() == 3) {
        for (const char* count : {"1", "16", "64"})
            suggestions.push_back(prefix + " " + args[1] + " " + args[2] + " " + count);
    }
    return suggestions;
}

} // namespace server::command
