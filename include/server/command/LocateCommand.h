#pragma once

#include "effect/StatusEffect.h"
#include "inventory/PlayerInventory.h"
#include "world/structure/StructureManager.h"

#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>

class PlayerEntity;

namespace server::command {

struct CommandResult {
    bool success = false;
    std::string message;
    int gameModeId = -1;
};

struct CommandSource {
    std::int64_t worldSeed = 0;
    int x = 0;
    int z = 0;
    double y = 0.0;
    float yaw = 0.0f;
    float pitch = 0.0f;
    std::string playerName;
    world::structure::BiomeLookup biomeAt;
    PlayerEntity* player = nullptr;
    // Server-side player inventory; null on the client suggestion path.
    inventory::PlayerInventory* inventory = nullptr;
    // Pushes an updated slot back to the client (server -> client sync).
    std::function<void(int slot, const inventory::ItemStack& stack)> sendInventorySlot;
    // Teleports the executing player (server -> client position correction).
    // Null on the client suggestion path.
    std::function<void(double x, double y, double z, float yaw, float pitch)> teleportPlayer;
    // Kills the executing player (server -> vitals + respawn). Null on the
    // client suggestion path.
    std::function<void()> killPlayer;
    // Kills entities matching a Java-style selector: "@e", "@e[type=...]",
    // a bare entity-type name ("cow"/"minecraft:cow"), or a numeric entity
    // id. Returns the number of entities killed, or -1 when the selector is
    // unsupported/unknown. Null on the client suggestion path. Player
    // targets are handled through killPlayer instead.
    std::function<int(const std::string& selector)> killEntities;
    // /damage — deals `amount` damage to every alive animal matching the
    // same selector syntax as killEntities (returns count, -1 = bad
    // selector). damagePlayer applies the LivingEntity.damage pipeline
    // (armor/resistance/i-frames) to the executor. Null on the client
    // suggestion path.
    std::function<int(const std::string& selector, float amount)> damageEntities;
    std::function<void(float amount)> damagePlayer;
    // Spawns an entity of the given EntityTypes raw id at a position in the
    // player's current dimension (server -> animals_ + spawn packet). Null
    // on the client suggestion path. Returns false when the type can't spawn.
    std::function<bool(int typeId, double x, double y, double z)> spawnEntity;
    // World difficulty (Java Difficulty ordinal: 0=peaceful 1=easy 2=normal
    // 3=hard). Null on the client suggestion path.
    std::function<void(int difficulty)> setDifficulty;
    std::function<int()> getDifficulty;
    // Status effects (Java /effect give|clear) on the executing player.
    // applyStatusEffect returns false with outMessage set on failure;
    // instant effects apply once without persisting. Null on the client
    // suggestion path.
    std::function<bool(effect::Id, int amplifier, int durationTicks,
                       std::string& outMessage)> applyStatusEffect;
    std::function<bool(effect::Id)> clearStatusEffect;
    // /time — the overworld day/night clock. set/add take raw ticks (the
    // command resolves named presets); values wrap mod 24000. Null on the
    // client suggestion path.
    std::function<void(std::int64_t timeOfDay)> setTimeOfDay;
    std::function<void(std::int64_t delta)> addTimeOfDay;
    std::function<std::int64_t()> getTimeOfDay;
    std::function<std::int64_t()> getWorldAge;
    // /xp — points go through Java addExperience semantics; levels adjust
    // the level counter directly (addExperience ignores non-positive
    // amounts). Null on the client suggestion path.
    std::function<void(float points)> addExperiencePoints;
    std::function<void(int levels)> addExperienceLevels;
    std::function<int()> getExperienceLevel;
    // /seed — the world seed. Null on the client suggestion path.
    std::function<std::int64_t()> getSeed;
    // /setblock /fill — world block writes in the player's dimension.
    // `name` is a block identifier optionally with [prop=val] state
    // (e.g. "minecraft:oak_stairs[facing=north]"); mode is 0=replace,
    // 1=destroy (drops loot), 2=keep (air cells only). setBlockAt returns
    // false when the position is unloaded or keep-mode rejects it;
    // fillBlocks returns the number of changed cells or -1 on error.
    // Null on the client suggestion path.
    std::function<bool(int x, int y, int z, const std::string& name,
                       int mode)> setBlockAt;
    std::function<int(int x1, int y1, int z1, int x2, int y2, int z2,
                      const std::string& name, int mode)> fillBlocks;
    // /spawnpoint — moves the world respawn point. Null on the client
    // suggestion path.
    std::function<void(int x, int y, int z)> setSpawnPoint;
    // /clone <begin> <end> <destination> [replace|masked|filtered <block>]
    // [force|move|normal] — copies a block region. filterMode: 0=replace
    // (every source block), 1=masked (non-air source only), 2=filtered
    // (source state equals filterSpec). overlapMode: 0=normal (overlap
    // fails), 1=force, 2=move (source cleared to air after copying).
    // Returns the full command result (success message or error). Null
    // on the client suggestion path.
    std::function<CommandResult(int x1, int y1, int z1, int x2, int y2,
                                int z2, int destX, int destY, int destZ,
                                int filterMode, const std::string& filterSpec,
                                int overlapMode)> cloneBlocks;
    // /spreadplayers <cx> <cz> <spreadDistance> <maxRange> [under
    // <maxHeight>] <respectTeams> <targets> — scatters matching entities
    // around a center (Java SpreadPlayersCommand pile relaxation). Returns
    // the full command result. Null on the client suggestion path.
    std::function<CommandResult(double centerX, double centerZ,
                                float spreadDistance, float maxRange,
                                int maxHeight, bool respectTeams,
                                const std::string& targets)> spreadPlayers;
    // /replaceitem block <pos> container.<slot> <item> [count] — writes
    // into a chest/trapped_chest inventory. Returns the command result.
    // Null on the client suggestion path.
    std::function<CommandResult(int x, int y, int z, int slot,
                                int itemId, int count)> replaceBlockItem;
    // /weather clear|rain|thunder [duration] — sets the overworld rain /
    // thunder state (duration schedules an auto-clear server-side).
    // Null on the client suggestion path.
    std::function<void(bool raining, bool thundering,
                        std::int64_t clearAfterTicks)> setWeather;
    // /defaultgamemode — the game mode new players join with. Null on the
    // client suggestion path.
    std::function<void(int gameModeId)> setDefaultGameMode;
    // /bossbar — forwards one BossBarS2CPacket action to the client.
    // barId is the command's bar name ("dragon" etc.); the hook owns the
    // name->uuid registry and resolves it for REMOVE/UPDATE actions.
    // For ADD, uuid is ignored (the hook assigns one). action/color/style
    // use the packet's enums. Null on the client suggestion path.
    std::function<void(int action, const std::string& barId,
                       const std::string& title, float health, int color,
                       int style)> sendBossBar;
    // /advancement grant|revoke|test <id> — returns the command result.
    // Null on the client suggestion path.
    std::function<CommandResult(const std::string& action,
                                const std::string& id)> advancementCommand;
    // /loot spawn <pos> <table> | give <player> <table> — rolls a loot
    // table ("chests/simple_dungeon" etc.); give targets the executor.
    // Null on the client suggestion path.
    std::function<CommandResult(const std::string& mode,
                                const std::string& table, double x,
                                double y, double z)> lootCommand;
    // /recipe give|take <*|ids...> — unlock state for the recipe book.
    // Null on the client suggestion path.
    std::function<CommandResult(const std::string& action,
                                const std::vector<std::string>& ids)>
        recipeCommand;
    // Dedicated-server world commands: /save-all flushes the world save,
    // /save-off|on toggles the periodic autosave, /setidletimeout stores
    // the idle-kick minutes (singleplayer: informational only).
    // Null on the client suggestion path.
    std::function<CommandResult()> saveAllWorld;
    std::function<void(bool enabled)> setAutosaveEnabled;
    std::function<void(int minutes)> setIdleTimeout;
};

// A registered command, mirroring Java's CommandDispatcher entries.
// Each command provides its own execute and suggest functions; suggestion
// data comes from the relevant registry (items, gamerules, structures).
struct Command {
    std::string name;
    std::vector<std::string> aliases;
    std::string description;
    std::function<CommandResult(const CommandSource&, const std::vector<std::string>&)> execute;
    // Brigadier-style suggestion provider: (command line, cursor pos, source).
    std::function<std::vector<std::string>(const std::string&, int, const CommandSource&)> suggest;
};

class LocateCommand {
public:
    static CommandResult execute(const CommandSource& source, const std::vector<std::string>& arguments);
    static CommandResult executeBiome(const CommandSource& source, const std::vector<std::string>& arguments);
    static CommandResult executeFeature(const CommandSource& source, const std::vector<std::string>& arguments);
    static std::vector<std::string> suggest(const std::string& command, int cursorPos,
                                            const CommandSource& source);
    static std::vector<std::string> suggestBiome(const std::string& command, int cursorPos,
                                                 const CommandSource& source);
    static std::vector<std::string> suggestFeature(const std::string& command, int cursorPos,
                                                   const CommandSource& source);
};

} // namespace server::command
