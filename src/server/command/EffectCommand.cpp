#include "server/command/EffectCommand.h"
#include "server/command/CommandArgs.h"
#include "effect/StatusEffect.h"

#include <algorithm>
#include <cctype>
#include <optional>
#include <sstream>

namespace server::command {
namespace {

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
    //                    [hideParticles]
    //               effect clear [<targets>] [<effect>]
    // targets is EntityArgumentType.entities() — players AND animals.
    if (arguments.empty()) {
        return {false,
                "Usage: /effect give <targets> <effect> [seconds] [amplifier] [hideParticles]\n"
                "       /effect clear [<targets>] [<effect>]"};
    }
    const std::string& sub = arguments[0];
    if (sub != "give" && sub != "clear") {
        return {false, "Usage: /effect <give|clear> ..."};
    }
    if (!source.giveEffectEntities || !source.clearEffectEntities) {
        return {false, "Status effects are unavailable"};
    }

    std::size_t index = 1;
    if (sub == "clear") {
        // Java: bare `effect clear` targets the executor ("@s"); any
        // first arg is the entities() target.
        std::string target = "@s";
        if (index < arguments.size()) target = arguments[index++];

        std::optional<effect::Id> id;
        if (index < arguments.size()) {
            const auto parsed = effect::byName(arguments[index]);
            if (!parsed) return {false, "Unknown effect: " + arguments[index]};
            id = *parsed;
            ++index;
        }
        if (index != arguments.size()) {
            return {false, "Usage: /effect clear [<targets>] [<effect>]"};
        }

        // Resolve once for messaging (single vs multiple targets).
        std::vector<SelectorEntity> targets;
        std::string targetError;
        if (!resolveEntityTargets(source, target, targets, targetError)) {
            return {false, targetError};
        }
        const int affected = source.clearEffectEntities(target, id);
        if (affected <= 0) {
            return {false, id.has_value()
                ? "Could not remove effect " + prettyName(*id)
                : "Could not remove every effect"};
        }
        const std::string who = targets.size() == 1
            ? (targets.front().name.empty() ? "player" : targets.front().name)
            : std::to_string(targets.size()) + " entities";
        if (!id.has_value()) {
            return {true, "Removed all effects from " + who};
        }
        return {true, "Removed " + prettyName(*id) + " from " + who};
    }

    // give
    if (index >= arguments.size()) {
        return {false,
                "Usage: /effect give <targets> <effect> [seconds] [amplifier] [hideParticles]"};
    }
    const std::string target = arguments[index++];
    if (index >= arguments.size()) {
        return {false,
                "Usage: /effect give <targets> <effect> [seconds] [amplifier] [hideParticles]"};
    }
    const auto id = effect::byName(arguments[index++]);
    if (!id) return {false, "Unknown effect: " + arguments[index - 1]};

    // Java: seconds 1..1000000 (required-position arg, default variant
    // exists), amplifier 0..255 default 0, hideParticles bool default
    // true->showParticles. Instant effects take raw seconds as ticks.
    int seconds = -1;
    int amplifier = 0;
    bool showParticles = true;
    if (index < arguments.size()) {
        try {
            seconds = std::stoi(arguments[index]);
        } catch (const std::exception&) {
            return {false, "Invalid duration: " + arguments[index]};
        }
        if (seconds < 1 || seconds > 1000000) {
            return {false, "Duration must be between 1 and 1000000"};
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
    if (index < arguments.size()) {
        const std::string& hp = arguments[index];
        if (hp == "true") showParticles = false;
        else if (hp == "false") showParticles = true;
        else return {false, "Invalid hideParticles: " + hp};
        ++index;
    }
    if (index != arguments.size()) {
        return {false,
                "Usage: /effect give <targets> <effect> [seconds] [amplifier] [hideParticles]"};
    }
    (void)showParticles; // particles flag is cosmetic; our effect sync
                          // always shows icons like Java's default.

    const int durationTicks = effect::isInstant(*id)
        ? (seconds >= 0 ? seconds : 1)
        : (seconds >= 0 ? seconds * 20 : 600);

    // Resolve for messaging; the hook applies to every living match.
    std::vector<SelectorEntity> targets;
    std::string targetError;
    if (!resolveEntityTargets(source, target, targets, targetError)) {
        return {false, targetError};
    }
    const int applied =
        source.giveEffectEntities(target, *id, amplifier, durationTicks);
    if (applied <= 0) {
        return {false, "Could not apply effect " + prettyName(*id)};
    }
    const int shownSeconds = seconds >= 0 ? seconds : 30;
    const std::string who = targets.size() == 1
        ? (targets.front().name.empty() ? "entity" : targets.front().name)
        : std::to_string(targets.size()) + " entities";
    const std::string level = amplifier > 0
        ? " " + std::to_string(amplifier + 1) : "";
    if (effect::isInstant(*id)) {
        return {true, "Given " + prettyName(*id) + level + " to " + who};
    }
    return {true, "Given " + prettyName(*id) + level + " to " + who +
                       " for " + std::to_string(shownSeconds) + "s"};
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
        // Suggestion-time approximation: '@' selectors and the executor's
        // name count as already-typed targets.
        return v.rfind('@', 0) == 0 ||
               (!source.playerName.empty() && v == source.playerName);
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
