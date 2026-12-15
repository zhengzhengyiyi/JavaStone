#pragma once

#include "predicate/NumberRange.h"
#include "util/math/Box.h"
#include "util/math/Vec3d.h"

#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <vector>

namespace server::command {

/**
 * Lightweight entity view the selector machinery evaluates. Java predicates
 * receive live Entity objects; our entities are polymorphic with thin
 * common state, so the reader/selector operate on this snapshot instead.
 * Callers map results back to live entities via (isPlayer, id).
 */
struct SelectorEntity {
    int id = 0;                    // entity id (animals_ key / entity id)
    bool isPlayer = false;
    bool isLiving = true;          // Java LivingEntity (players+mobs, not items)
    bool alive = true;             // Java Entity.isAlive (@e base predicate)
    std::string name;              // Java getName().getString()
    std::string typeId;            // namespaced, e.g. "minecraft:cow"
    double x = 0.0, y = 0.0, z = 0.0;
    float yaw = 0.0f, pitch = 0.0f;
    int gameMode = -1;             // players only: 0=survival..3=spectator
    int experienceLevel = 0;       // players only
    std::string team;              // scoreboard team name ("" = no team)
    std::vector<std::string> tags; // scoreboard tags
    float width = 0.6f;
    float height = 1.8f;
    int dimension = 0;             // world::Dimension ordinal
};

/**
 * Everything EntitySelector needs from the server side: the candidate
 * entities, the command sender, name/uuid lookups and the permission level
 * (Java ServerCommandSource).
 */
struct SelectorContext {
    // All entities in scope across dimensions (players included).
    std::vector<SelectorEntity> entities;
    bool hasSender = false;
    SelectorEntity sender;
    int senderDimension = 0;
    int permissionLevel = 4; // integrated-server player = op
    // Java playerManager.getPlayer(name) / world.getEntity(uuid).
    std::function<const SelectorEntity*(const std::string& playerName)>
        findPlayerByName;
    std::function<const SelectorEntity*(const std::string& uuid)>
        findEntityByUuid;
    // advancements= option: Java AdvancementLoader.get(id) +
    // PlayerAdvancementTracker lookups. advancementExists mirrors
    // `advancement != null`; criterionObtained returns nullopt when the
    // advancement or criterion is unknown (Java criterionProgress==null).
    std::function<bool(const std::string& advancementId)> advancementExists;
    std::function<bool(const SelectorEntity& player,
                       const std::string& advancementId)> advancementIsDone;
    std::function<std::optional<bool>(
        const SelectorEntity& player, const std::string& advancementId,
        const std::string& criterion)> advancementCriterionObtained;
};

/**
 * A parsed entity selector plus its resolution logic. Mirrors
 * net.minecraft.command.EntitySelector: the reader fills the fields and
 * build() produces this; getEntities/getPlayers evaluate it against a
 * SelectorContext.
 */
class EntitySelector {
public:
    using Predicate = std::function<bool(const SelectorEntity&,
                                               const SelectorContext&)>;

    // Java EntitySelectorReader sorter constants.
    enum class Sort { Arbitrary, Nearest, Furthest, Random };

    EntitySelector(int limit, bool includesNonPlayers, bool localWorldOnly,
                   Predicate basePredicate, predicate::FloatRange distance,
                   Sort sorter, bool senderOnly,
                   std::optional<std::string> playerName,
                   std::optional<std::string> uuid,
                   std::optional<std::string> typeId, bool usesAt,
                   // Position anchor overrides (Java positionOffset):
                   // when set, x/y/z replace the sender's coordinates.
                   std::optional<double> anchorX,
                   std::optional<double> anchorY,
                   std::optional<double> anchorZ,
                   // Java Box: entity-space AABB offset by the anchor.
                   std::optional<Math::Box> box);

    int getLimit() const { return limit_; }
    bool includesNonPlayers() const { return includesNonPlayers_; }
    bool isSenderOnly() const { return senderOnly_; }
    bool isLocalWorldOnly() const { return localWorldOnly_; }
    bool usesAt() const { return usesAt_; }

    // Java checkSourcePermission: @-selectors require permission level 2.
    // Returns the Java exception key or empty when allowed.
    std::string checkSourcePermission(const SelectorContext& ctx) const;

    // Java getEntities: entities matching the selector (players included
    // only when includesNonPlayers or resolved through the player paths).
    // Pointers reference ctx.entities — valid while ctx outlives the call.
    std::vector<const SelectorEntity*> getEntities(
        const SelectorContext& ctx) const;

    // Java getPlayers: player-only resolution (@p/@a/@r/@s, gamemode=,
    // level= and player-name targets all funnel here).
    std::vector<const SelectorEntity*> getPlayers(
        const SelectorContext& ctx) const;

    // Java getNames: display names joined for command feedback.
    static std::string getNames(
        const std::vector<const SelectorEntity*>& entities);

private:
    Predicate getPositionPredicate(
        const util::math::Vec3d& anchor) const;
    util::math::Vec3d anchorPosition(const SelectorContext& ctx) const;
    std::vector<const SelectorEntity*> applySortAndLimit(
        const util::math::Vec3d& anchor,
        std::vector<const SelectorEntity*> entities) const;

    int limit_;
    bool includesNonPlayers_;
    bool localWorldOnly_;
    Predicate basePredicate_;
    predicate::FloatRange distance_;
    Sort sorter_;
    bool senderOnly_;
    std::optional<std::string> playerName_;
    std::optional<std::string> uuid_;
    std::optional<std::string> typeId_;
    bool usesAt_;
    std::optional<double> anchorX_, anchorY_, anchorZ_;
    std::optional<Math::Box> box_;
};

} // namespace server::command
