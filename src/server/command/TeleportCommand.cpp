#include "server/command/TeleportCommand.h"
#include "server/command/CommandArgs.h"
#include "entity/PlayerEntity.h"

#include <cmath>
#include <optional>
#include <sstream>
#include <stdexcept>
#include <string>

namespace server::command {

namespace {

// Java PosArgument/RotationArgumentType: ~ = relative to the command
// source's position (rotation ~ relative to source rotation).
double parseNumber(const std::string& arg, double base) {
    if (!arg.empty() && arg.front() == '~') {
        const std::string offset = arg.substr(1);
        if (offset.empty() || offset == "+") return base;
        return base + std::stod(offset);
    }
    return std::stod(arg);
}

float wrapDegrees(float deg) {
    deg = std::fmod(deg, 360.0f);
    if (deg >= 180.0f) deg -= 360.0f;
    if (deg < -180.0f) deg += 360.0f;
    return deg;
}

// Java LookTarget: yaw/pitch that look from (ex,ey,ez) at (tx,ty,tz).
// MC yaw: 0=+Z(south), 90=-X(west); pitch positive looks down.
std::pair<float, float> lookAngles(double ex, double ey, double ez,
                                   double tx, double ty, double tz) {
    const double dx = tx - ex, dy = ty - ey, dz = tz - ez;
    const double horiz = std::sqrt(dx * dx + dz * dz);
    const float yaw = wrapDegrees(static_cast<float>(
        std::atan2(-dx, dz) * 180.0 / M_PI));
    const float pitch = wrapDegrees(static_cast<float>(
        -std::atan2(dy, horiz) * 180.0 / M_PI));
    return {yaw, pitch};
}

// Java EntityAnchorArgumentType: eyes raises the anchor by the eye
// height (players 1.62, others ~0.85 of body height).
double anchorY(const SelectorEntity& e, const std::string& anchor) {
    if (anchor != "eyes") return e.y;
    return e.y + (e.isPlayer ? 1.62 : e.height * 0.85);
}

} // namespace

CommandResult TeleportCommand::execute(const CommandSource& source,
                                        const std::vector<std::string>& arguments) {
    // Java TeleportCommand:
    //   tp <targets:entities()> <destination:entity>
    //   tp <targets:entities()> <x> <y> <z> [<yRot> <xRot>]
    //       [facing entity <entity> [feet|eyes] | facing <x> <y> <z>]
    //   tp <x> <y> <z>                      (self, keeps rotation)
    //   tp <destination:entity>             (self -> entity)
    static const char* kUsage =
        "Usage: /tp <targets> <destination>\n"
        "       /tp <targets> <x> <y> <z> [<yRot> <xRot>] "
        "[facing entity <entity> [feet|eyes] | facing <x> <y> <z>]\n"
        "       /tp <x> <y> <z>\n"
        "       /tp <destination>";
    if (arguments.empty() || !source.teleportEntities) {
        return {false, kUsage};
    }

    // Java EntityArgumentType probe: '@' selectors and the executor's
    // name are entities; anything else is a coordinate.
    auto isEntityToken = [&](const std::string& tok) {
        return !tok.empty() &&
               (tok.front() == '@' || tok == source.playerName);
    };
    auto resolveEnts = [&](const std::string& tok,
                           std::vector<SelectorEntity>& out,
                           std::string& err) -> bool {
        if (!source.resolveSelector) {
            err = "Command not available";
            return false;
        }
        const SelectorResult result = source.resolveSelector(tok, false);
        if (!result.ok) {
            err = "Invalid entity selector: " + tok;
            return false;
        }
        if (!result.matched) {
            err = "No entity was found";
            return false;
        }
        out = result.entities;
        return true;
    };

    try {
        // ---- targets form: arguments[0] is an entity ----------------
        if (isEntityToken(arguments[0])) {
            std::vector<SelectorEntity> targets;
            std::string err;
            if (!resolveEnts(arguments[0], targets, err)) {
                return {false, err};
            }
            if (arguments.size() < 2) {
                // Java: `tp <entity>` alone parses as the self ->
                // destination form, not a targets form.
                const SelectorEntity& dest = targets.front();
                const int moved = source.teleportEntities(
                    "@s", dest.x, dest.y, dest.z,
                    static_cast<float>(dest.yaw),
                    static_cast<float>(dest.pitch));
                if (moved <= 0) return {false, "No entity was found"};
                return {true, "Teleported player to " + dest.name};
            }
            const std::string& sel = arguments[0];
            const std::size_t i = 1;

            // Destination-entity form: exactly one more entity token.
            if (isEntityToken(arguments[i]) && arguments.size() == 2) {
                std::vector<SelectorEntity> dests;
                if (!resolveEnts(arguments[i], dests, err)) {
                    return {false, err};
                }
                const SelectorEntity& dest = dests.front();
                const int moved = source.teleportEntities(
                    sel, dest.x, dest.y, dest.z,
                    static_cast<float>(dest.yaw),
                    static_cast<float>(dest.pitch));
                if (moved <= 0) return {false, "No entity was found"};
                return {true, "Teleported " + std::to_string(moved) +
                                  " entit" + (moved == 1 ? "y" : "ies") +
                                  " to " + dest.name};
            }

            // Position form: <x> <y> <z> then optional rotation then
            // optional facing.
            if (arguments.size() < i + 3) return {false, kUsage};
            const double x = parseNumber(arguments[i], source.x);
            const double y = parseNumber(arguments[i + 1], source.y);
            const double z = parseNumber(arguments[i + 2], source.z);
            std::size_t j = i + 3;

            std::optional<float> yaw, pitch;
            if (j + 1 < arguments.size() &&
                arguments[j] != "facing") {
                // Java RotationArgumentType: "<yRot> <xRot>", ~ relative
                // to the source's look.
                yaw = static_cast<float>(
                    parseNumber(arguments[j], source.yaw));
                pitch = static_cast<float>(
                    parseNumber(arguments[j + 1], source.pitch));
                j += 2;
            }

            // Optional facing: `facing entity <ent> [anchor]` or
            // `facing <x> <y> <z>`.
            if (j < arguments.size()) {
                if (arguments[j] != "facing" || j + 1 >= arguments.size()) {
                    return {false, kUsage};
                }
                double tx = 0, ty = 0, tz = 0;
                if (arguments[j + 1] == "entity") {
                    if (j + 2 >= arguments.size()) return {false, kUsage};
                    std::vector<SelectorEntity> facing;
                    if (!resolveEnts(arguments[j + 2], facing, err)) {
                        return {false, err};
                    }
                    std::string anchor = "feet";
                    if (j + 3 < arguments.size()) {
                        anchor = arguments[j + 3];
                        if (anchor != "feet" && anchor != "eyes") {
                            return {false, kUsage};
                        }
                        if (j + 4 != arguments.size()) {
                            return {false, kUsage};
                        }
                    } else if (j + 3 != arguments.size()) {
                        return {false, kUsage};
                    }
                    const SelectorEntity& f = facing.front();
                    tx = f.x; ty = anchorY(f, anchor); tz = f.z;
                } else {
                    if (j + 3 >= arguments.size() ||
                        j + 4 != arguments.size()) {
                        return {false, kUsage};
                    }
                    tx = parseNumber(arguments[j + 1], source.x);
                    ty = parseNumber(arguments[j + 2], source.y);
                    tz = parseNumber(arguments[j + 3], source.z);
                }
                // Java LookTarget computes per-entity angles from each
                // target's eye position; with the common single-target
                // case the first target's eye is exact.
                const double ex = targets.empty() ? source.x : targets[0].x;
                const double ey = (targets.empty()
                                       ? source.y + 1.62
                                       : targets[0].y +
                                             (targets[0].isPlayer
                                                  ? 1.62
                                                  : targets[0].height *
                                                        0.85));
                const double ez = targets.empty() ? source.z : targets[0].z;
                const auto [fyaw, fpitch] =
                    lookAngles(ex, ey, ez, tx, ty, tz);
                yaw = fyaw;
                pitch = fpitch;
            }
            if (j != arguments.size()) return {false, kUsage};

            const int moved = source.teleportEntities(sel, x, y, z,
                                                      yaw, pitch);
            if (moved <= 0) return {false, "No entity was found"};
            return {true, "Teleported " + std::to_string(moved) +
                              " entit" + (moved == 1 ? "y" : "ies") +
                              " to " + std::to_string(x) + ", " +
                              std::to_string(y) + ", " +
                              std::to_string(z)};
        }

        // ---- self forms ---------------------------------------------
        if (arguments.size() == 1 && isEntityToken(arguments[0])) {
            // tp <destination entity> — self to the entity's position
            // and look.
            std::vector<SelectorEntity> dests;
            std::string err;
            if (!resolveEnts(arguments[0], dests, err)) {
                return {false, err};
            }
            const SelectorEntity& dest = dests.front();
            const int moved = source.teleportEntities(
                "@s", dest.x, dest.y, dest.z,
                static_cast<float>(dest.yaw),
                static_cast<float>(dest.pitch));
            if (moved <= 0) return {false, "No entity was found"};
            return {true, "Teleported player to " + dest.name};
        }
        if (arguments.size() == 3) {
            // tp <x> <y> <z> — Java's self form keeps the executor's
            // rotation (DefaultPosArgument.zero()).
            const double x = parseNumber(arguments[0], source.x);
            const double y = parseNumber(arguments[1], source.y);
            const double z = parseNumber(arguments[2], source.z);
            const int moved =
                source.teleportEntities("@s", x, y, z,
                                        std::nullopt, std::nullopt);
            if (moved <= 0) return {false, "No entity was found"};
            return {true, "Teleported player to " +
                              std::to_string(x) + ", " +
                              std::to_string(y) + ", " +
                              std::to_string(z)};
        }
    } catch (const std::exception&) {
        return {false, kUsage};
    }
    return {false, kUsage};
}

std::vector<std::string> TeleportCommand::suggest(const std::string& command, int /*cursorPos*/,
                                                  const CommandSource& source) {
    std::istringstream iss(command);
    std::string token;
    std::vector<std::string> args;
    while (iss >> token) args.push_back(token);

    std::vector<std::string> suggestions;
    const std::string prefix = args.empty() ? "/tp" : args[0];
    // Java suggests entity selectors in the targets position and
    // tilde-relative coordinates elsewhere.
    if (args.size() == 1) {
        suggestions.push_back(prefix + " @s ");
        suggestions.push_back(prefix + " @p ");
        suggestions.push_back(prefix + " @a ");
        suggestions.push_back(prefix + " @e ");
        suggestions.push_back(prefix + " ~ ~ ~");
        if (!source.playerName.empty()) {
            suggestions.push_back(prefix + " " + source.playerName);
        }
    } else if (args.size() <= 4) {
        suggestions.push_back(prefix + " ~ ~ ~");
    }
    return suggestions;
}

} // namespace server::command
