#include "server/command/ChatCommands.h"
#include "server/command/CommandArgs.h"
#include "server/command/CommandManager.h"

#include <cstdio>
#include <sstream>

namespace server::command {

namespace {

// Minimal JSON string escaper for embedding command text into a text
// component (quotes, backslashes, control chars).
std::string escapeJson(const std::string& text) {
    std::string out;
    out.reserve(text.size() + 8);
    for (const char c : text) {
        switch (c) {
        case '"': out += "\\\""; break;
        case '\\': out += "\\\\"; break;
        case '\n': out += "\\n"; break;
        case '\r': out += "\\r"; break;
        case '\t': out += "\\t"; break;
        default:
            if (static_cast<unsigned char>(c) < 0x20) {
                char buf[8];
                std::snprintf(buf, sizeof(buf), "\\u%04x", c);
                out += buf;
            } else {
                out += c;
            }
        }
    }
    return out;
}

} // namespace

CommandResult MeCommand::execute(const CommandSource& source,
                                 const std::vector<std::string>& arguments) {
    if (arguments.empty()) {
        return {false, "Usage: /me <action>"};
    }
    std::string action;
    for (size_t i = 0; i < arguments.size(); ++i) {
        if (i) action += ' ';
        action += arguments[i];
    }
    const std::string name = source.playerName.empty() ? "Player" : source.playerName;
    // Java MeCommand: broadcasts chat.type.emote ("* <name> <action>")
    // to every player as a chat message.
    const std::string line = "* " + name + " " + action;
    if (source.tellRawPlayers) {
        source.tellRawPlayers("@a",
                              "{\"text\":\"" + escapeJson(line) + "\"}");
        return {true, ""};
    }
    return {true, line};
}

std::vector<std::string> MeCommand::suggest(const std::string& /*command*/, int /*cursorPos*/,
                                            const CommandSource& /*source*/) {
    return {};
}

CommandResult SayCommand::execute(const CommandSource& source,
                                  const std::vector<std::string>& arguments) {
    if (arguments.empty()) {
        return {false, "Usage: /say <message>"};
    }
    std::string message;
    for (size_t i = 0; i < arguments.size(); ++i) {
        if (i) message += ' ';
        message += arguments[i];
    }
    // Java SayCommand: broadcasts chat.type.announcement
    // ("[<name>] <message>") to every player as a chat message.
    const std::string name = source.playerName.empty() ? "Server" : source.playerName;
    const std::string line = "[" + name + "] " + message;
    if (source.tellRawPlayers) {
        source.tellRawPlayers("@a",
                              "{\"text\":\"" + escapeJson(line) + "\"}");
        return {true, ""};
    }
    return {true, line};
}

std::vector<std::string> SayCommand::suggest(const std::string& /*command*/, int /*cursorPos*/,
                                             const CommandSource& /*source*/) {
    return {};
}

CommandResult ListCommand::execute(const CommandSource& source,
                                   const std::vector<std::string>& /*arguments*/) {
    const std::string name = source.playerName.empty() ? "Player" : source.playerName;
    return {true, "There are 1 of a max of 20 players online: " + name};
}

std::vector<std::string> ListCommand::suggest(const std::string& /*command*/, int /*cursorPos*/,
                                              const CommandSource& /*source*/) {
    return {};
}

CommandResult HelpCommand::execute(const CommandSource& /*source*/,
                                   const std::vector<std::string>& /*arguments*/) {
    std::ostringstream out;
    out << "Available commands:\n";
    for (const auto& cmd : CommandManager::commands) {
        out << "/" << cmd.name;
        for (const auto& alias : cmd.aliases) out << "|/" << alias;
        out << " - " << cmd.description << "\n";
    }
    return {true, out.str()};
}

std::vector<std::string> HelpCommand::suggest(const std::string& /*command*/, int /*cursorPos*/,
                                              const CommandSource& /*source*/) {
    return {};
}

CommandResult MsgCommand::execute(const CommandSource& source,
                                  const std::vector<std::string>& arguments) {
    if (arguments.size() < 2) {
        return {false, "Usage: /msg <targets> <message>"};
    }
    // Java MessageCommand: targets is EntityArgumentType.players() —
    // the full selector grammar.
    std::vector<SelectorEntity> targets;
    std::string targetError;
    if (!resolvePlayerTargets(source, arguments[0], targets, targetError)) {
        return {false, targetError};
    }
    const std::string self = source.playerName.empty() ? "Player" : source.playerName;
    std::string message;
    for (size_t i = 1; i < arguments.size(); ++i) {
        if (i > 1) message += ' ';
        message += arguments[i];
    }
    // Java MessageCommand.execute: each target receives
    // "commands.message.display.incoming" (<sender> whispers to you:
    // <message>) in gray italic; the sender gets an outgoing feedback
    // line per target.
    if (source.tellRawPlayers) {
        const std::string incoming =
            "{\"italic\":true,\"color\":\"gray\",\"text\":\"" +
            escapeJson(self) + " whispers to you: " +
            escapeJson(message) + "\"}";
        source.tellRawPlayers(arguments[0], incoming);
    }
    std::string feedback;
    for (const auto& target : targets) {
        const std::string name =
            target.name.empty() ? "player" : target.name;
        if (!feedback.empty()) feedback += '\n';
        feedback += "You whisper to " + name + ": " + message;
    }
    return {true, feedback};
}

std::vector<std::string> MsgCommand::suggest(const std::string& command, int /*cursorPos*/,
                                             const CommandSource& source) {
    const auto args = splitCommandArgs(command);
    std::vector<std::string> suggestions;
    if (args.size() == 1 && !source.playerName.empty()) {
        const std::string base = args[0];
        suggestions.push_back(base + " " + source.playerName);
    }
    return suggestions;
}

} // namespace server::command
