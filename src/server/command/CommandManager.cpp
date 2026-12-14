#include "server/command/CommandManager.h"
#include "server/command/ClearCommand.h"
#include "server/command/EnchantCommand.h"
#include "server/command/EffectCommand.h"
#include "server/command/SummonCommand.h"
#include "server/command/TimeCommand.h"
#include "server/command/XpCommand.h"
#include "server/command/DamageCommand.h"
#include "server/command/SeedCommand.h"
#include "server/command/SetBlockCommand.h"
#include "server/command/FillCommand.h"
#include "server/command/SpawnPointCommand.h"
#include "server/command/ChatCommands.h"
#include "server/command/CloneCommand.h"
#include "server/command/ReplaceItemCommand.h"
#include "server/command/SpreadPlayersCommand.h"
#include "server/command/WorldCommands.h"
#include "server/command/ServerCommands.h"
#include "util/Logger.h"

#include <algorithm>
#include <sstream>
#include <vector>
#include <iostream>

namespace server::command {

std::vector<Command> CommandManager::commands;

void CommandManager::init() {
    commands.push_back({"locate", {}, "Finds the closest structure of a type",
        [](const CommandSource& source, const std::vector<std::string>& arguments) {
            return LocateCommand::execute(source, arguments);
        },
        [](const std::string& command, int cursorPos, const CommandSource& source) {
            return LocateCommand::suggest(command, cursorPos, source);
        }});
    commands.push_back({"locatebiome", {}, "Finds the closest biome of a type",
        [](const CommandSource& source, const std::vector<std::string>& arguments) {
            return LocateCommand::executeBiome(source, arguments);
        },
        [](const std::string& command, int cursorPos, const CommandSource& source) {
            return LocateCommand::suggestBiome(command, cursorPos, source);
        }});
    commands.push_back({"locatefeature", {}, "Finds the closest feature of a type",
        [](const CommandSource& source, const std::vector<std::string>& arguments) {
            return LocateCommand::executeFeature(source, arguments);
        },
        [](const std::string& command, int cursorPos, const CommandSource& source) {
            return LocateCommand::suggestFeature(command, cursorPos, source);
        }});
    commands.push_back({"tp", {"teleport"}, "Teleports the player",
        [](const CommandSource& source, const std::vector<std::string>& arguments) {
            return TeleportCommand::execute(source, arguments);
        },
        [](const std::string& command, int cursorPos, const CommandSource& source) {
            return TeleportCommand::suggest(command, cursorPos, source);
        }});
    commands.push_back({"gamemode", {}, "Changes the game mode",
        [](const CommandSource& source, const std::vector<std::string>& arguments) {
            return GameModeCommand::execute(source, arguments);
        },
        [](const std::string& command, int cursorPos, const CommandSource& source) {
            return GameModeCommand::suggest(command, cursorPos, source);
        }});
    commands.push_back({"gamerule", {"gamerules"}, "Controls game rules",
        [](const CommandSource& source, const std::vector<std::string>& arguments) {
            return GameruleCommand::execute(source, arguments);
        },
        [](const std::string& command, int cursorPos, const CommandSource& source) {
            return GameruleCommand::suggest(command, cursorPos, source);
        }});
    commands.push_back({"kill", {}, "Kills a player",
        [](const CommandSource& source, const std::vector<std::string>& arguments) {
            return KillCommand::execute(source, arguments);
        },
        [](const std::string& command, int cursorPos, const CommandSource& source) {
            return KillCommand::suggest(command, cursorPos, source);
        }});
    commands.push_back({"damage", {}, "Applies damage to entities",
        [](const CommandSource& source, const std::vector<std::string>& arguments) {
            return DamageCommand::execute(source, arguments);
        },
        [](const std::string& command, int cursorPos, const CommandSource& source) {
            return DamageCommand::suggest(command, cursorPos, source);
        }});
    commands.push_back({"give", {}, "Gives an item to a player",
        [](const CommandSource& source, const std::vector<std::string>& arguments) {
            return GiveCommand::execute(source, arguments);
        },
        [](const std::string& command, int cursorPos, const CommandSource& source) {
            return GiveCommand::suggest(command, cursorPos, source);
        }});
    commands.push_back({"enchant", {}, "Enchants an item held by the player",
        [](const CommandSource& source, const std::vector<std::string>& arguments) {
            return EnchantCommand::execute(source, arguments);
        },
        [](const std::string& command, int cursorPos, const CommandSource& source) {
            return EnchantCommand::suggest(command, cursorPos, source);
        }});
    commands.push_back({"clear", {}, "Clears items from a player",
        [](const CommandSource& source, const std::vector<std::string>& arguments) {
            return ClearCommand::execute(source, arguments);
        },
        [](const std::string& command, int cursorPos, const CommandSource& source) {
            return ClearCommand::suggest(command, cursorPos, source);
        }});
    commands.push_back({"summon", {}, "Summons an entity",
        [](const CommandSource& source, const std::vector<std::string>& arguments) {
            return SummonCommand::execute(source, arguments);
        },
        [](const std::string& command, int cursorPos, const CommandSource& source) {
            return SummonCommand::suggest(command, cursorPos, source);
        }});
    commands.push_back({"difficulty", {}, "Sets the world difficulty",
        [](const CommandSource& source, const std::vector<std::string>& arguments) {
            return DifficultyCommand::execute(source, arguments);
        },
        [](const std::string& command, int cursorPos, const CommandSource& source) {
            return DifficultyCommand::suggest(command, cursorPos, source);
        }});
    commands.push_back({"effect", {"effects"}, "Applies or removes status effects",
        [](const CommandSource& source, const std::vector<std::string>& arguments) {
            return EffectCommand::execute(source, arguments);
        },
        [](const std::string& command, int cursorPos, const CommandSource& source) {
            return EffectCommand::suggest(command, cursorPos, source);
        }});
    commands.push_back({"time", {}, "Changes or queries the world time",
        [](const CommandSource& source, const std::vector<std::string>& arguments) {
            return TimeCommand::execute(source, arguments);
        },
        [](const std::string& command, int cursorPos, const CommandSource& source) {
            return TimeCommand::suggest(command, cursorPos, source);
        }});
    commands.push_back({"xp", {"experience"}, "Adds experience points or levels",
        [](const CommandSource& source, const std::vector<std::string>& arguments) {
            return XpCommand::execute(source, arguments);
        },
        [](const std::string& command, int cursorPos, const CommandSource& source) {
            return XpCommand::suggest(command, cursorPos, source);
        }});
    commands.push_back({"seed", {}, "Prints the world seed",
        [](const CommandSource& source, const std::vector<std::string>& arguments) {
            return SeedCommand::execute(source, arguments);
        },
        [](const std::string& command, int cursorPos, const CommandSource& source) {
            return SeedCommand::suggest(command, cursorPos, source);
        }});
    commands.push_back({"setblock", {}, "Places a single block",
        [](const CommandSource& source, const std::vector<std::string>& arguments) {
            return SetBlockCommand::execute(source, arguments);
        },
        [](const std::string& command, int cursorPos, const CommandSource& source) {
            return SetBlockCommand::suggest(command, cursorPos, source);
        }});
    commands.push_back({"fill", {}, "Fills a region with a block",
        [](const CommandSource& source, const std::vector<std::string>& arguments) {
            return FillCommand::execute(source, arguments);
        },
        [](const std::string& command, int cursorPos, const CommandSource& source) {
            return FillCommand::suggest(command, cursorPos, source);
        }});
    commands.push_back({"spawnpoint", {}, "Sets the world respawn point",
        [](const CommandSource& source, const std::vector<std::string>& arguments) {
            return SpawnPointCommand::execute(source, arguments);
        },
        [](const std::string& command, int cursorPos, const CommandSource& source) {
            return SpawnPointCommand::suggest(command, cursorPos, source);
        }});
    commands.push_back({"me", {}, "Displays an action message",
        [](const CommandSource& source, const std::vector<std::string>& arguments) {
            return MeCommand::execute(source, arguments);
        },
        [](const std::string& command, int cursorPos, const CommandSource& source) {
            return MeCommand::suggest(command, cursorPos, source);
        }});
    commands.push_back({"say", {}, "Broadcasts a message",
        [](const CommandSource& source, const std::vector<std::string>& arguments) {
            return SayCommand::execute(source, arguments);
        },
        [](const std::string& command, int cursorPos, const CommandSource& source) {
            return SayCommand::suggest(command, cursorPos, source);
        }});
    commands.push_back({"list", {}, "Lists online players",
        [](const CommandSource& source, const std::vector<std::string>& arguments) {
            return ListCommand::execute(source, arguments);
        },
        [](const std::string& command, int cursorPos, const CommandSource& source) {
            return ListCommand::suggest(command, cursorPos, source);
        }});
    commands.push_back({"help", {"?"}, "Lists all commands",
        [](const CommandSource& source, const std::vector<std::string>& arguments) {
            return HelpCommand::execute(source, arguments);
        },
        [](const std::string& command, int cursorPos, const CommandSource& source) {
            return HelpCommand::suggest(command, cursorPos, source);
        }});
    commands.push_back({"msg", {"tell", "w"}, "Sends a private message",
        [](const CommandSource& source, const std::vector<std::string>& arguments) {
            return MsgCommand::execute(source, arguments);
        },
        [](const std::string& command, int cursorPos, const CommandSource& source) {
            return MsgCommand::suggest(command, cursorPos, source);
        }});
    commands.push_back({"clone", {}, "Copies a block region",
        [](const CommandSource& source, const std::vector<std::string>& arguments) {
            return CloneCommand::execute(source, arguments);
        },
        [](const std::string& command, int cursorPos, const CommandSource& source) {
            return CloneCommand::suggest(command, cursorPos, source);
        }});
    commands.push_back({"replaceitem", {}, "Replaces items in inventories",
        [](const CommandSource& source, const std::vector<std::string>& arguments) {
            return ReplaceItemCommand::execute(source, arguments);
        },
        [](const std::string& command, int cursorPos, const CommandSource& source) {
            return ReplaceItemCommand::suggest(command, cursorPos, source);
        }});
    commands.push_back({"spreadplayers", {}, "Spreads entities out",
        [](const CommandSource& source, const std::vector<std::string>& arguments) {
            return SpreadPlayersCommand::execute(source, arguments);
        },
        [](const std::string& command, int cursorPos, const CommandSource& source) {
            return SpreadPlayersCommand::suggest(command, cursorPos, source);
        }});
    commands.push_back({"setworldspawn", {}, "Sets the world spawn point",
        [](const CommandSource& source, const std::vector<std::string>& arguments) {
            return SetWorldSpawnCommand::execute(source, arguments);
        },
        [](const std::string& command, int cursorPos, const CommandSource& source) {
            return SetWorldSpawnCommand::suggest(command, cursorPos, source);
        }});
    commands.push_back({"weather", {}, "Sets the weather",
        [](const CommandSource& source, const std::vector<std::string>& arguments) {
            return WeatherCommand::execute(source, arguments);
        },
        [](const std::string& command, int cursorPos, const CommandSource& source) {
            return WeatherCommand::suggest(command, cursorPos, source);
        }});
    commands.push_back({"defaultgamemode", {}, "Sets the default game mode for new players",
        [](const CommandSource& source, const std::vector<std::string>& arguments) {
            return DefaultGameModeCommand::execute(source, arguments);
        },
        [](const std::string& command, int cursorPos, const CommandSource& source) {
            return DefaultGameModeCommand::suggest(command, cursorPos, source);
        }});
    commands.push_back({"tellraw", {}, "Sends a raw JSON message",
        [](const CommandSource& source, const std::vector<std::string>& arguments) {
            return TellRawCommand::execute(source, arguments);
        },
        [](const std::string& command, int cursorPos, const CommandSource& source) {
            return TellRawCommand::suggest(command, cursorPos, source);
        }});
    commands.push_back({"title", {}, "Displays a title (delivered via chat)",
        [](const CommandSource& source, const std::vector<std::string>& arguments) {
            return TitleCommand::execute(source, arguments);
        },
        [](const std::string& command, int cursorPos, const CommandSource& source) {
            return TitleCommand::suggest(command, cursorPos, source);
        }});
    commands.push_back({"bossbar", {}, "Manages boss bars",
        [](const CommandSource& source, const std::vector<std::string>& arguments) {
            return BossBarCommand::execute(source, arguments);
        },
        [](const std::string& command, int cursorPos, const CommandSource& source) {
            return BossBarCommand::suggest(command, cursorPos, source);
        }});
    commands.push_back({"advancement", {}, "Grants, revokes or tests advancements",
        [](const CommandSource& source, const std::vector<std::string>& arguments) {
            return AdvancementCommand::execute(source, arguments);
        },
        [](const std::string& command, int cursorPos, const CommandSource& source) {
            return AdvancementCommand::suggest(command, cursorPos, source);
        }});
    commands.push_back({"loot", {}, "Spawns or gives loot table drops",
        [](const CommandSource& source, const std::vector<std::string>& arguments) {
            return LootCommand::execute(source, arguments);
        },
        [](const std::string& command, int cursorPos, const CommandSource& source) {
            return LootCommand::suggest(command, cursorPos, source);
        }});
    commands.push_back({"recipe", {}, "Unlocks or locks recipes",
        [](const CommandSource& source, const std::vector<std::string>& arguments) {
            return RecipeCommand::execute(source, arguments);
        },
        [](const std::string& command, int cursorPos, const CommandSource& source) {
            return RecipeCommand::suggest(command, cursorPos, source);
        }});
    commands.push_back({"save-all", {}, "Saves the server",
        [](const CommandSource& source, const std::vector<std::string>& arguments) {
            return SaveAllCommand::execute(source, arguments);
        },
        [](const std::string& command, int cursorPos, const CommandSource& source) {
            return SaveAllCommand::suggest(command, cursorPos, source);
        }});
    commands.push_back({"save-off", {}, "Disables autosave",
        [](const CommandSource& source, const std::vector<std::string>& arguments) {
            return SaveOffCommand::execute(source, arguments);
        },
        [](const std::string& command, int cursorPos, const CommandSource& source) {
            return SaveOffCommand::suggest(command, cursorPos, source);
        }});
    commands.push_back({"save-on", {}, "Enables autosave",
        [](const CommandSource& source, const std::vector<std::string>& arguments) {
            return SaveOnCommand::execute(source, arguments);
        },
        [](const std::string& command, int cursorPos, const CommandSource& source) {
            return SaveOnCommand::suggest(command, cursorPos, source);
        }});
    commands.push_back({"setidletimeout", {}, "Sets the idle kick timeout",
        [](const CommandSource& source, const std::vector<std::string>& arguments) {
            return SetIdleTimeoutCommand::execute(source, arguments);
        },
        [](const std::string& command, int cursorPos, const CommandSource& source) {
            return SetIdleTimeoutCommand::suggest(command, cursorPos, source);
        }});
}

CommandResult CommandManager::execute(const std::string& commandLine,
                                      const CommandSource& source) const {
    std::istringstream input(commandLine);
    std::string command;
    input >> command;
    if (!command.empty() && command.front() == '/') command.erase(command.begin());

    std::vector<std::string> arguments;
    std::string argument;
    while (input >> argument) arguments.push_back(std::move(argument));

    for (const auto& entry : commands) {
        if (entry.name == command ||
            std::find(entry.aliases.begin(), entry.aliases.end(), command) != entry.aliases.end()) {
            ::util::Logger::debug("Cmd", entry.name);
            return entry.execute(source, arguments);
        }
    }
    return {false, "Unknown command: /" + command};
}

} // namespace server::command
