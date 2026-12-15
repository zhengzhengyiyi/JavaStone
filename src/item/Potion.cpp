#include "item/Potion.h"

namespace item {

namespace {

std::unordered_map<std::string, Potion>& registry() {
    static std::unordered_map<std::string, Potion> map;
    return map;
}

} // namespace

bool Potion::hasInstantEffect() const {
    for (const auto& e : effects_) {
        if (effect::isInstant(e.id)) return true;
    }
    return false;
}

const Potion* Potion::byName(const std::string& id) {
    const auto it = registry().find(id);
    return it == registry().end() ? nullptr : &it->second;
}

const Potion* Potion::empty() { return byName("minecraft:empty"); }

void Potion::registerPotion(const std::string& name,
                            std::vector<PotionEffectGrant> effects,
                            const std::string& baseName) {
    registry().emplace(name, Potion(name, baseName, std::move(effects)));
}

} // namespace item
