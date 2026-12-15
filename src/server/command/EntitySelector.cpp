#include "server/command/EntitySelector.h"

#include <algorithm>
#include <random>
#include <sstream>

namespace server::command {

EntitySelector::EntitySelector(
    int limit, bool includesNonPlayers, bool localWorldOnly,
    Predicate basePredicate, predicate::FloatRange distance, Sort sorter,
    bool senderOnly, std::optional<std::string> playerName,
    std::optional<std::string> uuid, std::optional<std::string> typeId,
    bool usesAt, std::optional<double> anchorX,
    std::optional<double> anchorY, std::optional<double> anchorZ,
    std::optional<Math::Box> box)
    : limit_(limit), includesNonPlayers_(includesNonPlayers),
      localWorldOnly_(localWorldOnly),
      basePredicate_(std::move(basePredicate)), distance_(distance),
      sorter_(sorter), senderOnly_(senderOnly),
      playerName_(std::move(playerName)), uuid_(std::move(uuid)),
      typeId_(std::move(typeId)), usesAt_(usesAt),
      anchorX_(anchorX), anchorY_(anchorY), anchorZ_(anchorZ),
      box_(std::move(box)) {}

std::string EntitySelector::checkSourcePermission(
    const SelectorContext& ctx) const {
    // Java: usesAt && !hasPermissionLevel(2) -> NOT_ALLOWED.
    if (usesAt_ && ctx.permissionLevel < 2) {
        return "argument.entity.selector.not_allowed";
    }
    return {};
}

util::math::Vec3d EntitySelector::anchorPosition(
    const SelectorContext& ctx) const {
    // Java positionOffset: x/y/z options replace the source position
    // component-wise; unset components keep the sender's.
    const util::math::Vec3d base = ctx.hasSender
        ? util::math::Vec3d(ctx.sender.x, ctx.sender.y, ctx.sender.z)
        : util::math::Vec3d();
    return util::math::Vec3d(
        anchorX_.value_or(base.x), anchorY_.value_or(base.y),
        anchorZ_.value_or(base.z));
}

EntitySelector::Predicate EntitySelector::getPositionPredicate(
    const util::math::Vec3d& anchor) const {
    Predicate predicate = basePredicate_;
    if (box_.has_value()) {
        const Math::Box box = box_->offset(
            Math::Vec3d(anchor.x, anchor.y, anchor.z));
        predicate = [predicate, box](const SelectorEntity& entity,
                                      const SelectorContext& ctx) {
            if (!predicate(entity, ctx)) return false;
            // Java entity.getBoundingBox(): width/height around the pos.
            const double hw = entity.width / 2.0;
            return box.intersects(
                entity.x - hw, entity.y, entity.z - hw,
                entity.x + hw, entity.y + entity.height,
                entity.z + hw);
        };
    }
    if (!distance_.isDummy()) {
        predicate = [this, anchor, predicate](const SelectorEntity& entity,
                                              const SelectorContext& ctx) {
            if (!predicate(entity, ctx)) return false;
            const double dx = entity.x - anchor.x;
            const double dy = entity.y - anchor.y;
            const double dz = entity.z - anchor.z;
            return distance_.testSqrt(dx * dx + dy * dy + dz * dz);
        };
    }
    return predicate;
}

std::vector<const SelectorEntity*> EntitySelector::applySortAndLimit(
    const util::math::Vec3d& anchor,
    std::vector<const SelectorEntity*> entities) const {
    // Java getEntities(vec3d, list): sort only when size > 1, then cap.
    if (entities.size() > 1) {
        const auto distTo = [&anchor](const SelectorEntity* e) {
            const double dx = e->x - anchor.x;
            const double dy = e->y - anchor.y;
            const double dz = e->z - anchor.z;
            return dx * dx + dy * dy + dz * dz;
        };
        switch (sorter_) {
        case Sort::Nearest:
            std::sort(entities.begin(), entities.end(),
                      [&](const SelectorEntity* a, const SelectorEntity* b) {
                          return distTo(a) < distTo(b);
                      });
            break;
        case Sort::Furthest:
            std::sort(entities.begin(), entities.end(),
                      [&](const SelectorEntity* a, const SelectorEntity* b) {
                          return distTo(a) > distTo(b);
                      });
            break;
        case Sort::Random: {
            static thread_local std::mt19937 rng{
                static_cast<std::uint32_t>(
                    std::random_device{}())};
            std::shuffle(entities.begin(), entities.end(), rng);
            break;
        }
        case Sort::Arbitrary:
        default:
            break;
        }
    }
    const std::size_t keep =
        static_cast<std::size_t>(std::min(limit_,
                                          static_cast<int>(entities.size())));
    entities.resize(keep);
    return entities;
}

std::vector<const SelectorEntity*> EntitySelector::getEntities(
    const SelectorContext& ctx) const {
    if (!includesNonPlayers_) {
        return getPlayers(ctx);
    }
    if (playerName_.has_value()) {
        if (ctx.findPlayerByName) {
            if (const SelectorEntity* p =
                    ctx.findPlayerByName(*playerName_)) {
                return {p};
            }
        }
        return {};
    }
    if (uuid_.has_value()) {
        if (ctx.findEntityByUuid) {
            if (const SelectorEntity* e = ctx.findEntityByUuid(*uuid_)) {
                return {e};
            }
        }
        return {};
    }
    const util::math::Vec3d anchor = anchorPosition(ctx);
    const Predicate predicate = getPositionPredicate(anchor);
    if (senderOnly_) {
        if (ctx.hasSender && predicate(ctx.sender, ctx)) {
            // Java wraps the sender in the same limit/sort path; with
            // senderOnly the list has at most one entry anyway.
            return applySortAndLimit(anchor, {&ctx.sender});
        }
        return {};
    }
    std::vector<const SelectorEntity*> matches;
    const int targetDim = ctx.senderDimension;
    for (const SelectorEntity& entity : ctx.entities) {
        // Java localWorldOnly scopes to the sender's world; without it all
        // worlds are scanned (our ctx carries every dimension).
        if (localWorldOnly_ && entity.dimension != targetDim) continue;
        if (!predicate(entity, ctx)) continue;
        matches.push_back(&entity);
    }
    return applySortAndLimit(anchor, std::move(matches));
}

std::vector<const SelectorEntity*> EntitySelector::getPlayers(
    const SelectorContext& ctx) const {
    if (playerName_.has_value()) {
        if (ctx.findPlayerByName) {
            if (const SelectorEntity* p =
                    ctx.findPlayerByName(*playerName_)) {
                return {p};
            }
        }
        return {};
    }
    if (uuid_.has_value()) {
        if (ctx.findEntityByUuid) {
            if (const SelectorEntity* e = ctx.findEntityByUuid(*uuid_)) {
                if (e->isPlayer) return {e};
            }
        }
        return {};
    }
    const util::math::Vec3d anchor = anchorPosition(ctx);
    const Predicate predicate = getPositionPredicate(anchor);
    if (senderOnly_) {
        if (ctx.hasSender && ctx.sender.isPlayer && predicate(ctx.sender, ctx)) {
            return applySortAndLimit(anchor, {&ctx.sender});
        }
        return {};
    }
    std::vector<const SelectorEntity*> matches;
    const int targetDim = ctx.senderDimension;
    for (const SelectorEntity& entity : ctx.entities) {
        if (!entity.isPlayer) continue;
        if (localWorldOnly_ && entity.dimension != targetDim) continue;
        if (!predicate(entity, ctx)) continue;
        matches.push_back(&entity);
    }
    return applySortAndLimit(anchor, std::move(matches));
}

std::string EntitySelector::getNames(
    const std::vector<const SelectorEntity*>& entities) {
    std::string out;
    for (std::size_t i = 0; i < entities.size(); ++i) {
        if (i) out += ", ";
        out += entities[i]->name;
    }
    return out;
}

} // namespace server::command
