#include "server/command/EffectCommand.h"
#include "effect/StatusEffect.h"

#include <algorithm>
#include <cctype>
#include <sstream>

namespace server::command {
namespace {

bool isSelfTarget(const std::string& target, const CommandSource& source) {
    return target == "@s" || target == "@p" || target == "@a" || target == "@r" ||
           (!source.playerName.empty() && target == source.playerName);
}

// All registered effect identifiers for suggestions.
std::vector<std::string> effectNames() {
    static const char* kNames[] = {
        "speed", "slowness", "haste", "mining_fatigue", "strength",
        "instant_health", "instant_damage", "jump_boost", "nausea",
        "regeneration", "resistance", "fire_resistance", "water_breathing",
        "invisibility", "blindness", "night_vision", "hunger", "weakness",
        "poison", "wither", "health_boost", "absorption", "saturation",
        "glowing", "levitation", "luck", "unluck", "slow_falling",
        "conduit_power", "dolphins_grace", "bad_omen",
        "hero_of_the_village",
    };
    return {kNames, kNames + sizeof(kNames) / sizeof(kNames[0])};
}

std::string prettyName(effect::Id id) {
    std::string out(effect::name(id));
    for (char& c : out)
        if (c == '_') c = ' ';
    return out;
}

} // namespace

CommandResult EffectCommand::execute(const CommandSource& source,
                                     const std::vector<std::string>& arguments) {
    // Java grammar: effect give <targets> <effect> [seconds] [amplifier]
    //               effect clear <targets> [effect]
    if (arguments.empty()) {
        return {false,
                "Usage: /effect give <targets> <effect> [seconds] [amplifier]"};
    }
    const std::string& sub = arguments[0];
    if (sub != "give" && sub != "clear") {
        return {false, "Usage: /effect <give|clear> ..."};
    }
    if (!source.applyStatusEffect || !source.clearStatusEffect) {
        return {false, "Status effects are unavailable"};
    }

    std::size_t index = 1;
    if (index >= arguments.size() ||
        (arguments[index].rfind('@', 0) != 0 &&
         arguments[index] != source.playerName)) {
        return {false, "Usage: /effect " + sub + " <targets> ..."};
    }
    const std::string target = arguments[index++];
    if (!isSelfTarget(target, source)) {
        return {false, "No player was found"};
    }

    if (sub == "clear") {
        if (index >= arguments.size()) {
            // Java clear without an effect removes all of them.
            const auto ids = effectNames();
            int removed = 0;
            for (const auto& name : ids) {
                const auto id = effect::byName(name);
                if (id && source.clearStatusEffect(*id)) ++removed;
            }
            if (removed == 0)
                return {false, "Player does not have any effects"};
            return {true, "Cleared all effects"};
        }
        const auto id = effect::byName(arguments[index]);
        if (!id) return {false, "Unknown effect: " + arguments[index]};
        if (!source.clearStatusEffect(*id))
            return {false, "Player does not have " + prettyName(*id)};
        return {true, "Removed " + prettyName(*id)};
    }

    // give
    if (index >= arguments.size()) {
        return {false,
                "Usage: /effect give <targets> <effect> [seconds] [amplifier]"};
    }
    const auto id = effect::byName(arguments[index++]);
    if (!id) return {false, "Unknown effect: " + arguments[index - 1]};

    // Java: seconds 1..1000000, default 30; amplifier 0..255, default 0.
    // Instant effects take the raw seconds value as ticks.
    int seconds = -1;
    int amplifier = 0;
    if (index < arguments.size()) {
        try {
            seconds = std::stoi(arguments[index]);
        } catch (const std::exception&) {
            return {false, "Invalid duration: " + arguments[index]};
        }
        if (seconds < 0 || seconds > 1000000) {
            return {false, "Duration must be between 0 and 1000000"};
        }
        ++index;
    }
    if (index < arguments.size()) {
        try {
            amplifier = std::stoi(arguments[index]);
        } catch (const std::exception&) {
            return {false, "Invalid amplifier: " + arguments[index]};
        }
        if (amplifier < 0 || amplifier > 255) {
            return {false, "Amplifier must be between 0 and 255"};
        }
        ++index;
    }
    if (index != arguments.size()) {
        return {false,
                "Usage: /effect give <targets> <effect> [seconds] [amplifier]"};
    }

    const int durationTicks = effect::isInstant(*id)
        ? (seconds >= 0 ? seconds : 1)
        : (seconds >= 0 ? seconds * 20 : 600);
    std::string message;
    if (!source.applyStatusEffect(*id, amplifier, durationTicks, message)) {
        return {false, message.empty() ? "Failed to apply effect" : message};
    }
    // Instant effects already produced a message inside applyPlayerEffect;
    // timed effects report name + duration like Java's feedback.
    if (effect::isInstant(*id)) return {true, message};
    const std::string level = amplifier > 0
        ? " " + std::to_string(amplifier + 1) : "";
    const int shownSeconds = seconds >= 0 ? seconds : 30;
    return {true, "Applied " + prettyName(*id) + level + " for " +
                       std::to_string(shownSeconds) + "s"};
}

std::vector<std::string> EffectCommand::suggest(
    const std::string& command, int /*cursorPos*/, const CommandSource& source) {
    std::istringstream iss(command);
    std::string token;
    std::vector<std::string> args;
    while (iss >> token) args.push_back(token);

    std::vector<std::string> suggestions;
    const auto prefix = args.empty() ? "/effect" : args[0];
    const auto join = [&](std::size_t skip, const std::string& tail) {
        std::string out = prefix;
        for (std::size_t i = 1; i < args.size() && i < skip; ++i)
            out += " " + args[i];
        out += " " + tail;
        return out;
    };
    const auto isTarget = [&](const std::string& v) {
        return isSelfTarget(v, source);
    };

    if (args.size() == 1) {
        suggestions.push_back(prefix + " give ");
        suggestions.push_back(prefix + " clear ");
    } else if (args[1] == "give" || args[1] == "clear") {
        const std::string& sub = args[1];
        if (args.size() == 2) {
            for (const char* t : {"@s", "@p", "@a", "@r"})
                suggestions.push_back(join(2, t));
            if (!source.playerName.empty())
                suggestions.push_back(join(2, source.playerName));
        } else if (args.size() == 3) {
            if (!isTarget(args[2])) {
                for (const char* t : {"@s", "@p", "@a", "@r"})
                    suggestions.push_back(join(2, t));
            } else if (sub == "give") {
                for (const auto& name : effectNames())
                    suggestions.push_back(join(3, name));
            } else {
                for (const auto& name : effectNames())
                    suggestions.push_back(join(3, name));
            }
        } else if (args.size() == 4 && sub == "give" && isTarget(args[2])) {
            for (const char* s : {"30", "60", "600", "infinite"})
                suggestions.push_back(join(4, s));
        } else if (args.size() == 5 && sub == "give" && isTarget(args[2])) {
            for (const char* a : {"0", "1", "2"})
                suggestions.push_back(join(5, a));
        }
    } else {
        // First arg is not a subcommand — treat as give for convenience.
        if (args.size() == 2) {
            for (const auto& name : effectNames())
                suggestions.push_back(join(2, name));
        }
    }
    return suggestions;
}

} // namespace server::command
