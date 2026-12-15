#pragma once

#include "stat/Stats.h"

#include <string>

namespace stat {

class StatType;

/**
 * One statistic entry: a value inside a StatType registry plus the formatter
 * used to display it. Mirrors net.minecraft.stat.Stat.
 *
 * Java keys StatHandler's map by the Stat object itself (equals/hashCode on
 * the stat name). We keep the handler's flat "typeId:valueId" string key as
 * the canonical identity; Stat::name() still produces Java's display name
 * ("minecraft.mined:minecraft.stone") for parity.
 */
class Stat {
public:
    Stat(StatType* type, std::string valueId, Format formatter);

    StatType* type() const { return type_; }
    const std::string& valueId() const { return valueId_; }
    Format formatter() const { return formatter_; }

    // Java Stat.getName: "<statTypeId>.<valueId>" joined by ':', with every
    // ':' inside each identifier replaced by '.'.
    std::string name() const;

    // Canonical StatHandler key: "<typeId>:<valueId>" (e.g. "mined:minecraft:stone").
    std::string key() const;

    // Java Stat.format(int) -> StatFormatter.format.
    std::string format(int value) const;

    bool operator==(const Stat& other) const { return key() == other.key(); }
    bool operator!=(const Stat& other) const { return !(*this == other); }

private:
    StatType* type_;
    std::string valueId_;
    Format formatter_;
};

} // namespace stat
