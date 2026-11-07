#include "server/command/CommandSuggestion.h"
#include "server/command/CommandManager.h"

#include <algorithm>
#include <sstream>
#include <unordered_set>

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

    // Get suggestions from all registered providers. A provider matches when the
    // command starts with its prefix followed by a word boundary, so "/gamerule"
    // does not also fire for "/gamerules".
    for (const auto& [prefix, provider] : providers_) {
        const bool matches = prefix == "/"
            ? command.rfind('/', 0) == 0
            : command.rfind(prefix, 0) == 0 &&
              (command.size() == prefix.size() || command[prefix.size()] == ' ');
        if (!matches) continue;
        auto suggestions = provider(command, cursorPos, source);
        allSuggestions.insert(allSuggestions.end(), suggestions.begin(), suggestions.end());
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
        allSuggestions = std::move(filtered);
    }

    // Drop duplicates while preserving order.
    std::unordered_set<std::string> seen;
    allSuggestions.erase(std::remove_if(allSuggestions.begin(), allSuggestions.end(),
        [&](const std::string& s) { return !seen.insert(s).second; }),
        allSuggestions.end());
    return allSuggestions;
}

void CommandSuggestionRegistry::initializeDefaults() {
    // Each registered command provides its own suggestion provider; the
    // suggestion data comes from that command's registry (items, gamerules,
    // structures, game modes).
    for (const auto& command : CommandManager::commands) {
        if (!command.suggest) continue;
        registerProvider("/" + command.name, command.suggest);
        for (const auto& alias : command.aliases) {
            registerProvider("/" + alias, command.suggest);
        }
    }
    registerProvider("/", SuggestionProviders::commands);
}

namespace SuggestionProviders {

std::vector<std::string> commands(const std::string& command, int /*cursorPos*/,
                                  const CommandSource& /*source*/) {
    // If typing the command itself
    if (command.find(' ') == std::string::npos) {
        std::vector<std::string> suggestions;
        for (const auto& command : CommandManager::commands) {
            suggestions.push_back("/" + command.name);
        }
        return suggestions;
    }

    return {};
}

} // namespace SuggestionProviders

} // namespace server::command
