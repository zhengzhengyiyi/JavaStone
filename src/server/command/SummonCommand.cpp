#include "server/command/SummonCommand.h"

#include "entity/EntityType.h"

#include <sstream>
#include <string>

namespace server::command {

namespace {

// Java-style coordinates: absolute value or ~[+/-offset] relative to base.
double parseCoordinate(const std::string& arg, double base) {
    if (!arg.empty() && arg.front() == '~') {
        const std::string offset = arg.substr(1);
        if (offset.empty() || offset == "+") return base;
        return base + std::stod(offset);
    }
    return std::stod(arg);
}

} // namespace

CommandResult SummonCommand::execute(const CommandSource& source,
                                     const std::vector<std::string>& arguments) {
    if (arguments.empty()) {
        return {false, "Usage: /summon <entity> [<x> <y> <z>]"};
    }
    // Java: /summon <entity> [<pos>] [<nbt>] — pos is 3 coordinates, so a
    // valid call has 1 or 4 arguments. Anything else is a usage error.
    if (arguments.size() != 1 && arguments.size() != 4) {
        return {false, "Usage: /summon <entity> [<x> <y> <z>]"};
    }

    const int typeId = entity::EntityTypes::idForIdentifier(arguments[0]);
    const auto* type = typeId >= 0 ? entity::EntityTypes::byId(typeId) : nullptr;
    if (!type) {
        return {false, "Unknown entity type: " + arguments[0]};
    }
    if (type->category == entity::EntityTypeDefinition::Category::Item) {
        return {false, "Cannot summon " + arguments[0]};
    }

    double x = static_cast<double>(source.x) + 0.5;
    double y = source.y;
    double z = static_cast<double>(source.z) + 0.5;
    try {
        if (arguments.size() == 4) {
            x = parseCoordinate(arguments[1], source.x);
            y = parseCoordinate(arguments[2], source.y);
            z = parseCoordinate(arguments[3], source.z);
        }
    } catch (const std::exception&) {
        return {false, "Invalid coordinates. Usage: /summon <entity> [<x> <y> <z>]"};
    }

    if (!source.spawnEntity) {
        return {false, "Command not available"};
    }
    if (!source.spawnEntity(typeId, x, y, z)) {
        return {false, "Failed to summon " + type->displayName};
    }
    return {true, "Summoned new " + type->displayName};
}

std::vector<std::string> SummonCommand::suggest(const std::string& command, int /*cursorPos*/,
                                              const CommandSource& /*source*/) {
    std::istringstream iss(command);
    std::string token;
    std::vector<std::string> args;
    while (iss >> token) args.push_back(token);

    std::vector<std::string> suggestions;
    // Completing the entity-type argument (arg index 1).
    if (args.size() > 2) return suggestions;
    const std::string prefix = args.empty() ? "/summon" : args[0];
    const std::string partial = args.size() == 2 ? args[1] : "";
    for (const auto& entry : entity::EntityTypes::registry().entries()) {
        if (entry.value.category == entity::EntityTypeDefinition::Category::Item) continue;
        const std::string& id = entry.identifier;
        const std::string shortName = id.substr(id.find(':') + 1);
        if (partial.empty() || id.find(partial) != std::string::npos ||
            shortName.find(partial) != std::string::npos) {
            suggestions.push_back(prefix + " " + shortName);
        }
    }
    return suggestions;
}

} // namespace server::command
