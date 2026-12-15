#include "nbt/CompoundTag.h"
#include "nbt/NbtHelper.h"
#include "nbt/StringNbtReader.h"
#include "server/command/EntitySelectorOptions.h"

#include "entity/EntityType.h"
#include "predicate/NumberRange.h"
#include "server/command/CommandSyntaxException.h"
#include "server/command/EntitySelectorReader.h"
#include "server/command/FloatRangeArgument.h"
#include "server/command/StringReader.h"
#include "util/math/Vec3d.h"

#include <algorithm>
#include <cctype>
#include <map>
#include <set>

namespace server::command {
namespace EntitySelectorOptions {
namespace {

// Java MathHelper.wrapDegrees: degrees - 360*floor(degrees/360).
float wrapDegrees(float degrees) {
    return degrees - 360.0f * std::floor(degrees / 360.0f);
}

std::string lower(std::string s) {
    for (char& c : s) c = static_cast<char>(std::tolower(c));
    return s;
}

// Java Identifier.fromCommandInput: [a-z0-9_.-] namespace, [a-z0-9_./-]
// path, optional single ':'. Bare ids get the minecraft: namespace.
std::string readIdentifier(StringReader& reader) {
    const int start = reader.getCursor();
    while (reader.canRead()) {
        const char c = reader.peek();
        const bool ok = (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') ||
            c == '_' || c == '-' || c == '.' || c == '/' || c == ':';
        if (!ok) break;
        reader.skip();
    }
    std::string id = reader.getString().substr(start,
                                               reader.getCursor() - start);
    if (id.empty()) {
        throw CommandSyntaxException("argument.id.invalid",
                                     reader.getRemaining());
    }
    // Java allows one ':' separating namespace and path.
    if (std::count(id.begin(), id.end(), ':') > 1 ||
        id.front() == ':' || id.back() == ':') {
        throw CommandSyntaxException("argument.id.invalid",
                                     reader.getRemaining(), id);
    }
    if (id.find(':') == std::string::npos) id = "minecraft:" + id;
    return id;
}

// GameMode.byName(string, NOT_SET): case-insensitive name lookup.
// Returns -1 for NOT_SET/unknown (caller throws INVALID_MODE).
int gameModeByName(const std::string& name) {
    const std::string n = lower(name);
    if (n == "survival") return 0;
    if (n == "creative") return 1;
    if (n == "adventure") return 2;
    if (n == "spectator") return 3;
    return -1;
}

// ---- option handlers (Java EntitySelectorOptions.register lambdas) ----

void handleName(EntitySelectorReader& reader) {
    StringReader& r = reader.getReader();
    const int i = r.getCursor();
    const bool negate = reader.readNegationCharacter();
    const std::string value = r.readString();
    if (reader.excludesName() && !negate) {
        r.setCursor(i);
        throw CommandSyntaxException("argument.entity.options.inapplicable",
                                     r.getRemaining(), "name");
    }
    if (negate) {
        reader.setExcludesName(true);
    } else {
        reader.setSelectsName(true);
    }
    reader.setPredicate(
        [value, negate](const SelectorEntity& e, const SelectorContext&) {
            return (e.name == value) != negate;
        });
}

void handleDistance(EntitySelectorReader& reader) {
    StringReader& r = reader.getReader();
    const int i = r.getCursor();
    predicate::FloatRange range = predicate::FloatRange::parse(r);
    const auto negative = [](std::optional<float> v) {
        return v.has_value() && *v < 0.0f;
    };
    if (negative(range.getMin()) || negative(range.getMax())) {
        r.setCursor(i);
        throw CommandSyntaxException(
            "argument.entity.options.distance.negative", r.getRemaining());
    }
    reader.setDistance(range);
    reader.setLocalWorldOnly();
}

void handleLevel(EntitySelectorReader& reader) {
    StringReader& r = reader.getReader();
    const int i = r.getCursor();
    predicate::IntRange range = predicate::IntRange::parse(r);
    const auto negative = [](std::optional<std::int32_t> v) {
        return v.has_value() && *v < 0;
    };
    if (negative(range.getMin()) || negative(range.getMax())) {
        r.setCursor(i);
        throw CommandSyntaxException(
            "argument.entity.options.level.negative", r.getRemaining());
    }
    reader.setLevelRange(range);
    reader.setIncludesNonPlayers(false);
}

void handleX(EntitySelectorReader& reader) {
    reader.setLocalWorldOnly();
    reader.setX(reader.getReader().readDouble());
}
void handleY(EntitySelectorReader& reader) {
    reader.setLocalWorldOnly();
    reader.setY(reader.getReader().readDouble());
}
void handleZ(EntitySelectorReader& reader) {
    reader.setLocalWorldOnly();
    reader.setZ(reader.getReader().readDouble());
}
void handleDx(EntitySelectorReader& reader) {
    reader.setLocalWorldOnly();
    reader.setDx(reader.getReader().readDouble());
}
void handleDy(EntitySelectorReader& reader) {
    reader.setLocalWorldOnly();
    reader.setDy(reader.getReader().readDouble());
}
void handleDz(EntitySelectorReader& reader) {
    reader.setLocalWorldOnly();
    reader.setDz(reader.getReader().readDouble());
}

void handleXRotation(EntitySelectorReader& reader) {
    reader.setPitchRange(FloatRangeArgument::parse(
        reader.getReader(), true, &wrapDegrees));
}
void handleYRotation(EntitySelectorReader& reader) {
    reader.setYawRange(FloatRangeArgument::parse(
        reader.getReader(), true, &wrapDegrees));
}

void handleLimit(EntitySelectorReader& reader) {
    StringReader& r = reader.getReader();
    const int i = r.getCursor();
    const int limit = r.readInt();
    if (limit < 1) {
        r.setCursor(i);
        throw CommandSyntaxException(
            "argument.entity.options.limit.toosmall", r.getRemaining());
    }
    reader.setLimit(limit);
    reader.setHasLimit(true);
}

void handleSort(EntitySelectorReader& reader) {
    StringReader& r = reader.getReader();
    const int i = r.getCursor();
    const std::string sort = r.readUnquotedString();
    EntitySelector::Sort sorter;
    if (sort == "nearest") {
        sorter = EntitySelector::Sort::Nearest;
    } else if (sort == "furthest") {
        sorter = EntitySelector::Sort::Furthest;
    } else if (sort == "random") {
        sorter = EntitySelector::Sort::Random;
    } else if (sort == "arbitrary") {
        sorter = EntitySelector::Sort::Arbitrary;
    } else {
        r.setCursor(i);
        throw CommandSyntaxException(
            "argument.entity.options.sort.irreversible", r.getRemaining(),
            sort);
    }
    reader.setSorter(sorter);
    reader.setHasSorter(true);
}

void handleGameMode(EntitySelectorReader& reader) {
    StringReader& r = reader.getReader();
    const int i = r.getCursor();
    const bool negate = reader.readNegationCharacter();
    if (reader.excludesGameMode() && !negate) {
        r.setCursor(i);
        throw CommandSyntaxException(
            "argument.entity.options.inapplicable", r.getRemaining(),
            "gamemode");
    }
    const std::string mode = r.readUnquotedString();
    const int gameMode = gameModeByName(mode);
    if (gameMode < 0) {
        r.setCursor(i);
        throw CommandSyntaxException(
            "argument.entity.options.mode.invalid", r.getRemaining(), mode);
    }
    reader.setIncludesNonPlayers(false);
    reader.setPredicate(
        [gameMode, negate](const SelectorEntity& e, const SelectorContext&) {
            if (!e.isPlayer) return false;
            return (e.gameMode == gameMode) != negate;
        });
    if (negate) {
        reader.setExcludesGameMode(true);
    } else {
        reader.setSelectsGameMode(true);
    }
}

void handleTeam(EntitySelectorReader& reader) {
    StringReader& r = reader.getReader();
    const bool negate = reader.readNegationCharacter();
    const std::string team = r.readUnquotedString();
    reader.setPredicate(
        [team, negate](const SelectorEntity& e, const SelectorContext&) {
            if (!e.isLiving) return false;
            return (e.team == team) != negate;
        });
    if (negate) {
        reader.setExcludesTeam(true);
    } else {
        reader.setSelectsTeam(true);
    }
}

void handleType(EntitySelectorReader& reader) {
    StringReader& r = reader.getReader();
    const int i = r.getCursor();
    const bool negate = reader.readNegationCharacter();
    if (reader.excludesEntityType() && !negate) {
        r.setCursor(i);
        throw CommandSyntaxException(
            "argument.entity.options.inapplicable", r.getRemaining(),
            "type");
    }
    if (negate) reader.setExcludesEntityType();
    const bool isTag = reader.readTagCharacter();
    const std::string id = readIdentifier(r);
    if (isTag) {
        // Java resolves the id against the entity-type tag manager; we have
        // no entity-type tags, so membership is always false — negated tag
        // selectors therefore match everything, exactly like Java on a
        // world where no entity type carries the tag.
        reader.setPredicate(
            [negate](const SelectorEntity&, const SelectorContext&) {
                return negate; // contains()==false -> false != negate
            });
        return;
    }
    // Validate against the entity-type registry ("minecraft:player" is a
    // valid selector type even though it isn't a spawnable def).
    const bool isPlayer = id == "minecraft:player";
    if (!isPlayer && !entity::EntityTypes::byIdentifier(id)) {
        r.setCursor(i);
        throw CommandSyntaxException(
            "argument.entity.options.type.invalid", r.getRemaining(), id);
    }
    if (isPlayer && !negate) reader.setIncludesNonPlayers(false);
    reader.setPredicate(
        [id, isPlayer, negate](const SelectorEntity& e,
                               const SelectorContext&) {
            const bool match = isPlayer ? e.isPlayer : e.typeId == id;
            return match != negate;
        });
    if (!negate) reader.setEntityType(id);
}

void handleTag(EntitySelectorReader& reader) {
    StringReader& r = reader.getReader();
    const bool negate = reader.readNegationCharacter();
    const std::string tag = r.readUnquotedString();
    reader.setPredicate(
        [tag, negate](const SelectorEntity& e, const SelectorContext&) {
            bool contains;
            if (tag.empty()) {
                contains = e.tags.empty();
            } else {
                contains = std::find(e.tags.begin(), e.tags.end(), tag) !=
                           e.tags.end();
            }
            return contains != negate;
        });
}

// Java nbt=: parses a compound tag with StringNbtReader and
// NbtHelper-matches it against the entity's serialized NBT (plus
// SelectedItem for players). Our entities carry no NBT store, so the
// subject is an empty compound: nbt={} matches everything (Java's empty
// standard matches any subject) and any non-empty fragment fails on the
// missing keys — identical outcomes to Java on an entity without them.
void handleNbt(EntitySelectorReader& reader) {
    StringReader& r = reader.getReader();
    const bool negate = reader.readNegationCharacter();
    nbt::StringNbtReader snbt(r);
    auto compound = snbt.parseCompoundTag();
    // Shared empty subject — entities expose no serialized NBT.
    static const auto emptySubject = std::make_shared<nbt::CompoundTag>();
    reader.setPredicate(
        [compound, negate](const SelectorEntity&, const SelectorContext&) {
            return nbt::NbtHelper::matches(compound.get(),
                                           emptySubject.get(),
                                           true) != negate;
        });
}

void handleScores(EntitySelectorReader& reader) {
    StringReader& r = reader.getReader();
    r.expect('{');
    r.skipWhitespace();
    std::map<std::string, predicate::IntRange> ranges;
    while (r.canRead() && r.peek() != '}') {
        r.skipWhitespace();
        const std::string objective = r.readUnquotedString();
        r.skipWhitespace();
        r.expect('=');
        r.skipWhitespace();
        ranges.emplace(objective, predicate::IntRange::parse(r));
        r.skipWhitespace();
        if (!r.canRead() || r.peek() != ',') break;
        r.skip();
    }
    r.expect('}');
    if (!ranges.empty()) {
        // Java looks objectives up on the server scoreboard; we have no
        // scoreboard, so getNullableObjective is always null -> no match.
        reader.setPredicate(
            [](const SelectorEntity&, const SelectorContext&) {
                return false;
            });
    }
    reader.setSelectsScores(true);
}

void handleAdvancements(EntitySelectorReader& reader) {
    StringReader& r = reader.getReader();
    struct Entry {
        bool checkDone = false;
        bool expectedDone = false;
        // criterion -> expected obtained state (empty = done check only)
        std::map<std::string, bool> criteria;
    };
    std::map<std::string, Entry> entries;
    r.expect('{');
    r.skipWhitespace();
    while (r.canRead() && r.peek() != '}') {
        r.skipWhitespace();
        const std::string id = readIdentifier(r);
        r.skipWhitespace();
        r.expect('=');
        r.skipWhitespace();
        Entry entry;
        if (r.canRead() && r.peek() == '{') {
            r.skipWhitespace();
            r.expect('{');
            r.skipWhitespace();
            while (r.canRead() && r.peek() != '}') {
                r.skipWhitespace();
                const std::string criterion = r.readUnquotedString();
                r.skipWhitespace();
                r.expect('=');
                r.skipWhitespace();
                entry.criteria[criterion] = r.readBoolean();
                r.skipWhitespace();
                if (!r.canRead() || r.peek() != ',') break;
                r.skip();
            }
            r.skipWhitespace();
            r.expect('}');
            r.skipWhitespace();
        } else {
            entry.checkDone = true;
            entry.expectedDone = r.readBoolean();
        }
        entries[id] = std::move(entry);
        r.skipWhitespace();
        if (!r.canRead() || r.peek() != ',') break;
        r.skip();
    }
    r.expect('}');
    if (!entries.empty()) {
        reader.setIncludesNonPlayers(false);
        reader.setPredicate(
            [entries](const SelectorEntity& e, const SelectorContext& ctx) {
                if (!e.isPlayer) return false;
                for (const auto& [id, entry] : entries) {
                    // Java: advancement != null && predicate.test(progress)
                    if (!ctx.advancementExists ||
                        !ctx.advancementExists(id)) {
                        return false;
                    }
                    if (entry.checkDone) {
                        const bool done = ctx.advancementIsDone &&
                            ctx.advancementIsDone(e, id);
                        if (done != entry.expectedDone) return false;
                        continue;
                    }
                    // Java {crit=bool,...}: criterionProgress != null &&
                    // isObtained() == expected for every named criterion.
                    for (const auto& [criterion, expected] : entry.criteria) {
                        const std::optional<bool> obtained =
                            ctx.advancementCriterionObtained &&
                            ctx.advancementCriterionObtained(e, id,
                                                             criterion);
                        if (!obtained || *obtained != expected) return false;
                    }
                }
                return true;
            });
    }
    reader.setSelectsAdvancements(true);
}

void handlePredicate(EntitySelectorReader& reader) {
    StringReader& r = reader.getReader();
    const bool negate = reader.readNegationCharacter();
    (void)readIdentifier(r); // loot-condition id; no predicate manager
    // Java: serverWorld.getServer().getPredicateManager().get(id) -> null
    // -> return false (before the negation xor).
    reader.setPredicate(
        [](const SelectorEntity&, const SelectorContext&) { return false; });
    (void)negate;
}

std::map<std::string, SelectorOption>& table() {
    static std::map<std::string, SelectorOption> options;
    return options;
}

void putOption(const std::string& id, SelectorHandler handler,
               std::function<bool(const EntitySelectorReader&)> condition,
               const char* descriptionKey) {
    table()[id] = SelectorOption{std::move(handler), std::move(condition),
                                 descriptionKey};
}

} // namespace

void registerOptions() {
    auto& o = table();
    if (!o.empty()) return;

    putOption("name", handleName,
              [](const EntitySelectorReader& r) { return !r.selectsName(); },
              "argument.entity.options.name.description");
    putOption("distance", handleDistance,
              [](const EntitySelectorReader& r) {
                  return r.getDistance().isDummy();
              },
              "argument.entity.options.distance.description");
    putOption("level", handleLevel,
              [](const EntitySelectorReader& r) {
                  return r.getLevelRange().isDummy();
              },
              "argument.entity.options.level.description");
    putOption("x", handleX,
              [](const EntitySelectorReader& r) { return !r.getX(); },
              "argument.entity.options.x.description");
    putOption("y", handleY,
              [](const EntitySelectorReader& r) { return !r.getY(); },
              "argument.entity.options.y.description");
    putOption("z", handleZ,
              [](const EntitySelectorReader& r) { return !r.getZ(); },
              "argument.entity.options.z.description");
    putOption("dx", handleDx,
              [](const EntitySelectorReader& r) { return !r.getDx(); },
              "argument.entity.options.dx.description");
    putOption("dy", handleDy,
              [](const EntitySelectorReader& r) { return !r.getDy(); },
              "argument.entity.options.dy.description");
    putOption("dz", handleDz,
              [](const EntitySelectorReader& r) { return !r.getDz(); },
              "argument.entity.options.dz.description");
    putOption("x_rotation", handleXRotation,
              [](const EntitySelectorReader& r) { return !r.hasPitchRange(); },
              "argument.entity.options.x_rotation.description");
    putOption("y_rotation", handleYRotation,
              [](const EntitySelectorReader& r) { return !r.hasYawRange(); },
              "argument.entity.options.y_rotation.description");
    putOption("limit", handleLimit,
              [](const EntitySelectorReader& r) {
                  return !r.isSenderOnly() && !r.hasLimit();
              },
              "argument.entity.options.limit.description");
    putOption("sort", handleSort,
              [](const EntitySelectorReader& r) {
                  return !r.isSenderOnly() && !r.hasSorter();
              },
              "argument.entity.options.sort.description");
    putOption("gamemode", handleGameMode,
              [](const EntitySelectorReader& r) { return !r.selectsGameMode(); },
              "argument.entity.options.gamemode.description");
    putOption("team", handleTeam,
              [](const EntitySelectorReader& r) { return !r.selectsTeam(); },
              "argument.entity.options.team.description");
    putOption("type", handleType,
              [](const EntitySelectorReader& r) {
                  return !r.selectsEntityType();
              },
              "argument.entity.options.type.description");
    putOption("tag", handleTag,
              [](const EntitySelectorReader&) { return true; },
              "argument.entity.options.tag.description");
    putOption("nbt", handleNbt,
              [](const EntitySelectorReader&) { return true; },
              "argument.entity.options.nbt.description");
    putOption("scores", handleScores,
              [](const EntitySelectorReader& r) { return !r.selectsScores(); },
              "argument.entity.options.scores.description");
    putOption("advancements", handleAdvancements,
              [](const EntitySelectorReader& r) {
                  return !r.selectsAdvancements();
              },
              "argument.entity.options.advancements.description");
    putOption("predicate", handlePredicate,
              [](const EntitySelectorReader&) { return true; },
              "argument.entity.options.predicate.description");
}

const std::map<std::string, SelectorOption>& options() {
    registerOptions();
    return table();
}

SelectorHandler getHandler(EntitySelectorReader& reader,
                           const std::string& option, int restoreCursor) {
    registerOptions();
    const auto it = table().find(option);
    if (it != table().end()) {
        if (it->second.condition(reader)) return it->second.handler;
        throw CommandSyntaxException(
            "argument.entity.options.inapplicable", reader.getReader().getRemaining(),
            option);
    }
    reader.getReader().setCursor(restoreCursor);
    throw CommandSyntaxException(
        "argument.entity.options.unknown", reader.getReader().getRemaining(),
        option);
}

std::vector<std::string> applicableOptions(const EntitySelectorReader& reader) {
    registerOptions();
    std::vector<std::string> out;
    for (const auto& [name, option] : table()) {
        if (option.condition(reader)) out.push_back(name);
    }
    return out;
}

} // namespace EntitySelectorOptions
} // namespace server::command
