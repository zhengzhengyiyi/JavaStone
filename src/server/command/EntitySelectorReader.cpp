#include "server/command/EntitySelectorReader.h"

#include "server/command/CommandSyntaxException.h"
#include "server/command/EntitySelectorOptions.h"

#include <algorithm>
#include <cctype>
#include <climits>
#include <random>

namespace server::command {

// ---- Java EntitySelectorReader sorter constants ----

void EntitySelectorReader::sortArbitrary(
    const util::math::Vec3d&, std::vector<const SelectorEntity*>&) {}

void EntitySelectorReader::sortNearest(
    const util::math::Vec3d& anchor,
    std::vector<const SelectorEntity*>& entities) {
    // Java NEAREST: Doubles.compare(squaredDistanceTo) ascending.
    const auto sqDist = [&anchor](const SelectorEntity* e) {
        const double dx = e->x - anchor.x;
        const double dy = e->y - anchor.y;
        const double dz = e->z - anchor.z;
        return dx * dx + dy * dy + dz * dz;
    };
    std::sort(entities.begin(), entities.end(),
              [&](const SelectorEntity* a, const SelectorEntity* b) {
                  return sqDist(a) < sqDist(b);
              });
}

void EntitySelectorReader::sortFurthest(
    const util::math::Vec3d& anchor,
    std::vector<const SelectorEntity*>& entities) {
    sortNearest(anchor, entities);
    std::reverse(entities.begin(), entities.end());
}

void EntitySelectorReader::sortRandom(
    const util::math::Vec3d&,
    std::vector<const SelectorEntity*>& entities) {
    static thread_local std::mt19937 rng{
        static_cast<std::uint32_t>(std::random_device{}())};
    std::shuffle(entities.begin(), entities.end(), rng);
}

namespace {

// Java UUID.fromString accepts only the canonical 8-4-4-4-12 hex form.
bool isUuidFormat(const std::string& s) {
    if (s.size() != 36) return false;
    for (std::size_t i = 0; i < s.size(); ++i) {
        const char c = s[i];
        const bool hex = (c >= '0' && c <= '9') ||
                         (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F');
        switch (i) {
        case 8: case 13: case 18: case 23:
            if (c != '-') return false;
            break;
        default:
            if (!hex) return false;
        }
    }
    return true;
}

double wrapDegrees(double degrees) {
    return degrees - 360.0 * std::floor(degrees / 360.0);
}

} // namespace

EntitySelector EntitySelectorReader::read() {
    if (reader_.canRead() && reader_.peek() == '@') {
        if (!atAllowed_) {
            throw CommandSyntaxException(
                "argument.entity.selector.not_allowed", reader_.getRemaining());
        }
        reader_.skip();
        readAtVariable();
    } else {
        readRegular();
    }
    buildPredicate();
    return build();
}

void EntitySelectorReader::readAtVariable() {
    usesAt_ = true;
    if (!reader_.canRead()) {
        throw CommandSyntaxException("argument.entity.selector.missing",
                                     reader_.getRemaining());
    }
    const int i = reader_.getCursor();
    const char c = reader_.read();
    if (c == 'p') {
        limit_ = 1;
        includesNonPlayers_ = false;
        sorter_ = EntitySelector::Sort::Nearest;
        setEntityType("minecraft:player");
    } else if (c == 'a') {
        limit_ = INT_MAX;
        includesNonPlayers_ = false;
        sorter_ = EntitySelector::Sort::Arbitrary;
        setEntityType("minecraft:player");
    } else if (c == 'r') {
        limit_ = 1;
        includesNonPlayers_ = false;
        sorter_ = EntitySelector::Sort::Random;
        setEntityType("minecraft:player");
    } else if (c == 's') {
        limit_ = 1;
        includesNonPlayers_ = true;
        senderOnly_ = true;
    } else if (c == 'e') {
        limit_ = INT_MAX;
        includesNonPlayers_ = true;
        sorter_ = EntitySelector::Sort::Arbitrary;
        predicate_ = [](const SelectorEntity& e, const SelectorContext&) {
            return e.alive; // Java Entity::isAlive
        };
    } else {
        reader_.setCursor(i);
        throw CommandSyntaxException("argument.entity.selector.unknown",
                                     reader_.getRemaining(),
                                     std::string("@") + c);
    }
    if (reader_.canRead() && reader_.peek() == '[') {
        reader_.skip();
        readArguments();
    }
}

void EntitySelectorReader::readRegular() {
    const int i = reader_.getCursor();
    const std::string string = reader_.readString();
    if (isUuidFormat(string)) {
        uuid_ = string;
        includesNonPlayers_ = true;
    } else {
        if (string.empty() || string.size() > 16) {
            reader_.setCursor(i);
            throw CommandSyntaxException("argument.entity.invalid",
                                         reader_.getRemaining());
        }
        includesNonPlayers_ = false;
        playerName_ = string;
    }
    limit_ = 1;
}

void EntitySelectorReader::readArguments() {
    reader_.skipWhitespace();
    while (reader_.canRead() && reader_.peek() != ']') {
        reader_.skipWhitespace();
        const int i = reader_.getCursor();
        const std::string option = reader_.readString();
        EntitySelectorOptions::SelectorHandler handler =
            EntitySelectorOptions::getHandler(*this, option, i);
        reader_.skipWhitespace();
        if (!reader_.canRead() || reader_.peek() != '=') {
            reader_.setCursor(i);
            throw CommandSyntaxException(
                "argument.entity.options.valueless", reader_.getRemaining(),
                option);
        }
        reader_.skip();
        reader_.skipWhitespace();
        handler(*this);
        reader_.skipWhitespace();
        if (!reader_.canRead()) continue;
        if (reader_.peek() == ',') {
            reader_.skip();
            continue;
        }
        if (reader_.peek() == ']') break;
        throw CommandSyntaxException("argument.entity.options.unterminated",
                                     reader_.getRemaining());
    }
    if (!reader_.canRead()) {
        throw CommandSyntaxException("argument.entity.options.unterminated",
                                     reader_.getRemaining());
    }
    reader_.skip(); // consume ']'
}

bool EntitySelectorReader::readNegationCharacter() {
    reader_.skipWhitespace();
    if (reader_.canRead() && reader_.peek() == '!') {
        reader_.skip();
        reader_.skipWhitespace();
        return true;
    }
    return false;
}

bool EntitySelectorReader::readTagCharacter() {
    reader_.skipWhitespace();
    if (reader_.canRead() && reader_.peek() == '#') {
        reader_.skip();
        reader_.skipWhitespace();
        return true;
    }
    return false;
}

void EntitySelectorReader::setPredicate(EntitySelector::Predicate predicate) {
    const EntitySelector::Predicate previous = predicate_;
    predicate_ = [previous, predicate](const SelectorEntity& e,
                                       const SelectorContext& ctx) {
        return previous(e, ctx) && predicate(e, ctx);
    };
}

// ---- Java build() ----

namespace {

Math::Box createBox(double x, double y, double z) {
    const bool bl = x < 0.0, bl2 = y < 0.0, bl3 = z < 0.0;
    const double d = bl ? x : 0.0;
    const double e = bl2 ? y : 0.0;
    const double f = bl3 ? z : 0.0;
    const double g = (bl ? 0.0 : x) + 1.0;
    const double h = (bl2 ? 0.0 : y) + 1.0;
    const double i = (bl3 ? 0.0 : z) + 1.0;
    return Math::Box(d, e, f, g, h, i);
}

} // namespace

EntitySelector EntitySelectorReader::build() const {
    std::optional<Math::Box> box;
    if (dx_.has_value() || dy_.has_value() || dz_.has_value()) {
        box.emplace(createBox(dx_.value_or(0.0), dy_.value_or(0.0),
                              dz_.value_or(0.0)));
    } else if (distance_.getMax().has_value()) {
        const float f = *distance_.getMax();
        box.emplace(-f, -f, -f, f + 1.0f, f + 1.0f, f + 1.0f);
    }
    return EntitySelector(
        limit_, includesNonPlayers_, localWorldOnly_, predicate_, distance_,
        sorter_, senderOnly_, playerName_, uuid_, entityType_, usesAt_,
        x_, y_, z_, box);
}

void EntitySelectorReader::buildPredicate() {
    // Java: pitchRange != ANY -> rotation predicate on entity.pitch;
    // yawRange != ANY -> entity.yaw; non-dummy levelRange -> players only.
    if (pitchRangeSet_) {
        const double min = wrapDegrees(
            pitchRange_.getMin().value_or(0.0f));
        const double max = wrapDegrees(
            pitchRange_.getMax().value_or(359.0f));
        const auto previous = predicate_;
        predicate_ = [previous, min, max](const SelectorEntity& e,
                                          const SelectorContext& ctx) {
            if (!previous(e, ctx)) return false;
            const double f = wrapDegrees(e.pitch);
            return min > max ? (f >= min || f <= max)
                             : (f >= min && f <= max);
        };
    }
    if (yawRangeSet_) {
        const double min = wrapDegrees(yawRange_.getMin().value_or(0.0f));
        const double max = wrapDegrees(yawRange_.getMax().value_or(359.0f));
        const auto previous = predicate_;
        predicate_ = [previous, min, max](const SelectorEntity& e,
                                          const SelectorContext& ctx) {
            if (!previous(e, ctx)) return false;
            const double f = wrapDegrees(e.yaw);
            return min > max ? (f >= min || f <= max)
                             : (f >= min && f <= max);
        };
    }
    if (!levelRange_.isDummy()) {
        const predicate::IntRange range = levelRange_;
        const auto previous = predicate_;
        predicate_ = [previous, range](const SelectorEntity& e,
                                       const SelectorContext& ctx) {
            if (!previous(e, ctx)) return false;
            if (!e.isPlayer) return false; // Java instanceof ServerPlayerEntity
            return range.test(e.experienceLevel);
        };
    }
}

} // namespace server::command
