#pragma once

#include <functional>
#include <map>
#include <string>
#include <vector>

namespace server::command {

class EntitySelectorReader;
class StringReader;
class CommandSyntaxException;

/**
 * Registry of entity-selector options ([name=...,type=...,distance=...]).
 * Mirrors net.minecraft.command.EntitySelectorOptions: each option has a
 * handler that mutates the reader plus an applicability condition and a
 * description key for suggestions.
 */
namespace EntitySelectorOptions {

// Java SelectorHandler.
using SelectorHandler = std::function<void(EntitySelectorReader&)>;

struct SelectorOption {
    SelectorHandler handler;
    std::function<bool(const EntitySelectorReader&)> condition;
    const char* descriptionKey; // "argument.entity.options.<name>.description"
};

// Java register(): populates the option table once.
void registerOptions();
const std::map<std::string, SelectorOption>& options();

// Java getHandler(reader, option, restoreCursor): returns the handler or
// throws UNKNOWN_OPTION / INAPPLICABLE_OPTION.
SelectorHandler getHandler(EntitySelectorReader& reader,
                           const std::string& option, int restoreCursor);

// Applicable option names for the reader's current state (suggestions).
std::vector<std::string> applicableOptions(const EntitySelectorReader& reader);

} // namespace EntitySelectorOptions

} // namespace server::command
