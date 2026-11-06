#pragma once

#include <functional>
#include <string>
#include <vector>

namespace server::command {

struct CommandSource;

/**
 * Suggestion provider function
 * Takes the current command string and cursor position, returns list of suggestions
 */
using SuggestionProvider = std::function<std::vector<std::string>(
    const std::string& command,
    int cursorPos,
    const CommandSource& source
)>;

/**
 * Registry for command suggestions
 * Mirrors Java's Brigadier suggestion system
 */
class CommandSuggestionRegistry {
public:
    static CommandSuggestionRegistry& getInstance();

    /**
     * Register a suggestion provider for a command prefix
     * @param commandPrefix The command to register for (e.g., "/gamemode", "/locate")
     * @param provider Function that provides suggestions
     */
    void registerProvider(const std::string& commandPrefix, SuggestionProvider provider);

    /**
     * Get suggestions for the current command input
     * @param command The full command string
     * @param cursorPos Current cursor position
     * @param source Command source for context
     * @return List of suggestion strings
     */
    std::vector<std::string> getSuggestions(
        const std::string& command,
        int cursorPos,
        const CommandSource& source
    ) const;

    /**
     * Initialize default suggestion providers
     */
    void initializeDefaults();

private:
    CommandSuggestionRegistry() = default;
    std::vector<std::pair<std::string, SuggestionProvider>> providers_;
};

/**
 * Built-in suggestion providers
 */
namespace SuggestionProviders {
    std::vector<std::string> gameModes(
        const std::string& command,
        int cursorPos,
        const CommandSource& source
    );

    std::vector<std::string> gamerules(
        const std::string& command,
        int cursorPos,
        const CommandSource& source
    );

    std::vector<std::string> structures(
        const std::string& command,
        int cursorPos,
        const CommandSource& source
    );

    std::vector<std::string> commands(
        const std::string& command,
        int cursorPos,
        const CommandSource& source
    );

    std::vector<std::string> coordinates(
        const std::string& command,
        int cursorPos,
        const CommandSource& source
    );
}

} // namespace server::command
