#include "stat/Stat.h"

#include "stat/StatType.h"

namespace stat {

Stat::Stat(StatType* type, std::string valueId, Format formatter)
    : type_(type), valueId_(std::move(valueId)), formatter_(formatter) {}

namespace {

// Java Stat.getName(Identifier): id.toString().replace(':', '.').
std::string dotted(const std::string& id) {
    std::string out = id;
    for (char& c : out) {
        if (c == ':') c = '.';
    }
    return out;
}

} // namespace

std::string Stat::name() const {
    // Java: getName(STAT_TYPE id of type) + ":" + getName(registry id of value).
    // Stat type ids are registered under the "minecraft" namespace.
    return "minecraft." + dotted(type_->id()) + ":" + dotted(valueId_);
}

std::string Stat::key() const {
    return type_->id() + ":" + valueId_;
}

std::string Stat::format(int value) const {
    return formatValue(formatter_, value);
}

} // namespace stat
