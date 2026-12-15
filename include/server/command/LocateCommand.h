#pragma once

#include "effect/StatusEffect.h"
#include "inventory/PlayerInventory.h"
#include "server/command/EntitySelector.h"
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

// Java EntityArgumentType resolution result: ok=false carries the
// CommandSyntaxException key when the selector is malformed or
// permission-denied; matched=false means the selector parsed but
// resolved to zero entities (Java's *_NOT_FOUND exceptions).
struct SelectorResult {
    bool ok = false;
    bool matched = false;
    std::string errorKey;
    std::vector<SelectorEntity> entities;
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
    // /tp — Java TeleportCommand: teleports every entities() match.
    // yaw/pitch are disengaged when nullopt — each entity keeps its own
    // rotation (Java's no-rotation form); when set they override (Java's
    // explicit rotation and destination-entity forms). Returns count or
    // -1 on a bad selector. Null on the client path.
    std::function<int(const std::string& selector, double x, double y,
                      double z, std::optional<float> yaw,
                      std::optional<float> pitch)> teleportEntities;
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
    // Java EffectCommand uses EntityArgumentType.entities() — every
    // living match (players AND animals) is affected. giveEffectEntities
    // returns the count of entities the effect applied to, or -1 on a
    // bad selector; clearEffectEntities mirrors executeClear's two
    // forms (id.has_value() = specific effect, nullopt = clear all) and
    // returns the affected count or -1. Null on the client path.
    std::function<int(const std::string& selector, effect::Id id,
                      int amplifier, int durationTicks)> giveEffectEntities;
    std::function<int(const std::string& selector,
                      std::optional<effect::Id> id)> clearEffectEntities;
    // /tellraw — Java TellRawCommand: sends the raw text-component JSON
    // to each players() match as a chat message. Returns the number of
    // recipients or -1 on a bad selector. Null on the client path.
    std::function<int(const std::string& selector,
                      const std::string& json)> tellRawPlayers;
    // /title — Java TitleCommand: sends TitleS2CPacket to each players()
    // match. action is the TitleS2CPacket.Action ordinal
    // (0=title 1=subtitle 2=actionbar 3=times 4=clear 5=reset);
    // `title` is the raw text-component JSON for actions 0-2 (the hook
    // flattens it to §-text; empty otherwise); fadeIn/stay/fadeOut are
    // ticks for action 3 (-1 keeps the current value client-side).
    // Returns recipients or -1 on a bad selector. Null on the client
    // path.
    std::function<int(const std::string& selector, int action,
                      const std::string& titleJson, int fadeIn, int stay,
                      int fadeOut)> titlePlayers;
    // /time — the overworld day/night clock. set/add take raw ticks (the
    // command resolves named presets); values wrap mod 24000. Null on the
    // client suggestion path.
    std::function<void(std::int64_t timeOfDay)> setTimeOfDay;
    std::function<void(std::int64_t delta)> addTimeOfDay;
    std::function<std::int64_t()> getTimeOfDay;
    std::function<std::int64_t()> getWorldAge;
    // /xp — Java ExperienceCommand: `xp|experience add|set|query
    // <targets> <amount> [points|levels]`. add/set take players()
    // targets; query takes a single player() target. unit: 0=points,
    // 1=levels, 2=query-points, 3=query-levels. Returns the affected
    // count (or the queried value for query), -1 on a bad selector,
    // -2 when a points-set is out of range. Null on the client
    // suggestion path.
    std::function<int(const std::string& target, int amount, int unit,
                      bool set)> xpCommand;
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
    // /bossbar — Java BossBarCommand ops against the server-side
    // CommandBossBar registry (value/max/visible/player membership).
    // op selects the operation:
    //   0=add(id,text) 1=remove(id) 2=list 3=set-name(id,text)
    //   4=set-color(id,color) 5=set-style(id,style)
    //   6=set-value(id,number) 7=set-max(id,number)
    //   8=set-visible(id,flag) 9=set-players(id,players-selector)
    //   10=get-value(id) 11=get-max(id) 12=get-visible(id)
    //   13=get-players(id)
    // color/style use BossBarS2CPacket.Color/Style ordinals. Null on
    // the client suggestion path.
    std::function<CommandResult(int op, const std::string& barId,
                                const std::string& text, int number,
                                int color, int style, bool flag,
                                const std::string& players)>
        bossBarCommand;
    // /advancement — Java AdvancementCommand:
    //   grant|revoke <targets:players()> (only|from|until|through)
    //     <advancement> [criterion] | everything
    // `targets` is the raw selector text (already validated through
    // resolveSelector by the command layer); `spec` is the mode+id text
    // ("only story/foo", "everything", ...); `criterion` is non-empty
    // only for `only <adv> <criterion>`. Returns the command result.
    // Null on the client suggestion path.
    std::function<CommandResult(const std::string& action,
                                const std::string& targets,
                                const std::string& spec,
                                const std::string& criterion)>
        advancementCommand;
    // /loot — Java LootCommand modes: give (players() targets) and
    // spawn (position). `target` is the raw selector for give (empty
    // for spawn); x/y/z are the spawn position. Null on the client
    // suggestion path.
    std::function<CommandResult(const std::string& mode,
                                const std::string& target,
                                const std::string& table, double x,
                                double y, double z)> lootCommand;
    // /recipe give|take <targets:players()> <*|ids...> — unlock state
    // for the recipe book. `target` is the raw selector (already
    // validated). Null on the client suggestion path.
    std::function<CommandResult(const std::string& action,
                                const std::string& target,
                                const std::vector<std::string>& ids)>
        recipeCommand;
    // Dedicated-server world commands: /save-all flushes the world save,
    // /save-off|on toggles the periodic autosave, /setidletimeout stores
    // the idle-kick minutes (singleplayer: informational only).
    // Null on the client suggestion path.
    std::function<CommandResult()> saveAllWorld;
    std::function<void(bool enabled)> setAutosaveEnabled;
    std::function<void(int minutes)> setIdleTimeout;
    // Java EntityArgumentType.players()/entities(): resolves a full
    // selector (@p/@a/@r/@s/@e[...], player name) against the live world.
    // playersOnly=true routes through EntitySelector::getPlayers like
    // Java's players() argument type; false uses getEntities. Singleplayer
    // resolves against the one player plus animals_/droppedItems_.
    // Null on the client suggestion path.
    std::function<SelectorResult(const std::string& selector,
                                 bool playersOnly)> resolveSelector;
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
