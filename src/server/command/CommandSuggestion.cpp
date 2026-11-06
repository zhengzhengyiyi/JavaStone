#include "server/command/CommandSuggestion.h"
#include "server/command/GameRule.h"
#include "server/command/LocateCommand.h"
#include "entity/PlayerEntity.h"

#include <algorithm>
#include <sstream>

namespace server::command {

CommandSuggestionRegistry& CommandSuggestionRegistry::getInstance() {
    static CommandSuggestionRegistry instance;
    return instance;
}

void CommandSuggestionRegistry::registerProvider(const std::string& commandPrefix,
                                                   SuggestionProvider provider) {
    providers_.emplace_back(commandPrefix, std::move(provider));
}

std::vector<std::string> CommandSuggestionRegistry::getSuggestions(
    const std::string& command,
    int cursorPos,
    const CommandSource& source) const {
    std::vector<std::string> allSuggestions;

    // Find the word being typed (from last space to cursor)
    const auto lastSpace = command.rfind(' ', static_cast<std::size_t>(cursorPos));
    const std::size_t wordStart = lastSpace == std::string::npos ? 0 : lastSpace + 1;
    const std::string currentWord = command.substr(wordStart, cursorPos - wordStart);

    // Get suggestions from all registered providers
    for (const auto& [prefix, provider] : providers_) {
        if (command.rfind(prefix, 0) == 0) {
            auto suggestions = provider(command, cursorPos, source);
            allSuggestions.insert(allSuggestions.end(), suggestions.begin(), suggestions.end());
        }
    }

    // Filter suggestions that match the current word
    if (!currentWord.empty()) {
        std::vector<std::string> filtered;
        for (const auto& suggestion : allSuggestions) {
            // Find the last word in the suggestion
            const auto suggestionLastSpace = suggestion.rfind(' ');
            const std::string suggestionLastWord = suggestionLastSpace == std::string::npos
                ? suggestion
                : suggestion.substr(suggestionLastSpace + 1);

            if (suggestionLastWord.rfind(currentWord, 0) == 0) {
                filtered.push_back(suggestion);
            }
        }
        return filtered;
    }

    return allSuggestions;
}

void CommandSuggestionRegistry::initializeDefaults() {
    registerProvider("/gamemode", SuggestionProviders::gameModes);
    registerProvider("/gamerule", SuggestionProviders::gamerules);
    registerProvider("/gamerules", SuggestionProviders::gamerules);
    registerProvider("/locate", SuggestionProviders::structures);
    registerProvider("/", SuggestionProviders::commands);
    registerProvider("/tp", SuggestionProviders::coordinates);
    registerProvider("/teleport", SuggestionProviders::coordinates);
}

namespace SuggestionProviders {

std::vector<std::string> gameModes(const std::string& command, int cursorPos, const CommandSource& source) {
    static const std::vector<std::string> modes = {"survival", "creative", "adventure", "spectator"};

    // Count arguments
    std::istringstream iss(command);
    std::string token;
    std::vector<std::string> args;
    while (iss >> token) args.push_back(token);

    // If we have the command and are typing the argument
    if (args.size() == 1) {
        std::vector<std::string> suggestions;
        for (const auto& mode : modes) {
            suggestions.push_back("/gamemode " + mode);
        }
        return suggestions;
    }

    return {};
}

std::vector<std::string> gamerules(const std::string& command, int cursorPos, const CommandSource& source) {
    std::istringstream iss(command);
    std::string token;
    std::vector<std::string> args;
    while (iss >> token) args.push_back(token);

    std::vector<std::string> suggestions;
    if (args.size() == 1) {
        for (const auto& [name, value, type] : GameRule::defaults()) {
            suggestions.push_back("/gamerule " + name);
        }
    } else if (args.size() == 2) {
        const std::string& rule = args[1];
        for (const auto& [name, value, type] : GameRule::defaults()) {
            if (name == rule) {
                if (type == "bool") {
                    suggestions.push_back("/gamerule " + name + " true");
                    suggestions.push_back("/gamerule " + name + " false");
                } else {
                    suggestions.push_back("/gamerule " + name + " 0");
                    suggestions.push_back("/gamerule " + name + " 1");
                    suggestions.push_back("/gamerule " + name + " 3");
                }
            }
        }
    }
    return suggestions;
}

std::vector<std::string> structures(const std::string& command, int cursorPos, const CommandSource& source) {
    static const std::vector<std::string> structureNames = {
        "buried_treasure", "desert_pyramid", "jungle_pyramid", "swamp_hut",
        "mineshaft", "pillager_outpost", "fortress", "stronghold",
        "ocean_ruin", "igloo", "monument", "end_city", "mansion",
        "shipwreck", "village"
    };

    // Count arguments
    std::istringstream iss(command);
    std::string token;
    std::vector<std::string> args;
    while (iss >> token) args.push_back(token);

    // If we have the command and are typing the argument
    if (args.size() == 1) {
        std::vector<std::string> suggestions;
        for (const auto& structure : structureNames) {
            suggestions.push_back("/locate " + structure);
        }
        return suggestions;
    }

    return {};
}

std::vector<std::string> commands(const std::string& command, int cursorPos, const CommandSource& source) {
    static const std::vector<std::string> allCommands = {
        "/gamemode", "/gamerule", "/locate", "/tp", "/teleport"
    };

    // If typing the command itself
    if (command.find(' ') == std::string::npos) {
        std::vector<std::string> suggestions;
        for (const auto& cmd : allCommands) {
            suggestions.push_back(cmd);
        }
        return suggestions;
    }

    return {};
}

std::vector<std::string> coordinates(const std::string& command, int cursorPos, const CommandSource& source) {
    // Count arguments
    std::istringstream iss(command);
    std::string token;
    std::vector<std::string> args;
    while (iss >> token) args.push_back(token);

    std::vector<std::string> suggestions;

    // Suggest tilde notation for coordinates
    if (args.size() == 1) {
        suggestions.push_back("/tp ~ ~ ~");
        suggestions.push_back("/tp ~ ~ ~ ~ ~");
    } else if (args.size() == 2) {
        suggestions.push_back("/tp ~ ~ ~");
        suggestions.push_back("/tp ~ ~ ~ ~ ~");
    } else if (args.size() == 3) {
        suggestions.push_back("/tp ~ ~ ~");
        suggestions.push_back("/tp ~ ~ ~ ~ ~");
    } else if (args.size() == 4) {
        suggestions.push_back("/tp ~ ~ ~ ~ ~");
    }

    // If we have source player, suggest their current position
    if (source.player && args.size() >= 1) {
        const std::string base = args[0];
        std::ostringstream posSuggestion;
        posSuggestion << base << " " << source.player->getX() << " "
                     << source.player->getY() << " " << source.player->getZ();
        suggestions.push_back(posSuggestion.str());

        if (args.size() <= 3) {
            std::ostringstream posRotSuggestion;
            posRotSuggestion << base << " " << source.player->getX() << " "
                           << source.player->getY() << " " << source.player->getZ() << " "
                           << source.player->getYaw() << " " << source.player->getPitch();
            suggestions.push_back(posRotSuggestion.str());
        }
    }

    return suggestions;
}

} // namespace SuggestionProviders

} // namespace server::command
