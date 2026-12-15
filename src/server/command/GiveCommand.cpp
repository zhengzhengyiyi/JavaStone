#include "server/command/GiveCommand.h"
#include "server/command/CommandArgs.h"
#include "entity/PlayerEntity.h"
#include "inventory/ItemRegistry.h"

#include <algorithm>
#include <sstream>

namespace server::command {

CommandResult GiveCommand::execute(const CommandSource& source,
                                   const std::vector<std::string>& arguments) {
    // Java grammar: give <targets> <item> [count]
    if (arguments.size() < 2 || arguments.size() > 3) {
        return {false, "Usage: /give <targets> <item> [count]"};
    }

    // Targets: Java EntityArgumentType.players() — the full selector
    // grammar (player names, @s/@p/@a/@r, options like limit=/gamemode=).
    const std::string& target = arguments[0];
    std::vector<SelectorEntity> targets;
    std::string targetError;
    if (!resolvePlayerTargets(source, target, targets, targetError)) {
        return {false, targetError};
    }

    const inventory::ItemDefinition* def = inventory::ItemRegistry::byNameOrId(arguments[1]);
    if (!def) {
        return {false, "Unknown item: " + arguments[1]};
    }

    int count = 1;
    if (arguments.size() == 3) {
        try {
            count = std::stoi(arguments[2]);
        } catch (const std::exception&) {
            return {false, "Invalid count: " + arguments[2]};
        }
        if (count < 1) {
            return {false, "Count must be at least 1"};
        }
    }

    if (!source.inventory) {
        return {false, "Cannot give items to targets"};
    }

    // Insert like Java's PlayerInventory.insertStack: merge into matching
    // stacks first, then fill empty slots, up to the requested count.
    int remaining = count;
    std::vector<std::pair<int, inventory::ItemStack>> changed;
    const int maxStack = def->maxCount;
    auto record = [&](int slot) {
        changed.emplace_back(slot, source.inventory->getSlotByIndex(slot));
    };

    bool progress = true;
    while (remaining > 0 && progress) {
        progress = false;
        // Merge pass.
        for (int slot = 0; slot < inventory::PlayerInventory::MAIN_SIZE && remaining > 0; ++slot) {
            inventory::ItemStack stack = source.inventory->getSlotByIndex(slot);
            if (stack.item == def->id && stack.count < maxStack) {
                const int added = std::min(maxStack - stack.count, remaining);
                stack.count += added;
                remaining -= added;
                source.inventory->setSlotByIndex(slot, stack);
                record(slot);
                progress = true;
            }
        }
        // Empty-slot pass.
        for (int slot = 0; slot < inventory::PlayerInventory::MAIN_SIZE && remaining > 0; ++slot) {
            inventory::ItemStack stack = source.inventory->getSlotByIndex(slot);
            if (!stack.isEmpty()) continue;
            const int placed = std::min(maxStack, remaining);
            source.inventory->setSlotByIndex(slot, inventory::ItemStack(def->id, placed));
            remaining -= placed;
            record(slot);
            progress = true;
        }
    }

    const int given = count - remaining;
    for (const auto& [slot, stack] : changed) {
        if (source.sendInventorySlot) source.sendInventorySlot(slot, stack);
    }

    const std::string targetName = source.playerName.empty() ? target : source.playerName;
    std::ostringstream message;
    message << "Gave " << given << " " << def->displayName << " to " << targetName;
    if (remaining > 0) message << " (" << remaining << " did not fit)";
    return {true, message.str()};
}

std::vector<std::string> GiveCommand::suggest(const std::string& command, int /*cursorPos*/,
                                              const CommandSource& source) {
    std::istringstream iss(command);
    std::string token;
    std::vector<std::string> args;
    while (iss >> token) args.push_back(token);

    const std::string prefix = args.empty() ? "/give" : args[0];
    std::vector<std::string> suggestions;
    const auto isTarget = [&](const std::string& value) {
        return value == "@s" || value == "@p" || value == "@a" || value == "@r" ||
               (!source.playerName.empty() && value == source.playerName);
    };
    if (args.size() == 1) {
        // Entity targets, like Java's EntityArgumentType players() selector.
        for (const char* target : {"@s", "@p", "@a", "@r"}) {
            suggestions.push_back(prefix + " " + target + " ");
        }
    } else if (args.size() == 2) {
        if (isTarget(args[1])) {
            // Item ids from the item registry, like ItemStackArgumentType.
            for (const std::string& identifier : inventory::ItemRegistry::identifiers()) {
                suggestions.push_back(prefix + " " + args[1] + " " + identifier);
            }
        } else {
            for (const char* target : {"@s", "@p", "@a", "@r"}) {
                suggestions.push_back(prefix + " " + target + " ");
            }
        }
    } else if (args.size() == 3) {
        for (const char* count : {"1", "16", "64"}) {
            suggestions.push_back(prefix + " " + args[1] + " " + args[2] + " " + count);
        }
    }
    return suggestions;
}

} // namespace server::command
