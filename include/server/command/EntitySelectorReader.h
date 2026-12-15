#pragma once

#include "predicate/NumberRange.h"
#include "server/command/EntitySelector.h"
#include "server/command/FloatRangeArgument.h"
#include "server/command/StringReader.h"

#include <cstdint>
#include <functional>
#include <optional>
#include <string>

namespace server::command {

/**
 * Parser for entity selector syntax (@p/@a/@r/@s/@e[...] and plain
 * player-name/UUID targets). Mirrors
 * net.minecraft.command.EntitySelectorReader: read() parses, the option
 * handlers in EntitySelectorOptions mutate this state, and build()
 * produces the resolved EntitySelector.
 */
class EntitySelectorReader {
public:
    // Java EntitySelectorReader sorter lambdas.
    static void sortArbitrary(const util::math::Vec3d&,
                              std::vector<const SelectorEntity*>&);
    static void sortNearest(const util::math::Vec3d&,
                            std::vector<const SelectorEntity*>&);
    static void sortFurthest(const util::math::Vec3d&,
                             std::vector<const SelectorEntity*>&);
    static void sortRandom(const util::math::Vec3d&,
                           std::vector<const SelectorEntity*>&);

    EntitySelectorReader(StringReader& reader) : reader_(reader) {}
    EntitySelectorReader(StringReader& reader, bool atAllowed)
        : reader_(reader), atAllowed_(atAllowed) {}

    // Java read(): parse the selector and return the built EntitySelector.
    // Throws CommandSyntaxException on malformed input.
    EntitySelector read();

    StringReader& getReader() { return reader_; }

    // Java readNegationCharacter / readTagCharacter.
    bool readNegationCharacter();
    bool readTagCharacter();

    void setPredicate(EntitySelector::Predicate predicate);
    void setLocalWorldOnly() { localWorldOnly_ = true; }

    predicate::FloatRange getDistance() const { return distance_; }
    void setDistance(predicate::FloatRange distance) { distance_ = distance; }

    predicate::IntRange getLevelRange() const { return levelRange_; }
    void setLevelRange(predicate::IntRange range) { levelRange_ = range; }

    const FloatRangeArgument& getPitchRange() const { return pitchRange_; }
    void setPitchRange(FloatRangeArgument range) {
        pitchRange_ = range;
        pitchRangeSet_ = true; // Java: != FloatRangeArgument.ANY (identity)
    }
    const FloatRangeArgument& getYawRange() const { return yawRange_; }
    void setYawRange(FloatRangeArgument range) {
        yawRange_ = range;
        yawRangeSet_ = true;
    }
    bool hasPitchRange() const { return pitchRangeSet_; }
    bool hasYawRange() const { return yawRangeSet_; }

    std::optional<double> getX() const { return x_; }
    std::optional<double> getY() const { return y_; }
    std::optional<double> getZ() const { return z_; }
    std::optional<double> getDx() const { return dx_; }
    std::optional<double> getDy() const { return dy_; }
    std::optional<double> getDz() const { return dz_; }
    void setX(double v) { x_ = v; }
    void setY(double v) { y_ = v; }
    void setZ(double v) { z_ = v; }
    void setDx(double v) { dx_ = v; }
    void setDy(double v) { dy_ = v; }
    void setDz(double v) { dz_ = v; }

    void setLimit(int limit) { limit_ = limit; }
    void setIncludesNonPlayers(bool v) { includesNonPlayers_ = v; }
    void setSorter(EntitySelector::Sort sorter) { sorter_ = sorter; }

    void setEntityType(const std::string& typeId) { entityType_ = typeId; }
    void setExcludesEntityType() { excludesEntityType_ = true; }
    bool selectsEntityType() const { return entityType_.has_value(); }
    bool excludesEntityType() const { return excludesEntityType_; }

    bool isSenderOnly() const { return senderOnly_; }

    // Applicability flags read by EntitySelectorOptions conditions.
    bool selectsName() const { return selectsName_; }
    void setSelectsName(bool v) { selectsName_ = v; }
    bool excludesName() const { return excludesName_; }
    void setExcludesName(bool v) { excludesName_ = v; }
    bool hasLimit() const { return hasLimit_; }
    void setHasLimit(bool v) { hasLimit_ = v; }
    bool hasSorter() const { return hasSorter_; }
    void setHasSorter(bool v) { hasSorter_ = v; }
    bool selectsGameMode() const { return selectsGameMode_; }
    void setSelectsGameMode(bool v) { selectsGameMode_ = v; }
    bool excludesGameMode() const { return excludesGameMode_; }
    void setExcludesGameMode(bool v) { excludesGameMode_ = v; }
    bool selectsTeam() const { return selectsTeam_; }
    void setSelectsTeam(bool v) { selectsTeam_ = v; }
    void setExcludesTeam(bool v) { excludesTeam_ = v; }
    bool selectsScores() const { return selectsScores_; }
    void setSelectsScores(bool v) { selectsScores_ = v; }
    bool selectsAdvancements() const { return selectsAdvancements_; }
    void setSelectsAdvancements(bool v) { selectsAdvancements_ = v; }

private:
    void readAtVariable();
    void readRegular();
    void readArguments();
    void buildPredicate();
    EntitySelector build() const;

    StringReader& reader_;
    bool atAllowed_ = true;

    int limit_ = 1;
    bool includesNonPlayers_ = false;
    bool localWorldOnly_ = false;
    predicate::FloatRange distance_ = predicate::FloatRange::any();
    predicate::IntRange levelRange_ = predicate::IntRange::any();
    std::optional<double> x_, y_, z_;
    std::optional<double> dx_, dy_, dz_;
    FloatRangeArgument pitchRange_ = FloatRangeArgument::any();
    FloatRangeArgument yawRange_ = FloatRangeArgument::any();
    bool pitchRangeSet_ = false;
    bool yawRangeSet_ = false;
    EntitySelector::Predicate predicate_ =
        [](const SelectorEntity&, const SelectorContext&) { return true; };
    EntitySelector::Sort sorter_ = EntitySelector::Sort::Arbitrary;
    bool senderOnly_ = false;
    std::optional<std::string> playerName_;
    std::optional<std::string> uuid_;
    bool usesAt_ = false;

    bool selectsName_ = false;
    bool excludesName_ = false;
    bool hasLimit_ = false;
    bool hasSorter_ = false;
    bool selectsGameMode_ = false;
    bool excludesGameMode_ = false;
    bool selectsTeam_ = false;
    bool excludesTeam_ = false;
    std::optional<std::string> entityType_;
    bool excludesEntityType_ = false;
    bool selectsScores_ = false;
    bool selectsAdvancements_ = false;
};

} // namespace server::command
