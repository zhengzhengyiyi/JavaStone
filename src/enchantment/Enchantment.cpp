#include "enchantment/Enchantment.h"

#include "inventory/ItemRegistry.h"
#include "inventory/ItemStack.h"
#include "inventory/PlayerInventory.h"
#include "item/Item.h"
#include "util/text/TranslationStorage.h"

#include <algorithm>
#include <cmath>

namespace enchantment {

namespace {

// Java Enchantment.Weight.getWeight().
constexpr int kCommon = 10;
constexpr int kUncommon = 5;
constexpr int kRare = 2;
constexpr int kVeryRare = 1;

constexpr std::uint64_t bit(int id) { return 1ull << id; }

// Enchant ids (see enum Id above).
constexpr int P = PROTECTION, FP = FIRE_PROTECTION, FF = FEATHER_FALLING,
                  BP = BLAST_PROTECTION, PP = PROJECTILE_PROTECTION,
                  R = RESPIRATION, AA = AQUA_AFFINITY, T = THORNS,
                  DS = DEPTH_STRIDER, FW = FROST_WALKER, BC = BINDING_CURSE,
                  SH = SHARPNESS, SM = SMITE, BA = BANE_OF_ARTHROPODS,
                  KB = KNOCKBACK, FA = FIRE_ASPECT, L = LOOTING,
                  SW = SWEEPING_EDGE, E = EFFICIENCY, ST = SILK_TOUCH,
                  UB = UNBREAKING, FO = FORTUNE, PO = POWER, PU = PUNCH,
                  FL = FLAME, IN = INFINITY_ENCHANT, LS = LUCK_OF_THE_SEA,
                  LU = LURE, LO = LOYALTY, IM = IMPALING, RI = RIPTIDE,
                  CH = CHANNELING, MU = MULTISHOT, QC = QUICK_CHARGE,
                  PI = PIERCING, ME = MENDING, VC = VANISHING_CURSE;

using TG = Target;

// Java Enchantments.* registration order and per-class parameters.
// minPower(l) = minConst + (l-1)*minStep; maxPower = flatMax50 ? 50 :
// minPower + maxExtra. All values transcribed from the 1.14.4 sources.
Def kDefs[COUNT] = {
    // protection family — ProtectionEnchantment.Type params
    // {basePower, powerPerLevel}: ALL{1,11} FIRE{10,8} FALL{5,6}
    // EXPLOSION{5,8} PROJECTILE{3,6}; max = min + powerPerLevel.
    {"protection",          kCommon,   4, 1, 11, 11, false, false, TG::ARMOR,       0, 0},
    {"fire_protection",     kUncommon, 4, 10, 8,  8,  false, false, TG::ARMOR,       0, 0},
    {"feather_falling",     kUncommon, 4, 5, 6,   6,  false, false, TG::ARMOR_FEET,  0, 0},
    {"blast_protection",    kRare,     4, 5, 8,   8,  false, false, TG::ARMOR,       0, 0},
    {"projectile_protection",kUncommon,4, 3, 6,   6,  false, false, TG::ARMOR,       0, 0},
    {"respiration",         kRare,     3, 10, 10, 30, false, false, TG::ARMOR_HEAD,  0, 0},
    {"aqua_affinity",       kRare,     1, 1, 0,   40, false, false, TG::ARMOR_HEAD,  0, 0},
    {"thorns",              kVeryRare, 3, 10, 20, 50, false, false, TG::ARMOR,       0, 0},
    {"depth_strider",       kRare,     3, 10, 10, 15, false, false, TG::ARMOR_FEET,  0, 0},
    {"frost_walker",        kRare,     2, 10, 10, 15, true,  false, TG::ARMOR_FEET,  0, 0},
    {"binding_curse",       kVeryRare, 1, 25, 0,  25, true,  true,  TG::WEARABLE,    0, 0},
    // DamageEnchantment: typeIndex 0=all 1=undead 2=arthropods; accepts axes.
    {"sharpness",           kCommon,   5, 1, 11, 20, false, false, TG::WEAPON_AXE,  0, 0},
    {"smite",               kUncommon, 5, 5, 8,   20, false, false, TG::WEAPON_AXE,  0, 1},
    {"bane_of_arthropods",  kUncommon, 5, 5, 8,   20, false, false, TG::WEAPON_AXE,  0, 2},
    {"knockback",           kUncommon, 2, 5, 20,  50, false, false, TG::SWORD,       0, 0},
    {"fire_aspect",         kRare,     2, 10, 20, 50, false, false, TG::SWORD,       0, 0},
    {"looting",             kRare,     3, 15, 9,  50, false, false, TG::SWORD,       0, 0},
    {"sweeping_edge",       kRare,     3, 5, 9,   15, false, false, TG::SWORD,       0, 0},
    {"efficiency",          kCommon,   5, 1, 10,  50, false, false, TG::DIGGER,      0, 0},
    {"silk_touch",          kVeryRare, 1, 15, 0,  46, false, false, TG::DIGGER,      0, 0},
    {"unbreaking",          kUncommon, 3, 5, 8,   50, false, false, TG::BREAKABLE,   0, 0},
    {"fortune",             kRare,     3, 15, 9,  50, false, false, TG::DIGGER,      0, 0},
    {"power",               kCommon,   5, 1, 10,  15, false, false, TG::BOW,         0, 0},
    {"punch",               kRare,     2, 12, 20, 25, false, false, TG::BOW,         0, 0},
    {"flame",               kRare,     1, 20, 0,   30, false, false, TG::BOW,         0, 0},
    {"infinity",            kVeryRare, 1, 20, 0,   30, false, false, TG::BOW,         0, 0},
    {"luck_of_the_sea",     kRare,     3, 15, 9,   50, false, false, TG::FISHING_ROD, 0, 0},
    {"lure",                kRare,     3, 15, 9,   50, false, false, TG::FISHING_ROD, 0, 0},
    {"loyalty",             kUncommon, 3, 12, 7,   38, false, false, TG::TRIDENT,     0, 0},
    {"impaling",            kRare,     5, 1, 8,    20, false, false, TG::TRIDENT,     0, 3},
    {"riptide",             kRare,     3, 17, 7,   33, false, false, TG::TRIDENT,     0, 0},
    {"channeling",          kVeryRare, 1, 25, 0,   25, false, false, TG::TRIDENT,     0, 0},
    {"multishot",           kRare,     1, 20, 0,   30, false, false, TG::CROSSBOW,    0, 0},
    {"quick_charge",        kUncommon, 3, 12, 20,  38, false, false, TG::CROSSBOW,    0, 0},
    {"piercing",            kCommon,   4, 1, 10,   49, false, false, TG::CROSSBOW,    0, 0},
    {"mending",             kRare,     1, 25, 25,  50, true,  false, TG::BREAKABLE,   0, 0},
    {"vanishing_curse",     kVeryRare, 1, 25, 0,   25, true,  true,  TG::ANY,         0, 0},
};

// ---- compatibility (Java Enchantment.differs/isDifferent) ---------------
// Conflicts only exist where a differs() override returns false:
//  * protection types conflict pairwise except pairs involving FALL
//    (feather_falling is compatible with every protection type);
//  * the three DamageEnchantment variants conflict pairwise;
//  * every LuckEnchantment (looting/fortune/luck_of_the_sea/lure)
//    conflicts with silk_touch;
//  * depth_strider <-> frost_walker;
//  * mending <-> infinity;
//  * riptide <-> loyalty and riptide <-> channeling;
//  * multishot <-> piercing.
void applyConflicts() {
    auto conflict = [](int a, int b) {
        kDefs[a].conflicts |= bit(b);
        kDefs[b].conflicts |= bit(a);
    };
    const int protGroup[] = {P, FP, BP, PP};
    for (int i = 0; i < 4; ++i)
        for (int j = i + 1; j < 4; ++j) conflict(protGroup[i], protGroup[j]);
    conflict(SH, SM); conflict(SH, BA); conflict(SM, BA);
    for (int luck : {L, FO, LS, LU}) conflict(luck, ST);
    conflict(DS, FW);
    conflict(ME, IN);
    conflict(RI, LO); conflict(RI, CH);
    conflict(MU, PI);
}

bool inits = [] { applyConflicts(); return true; }();

// ---- item classification -------------------------------------------------

std::string shortName(int itemId) {
    if (const auto* def = inventory::ItemRegistry::byId(itemId)) {
        const auto& id = def->identifier;
        return id.substr(id.find(':') + 1);
    }
    return {};
}

bool hasSuffix(const std::string& s, const char* suffix) {
    const std::size_t n = std::char_traits<char>::length(suffix);
    return s.size() >= n && s.compare(s.size() - n, n, suffix) == 0;
}

// Java ArmorItem.getSlotType via our ArmorItem::getArmorSlot (0=head,
// 1=chest, 2=legs, 3=feet — matches inventory::armor order).
int armorSlotOf(int itemId) {
    if (const item::Item* obj = inventory::ItemRegistry::itemForId(itemId))
        return obj->getArmorSlot();
    return -1;
}

bool isSwordName(const std::string& s) {
    return hasSuffix(s, "_sword");
}
bool isAxeName(const std::string& s) { return hasSuffix(s, "_axe"); }
bool isPickaxeName(const std::string& s) { return hasSuffix(s, "_pickaxe"); }
bool isShovelName(const std::string& s) { return hasSuffix(s, "_shovel"); }
bool isHoeName(const std::string& s) { return hasSuffix(s, "_hoe"); }

} // namespace

const Def& def(int id) { return kDefs[id]; }

const Def* defByName(const std::string& name) {
    for (int i = 0; i < COUNT; ++i)
        if (name == kDefs[i].name) return &kDefs[i];
    return nullptr;
}

int idForName(const std::string& name) {
    for (int i = 0; i < COUNT; ++i)
        if (name == kDefs[i].name) return i;
    return -1;
}

std::string displayName(int id, int level) {
    static const char* const roman[] = {"", "I", "II", "III", "IV", "V",
                                        "VI", "VII", "VIII", "IX", "X"};
    // Java Enchantment.getName: TranslatableText("enchantment.minecraft." +
    // name) + " " + TranslatableText("enchantment.level." + level), the
    // level suffix omitted when level == 1 && maxLevel == 1.
    const std::string key = std::string("enchantment.minecraft.") + kDefs[id].name;
    std::string out;
    if (Texts::I18n::hasTranslation(key)) {
        out = Texts::I18n::translate(key);
    } else {
        out = kDefs[id].name;
        for (char& c : out) if (c == '_') c = ' ';
        for (char& c : out) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    }
    if (level != 1 || kDefs[id].maxLevel != 1) {
        const std::string levelKey = "enchantment.level." + std::to_string(level);
        out += ' ';
        out += Texts::I18n::hasTranslation(levelKey)
            ? Texts::I18n::translate(levelKey)
            : ((level >= 1 && level <= 10) ? roman[level]
                                          : std::to_string(level));
    }
    return out;
}

Target targetMaskForItem(int itemId) {
    const std::string s = shortName(itemId);
    if (s.empty()) return TG::NONE;
    Target mask = TG::NONE;
    const int slot = armorSlotOf(itemId);
    if (slot >= 0) {
        mask = mask | TG::ARMOR | TG::WEARABLE;
        switch (slot) {
            case 0: mask = mask | TG::ARMOR_HEAD; break;
            case 1: mask = mask | TG::ARMOR_CHEST; break;
            case 2: mask = mask | TG::ARMOR_LEGS; break;
            case 3: mask = mask | TG::ARMOR_FEET; break;
        }
    }
    if (isSwordName(s)) mask = mask | TG::SWORD | TG::WEAPON_AXE;
    if (isAxeName(s)) mask = mask | TG::WEAPON_AXE | TG::DIGGER;
    if (isPickaxeName(s) || isShovelName(s) || isHoeName(s))
        mask = mask | TG::DIGGER;
    if (s == "shears") mask = mask | TG::SHEARS | TG::DIGGER;
    if (s == "bow") mask = mask | TG::BOW;
    if (s == "trident") mask = mask | TG::TRIDENT;
    if (s == "fishing_rod") mask = mask | TG::FISHING_ROD;
    if (s == "crossbow") mask = mask | TG::CROSSBOW;
    if (s == "elytra") mask = mask | TG::WEARABLE;
    if (s == "book") mask = mask | TG::BOOK;
    if (inventory::itemMaxDamage(itemId) > 0) mask = mask | TG::BREAKABLE;
    return mask;
}

int enchantabilityForItem(int itemId) {
    const std::string s = shortName(itemId);
    if (s.empty()) return 0;
    // ToolMaterials: wood 15, stone 5, iron 14, diamond 10, gold 22.
    static const struct { const char* prefix; int value; } kTool[] = {
        {"wooden", 15}, {"stone", 5}, {"iron", 14},
        {"golden", 22}, {"diamond", 10},
    };
    for (const auto& t : kTool) {
        const std::string p = t.prefix;
        if (s == p + "_sword" || s == p + "_pickaxe" || s == p + "_axe" ||
            s == p + "_shovel" || s == p + "_hoe")
            return t.value;
    }
    // ArmorMaterials: leather 15, chainmail 12, iron 9, gold 25,
    // diamond 10, turtle(shell) 15.
    static const struct { const char* prefix; int value; } kArmor[] = {
        {"leather", 15}, {"chainmail", 12}, {"iron", 9},
        {"golden", 25}, {"diamond", 10}, {"turtle", 15},
    };
    for (const auto& a : kArmor) {
        if (s == std::string(a.prefix) + "_helmet" ||
            s == std::string(a.prefix) + "_chestplate" ||
            s == std::string(a.prefix) + "_leggings" ||
            s == std::string(a.prefix) + "_boots")
            return a.value;
    }
    // RangedWeaponItem (bow), FishingRodItem, TridentItem, BookItem: 1.
    // (Shears has no getEnchantability in the reference; we give it the
    // wood-tier 15 so fortune/efficiency shears work as players expect.)
    if (s == "shears") return 15;
    if (s == "bow" || s == "fishing_rod" || s == "trident" || s == "book")
        return 1;
    return 0;
}

bool isEnchantableStack(const inventory::ItemStack& stack) {
    if (stack.isEmpty()) return false;
    const std::string s = shortName(stack.item);
    if (s == "enchanted_book" || s == "writable_book" || s == "written_book")
        return false;
    if (s == "book") return stack.count == 1; // BookItem.isEnchantable
    if (enchantabilityForItem(stack.item) <= 0) return false;
    // Item.isEnchantable: getMaxCount()==1 && isDamageable(), and the
    // stack must not already carry enchantments (Java hasEnchantments).
    if (stack.getMaxCount() != 1 || inventory::itemMaxDamage(stack.item) <= 0)
        return false;
    return stack.enchantments.empty() && stack.storedEnchantments.empty();
}

bool isAcceptableItem(int enchId, int itemId) {
    const Def& d = kDefs[enchId];
    const std::string s = shortName(itemId);
    const bool book = s == "book";
    // Per-class isAcceptableItem overrides:
    //  EfficiencyEnchantment: shears always acceptable.
    //  DamageEnchantment/UnbreakingEnchantment accept non-sword tools via
    //  their own checks — already covered by WEAPON_AXE/BREAKABLE targets.
    if (enchId == EFFICIENCY && s == "shears") return true;
    // Java: bl2 = stack is BOOK -> every enchant with a non-null type can
    // apply to books (getHighestApplicableEnchantmentsAtPower's `|| bl2`).
    if (book) return d.target != TG::NONE;
    switch (d.target) {
        case TG::ARMOR:
            return armorSlotOf(itemId) >= 0;
        case TG::ARMOR_HEAD: return armorSlotOf(itemId) == 0;
        case TG::ARMOR_CHEST: return armorSlotOf(itemId) == 1;
        case TG::ARMOR_LEGS: return armorSlotOf(itemId) == 2;
        case TG::ARMOR_FEET: return armorSlotOf(itemId) == 3;
        case TG::SWORD: return isSwordName(s);
        case TG::WEAPON_AXE: return isSwordName(s) || isAxeName(s);
        case TG::DIGGER:
            return isPickaxeName(s) || isAxeName(s) || isShovelName(s) ||
                   isHoeName(s);
        case TG::SHEARS: return s == "shears";
        case TG::BREAKABLE:
            return inventory::itemMaxDamage(itemId) > 0;
        case TG::BOW: return s == "bow";
        case TG::TRIDENT: return s == "trident";
        case TG::FISHING_ROD: return s == "fishing_rod";
        case TG::CROSSBOW: return s == "crossbow";
        case TG::WEARABLE:
            return armorSlotOf(itemId) >= 0 || s == "elytra";
        case TG::BOOK: return book;
        case TG::ANY: return enchantabilityForItem(itemId) > 0;
        case TG::NONE: return false;
    }
    return false;
}

bool compatible(int a, int b) {
    if (a == b) return false;
    return (kDefs[a].conflicts & bit(b)) == 0;
}

// ---- stack enchantment access --------------------------------------------

static std::vector<Slot>& slotsFor(inventory::ItemStack& stack) {
    const std::string s = shortName(stack.item);
    return (s == "enchanted_book") ? stack.storedEnchantments
                                   : stack.enchantments;
}
static const std::vector<Slot>& slotsFor(const inventory::ItemStack& stack) {
    const std::string s = shortName(stack.item);
    return (s == "enchanted_book") ? stack.storedEnchantments
                                   : stack.enchantments;
}

int getLevel(const inventory::ItemStack& stack, int enchId) {
    for (const auto& e : slotsFor(stack))
        if (e.id == enchId) return e.level;
    return 0;
}

void addEnchantment(inventory::ItemStack& stack, int enchId, int level) {
    auto& slots = slotsFor(stack);
    for (auto& e : slots) {
        if (e.id == enchId) {
            e.level = std::max(e.level, level);
            return;
        }
    }
    slots.push_back({enchId, level});
}

void addStoredEnchantment(inventory::ItemStack& stack, int enchId, int level) {
    // Java EnchantedBookItem.addEnchantment: StoredEnchantments tag.
    for (auto& e : stack.storedEnchantments) {
        if (e.id == enchId) {
            e.level = std::max(e.level, level);
            return;
        }
    }
    stack.storedEnchantments.push_back({enchId, level});
}

int effectiveLevel(const inventory::ItemStack& stack, int enchId) {
    // Books carry enchants in StoredEnchantments; everything else in
    // Enchantments. effectiveLevel covers both (Java reads StoredEnchantments
    // for books in getEnchantments).
    if (getLevel(stack, enchId) > 0) return getLevel(stack, enchId);
    for (const auto& e : stack.storedEnchantments)
        if (e.id == enchId) return e.level;
    return 0;
}

int equipmentLevel(const inventory::PlayerInventory& inv, int enchId) {
    // Java EnchantmentHelper.getEquipmentLevel: max level over the slots
    // the enchant can occupy. We approximate "equipment" as armor + both
    // hands — close enough since armor enchants only live on armor and
    // tool enchants only on the held stacks.
    int best = 0;
    auto check = [&](const inventory::ItemStack& stack) {
        best = std::max(best, effectiveLevel(stack, enchId));
    };
    for (const auto& stack : inv.armor) check(stack);
    check(inv.getMainHandStack());
    for (const auto& stack : inv.offHand) check(stack);
    return best;
}

std::string encodeEnchants(const inventory::ItemStack& stack) {
    std::string out;
    auto append = [&](const std::vector<Slot>& list, const char* prefix) {
        for (const auto& e : list) {
            if (!out.empty()) out += ',';
            out += prefix;
            out += std::to_string(e.id);
            out += ':';
            out += std::to_string(e.level);
        }
    };
    append(stack.enchantments, "");
    append(stack.storedEnchantments, "s_");
    return out;
}

void decodeEnchants(inventory::ItemStack& stack, const std::string& enc) {
    stack.enchantments.clear();
    stack.storedEnchantments.clear();
    std::size_t pos = 0;
    while (pos <= enc.size()) {
        const std::size_t comma = enc.find(',', pos);
        const std::string part = enc.substr(
            pos, comma == std::string::npos ? std::string::npos : comma - pos);
        pos = comma == std::string::npos ? enc.size() + 1 : comma + 1;
        if (part.empty()) continue;
        const bool stored = part.rfind("s_", 0) == 0;
        const std::string body = stored ? part.substr(2) : part;
        const std::size_t colon = body.find(':');
        if (colon == std::string::npos) continue;
        try {
            const int id = std::stoi(body.substr(0, colon));
            const int level = std::stoi(body.substr(colon + 1));
            if (id >= 0 && id < COUNT && level > 0)
                (stored ? stack.storedEnchantments : stack.enchantments)
                    .push_back({id, level});
        } catch (...) {}
    }
}

// ---- generation (Java EnchantmentHelper) ---------------------------------

int calculatePower(std::mt19937& rng, int slot, int bookshelfPower,
                   const inventory::ItemStack& stack) {
    const int enchability = enchantabilityForItem(stack.item);
    if (enchability <= 0) return 0;
    int power = bookshelfPower > 15 ? 15 : bookshelfPower;
    int j = std::uniform_int_distribution<int>(0, 7)(rng) + 1 +
            (power >> 1) + std::uniform_int_distribution<int>(0, power)(rng);
    if (slot == 0) return std::max(j / 3, 1);
    if (slot == 1) return j * 2 / 3 + 1;
    return std::max(j, power * 2);
}

std::vector<Roll> applicableAtPower(int power, int itemId, bool allowBook,
                                    bool includeTreasure) {
    std::vector<Roll> out;
    const std::string s = shortName(itemId);
    const bool isBook = s == "book";
    for (int i = 0; i < COUNT; ++i) {
        const Def& d = kDefs[i];
        if (d.treasure && !includeTreasure) continue;
        if (!isAcceptableItem(i, itemId) && !(isBook && allowBook &&
                                            d.target != TG::NONE))
            continue;
        for (int lvl = d.maxLevel; lvl >= 1; --lvl) {
            const int minP = d.minConst + (lvl - 1) * d.minStep;
            const int maxP = d.maxExtra < 0 ? 50 : minP + d.maxExtra;
            if (power < minP || power > maxP) continue;
            out.push_back({i, lvl});
            break;
        }
    }
    return out;
}

std::vector<Roll> rollEnchantments(std::mt19937& rng,
                                   const inventory::ItemStack& stack,
                                   int level, bool treasure) {
    std::vector<Roll> result;
    const int enchability = enchantabilityForItem(stack.item);
    if (enchability <= 0) return result;
    
    level += 1 + std::uniform_int_distribution<int>(0, enchability / 4)(rng) +
            std::uniform_int_distribution<int>(0, enchability / 4)(rng);
    const float f = (std::generate_canonical<float, 24>(rng) +
                     std::generate_canonical<float, 24>(rng) - 1.0f) * 0.15f;
    level = static_cast<int>(std::lround(level + level * f));
    if (level < 1) level = 1;

    const std::string s = shortName(stack.item);
    const bool isBook = s == "book";
    auto candidates = applicableAtPower(level, stack.item, isBook, treasure);
    if (candidates.empty()) return result;

    // WeightedPicker.getRandom over InfoEnchantment weights.
    auto pick = [&](std::vector<Roll>& pool) -> Roll {
        int total = 0;
        for (const auto& r : pool) total += kDefs[r.enchId].weight;
        int roll = std::uniform_int_distribution<int>(0, total - 1)(rng);
        for (const auto& r : pool) {
            roll -= kDefs[r.enchId].weight;
            if (roll < 0) return r;
        }
        return pool.back();
    };

    result.push_back(pick(candidates));
    // Compatibility: EnchantmentHelper.remove drops entries that are NOT
    // isDifferent — i.e. same-family duplicates can't stack on one item.
    auto purgeIncompatible = [&](std::vector<Roll>& pool, int chosen) {
        pool.erase(std::remove_if(pool.begin(), pool.end(),
                                  [&](const Roll& r) {
                                      return !compatible(chosen, r.enchId);
                                  }),
                   pool.end());
    };
    purgeIncompatible(candidates, result.back().enchId);
    while (std::uniform_int_distribution<int>(0, 49)(rng) <= level) {
        if (candidates.empty()) break;
        // remove() drops the just-picked entry's same-kind siblings.
        candidates.erase(std::remove_if(candidates.begin(), candidates.end(),
                                        [&](const Roll& r) {
                                            return r.enchId == result.back().enchId;
                                        }),
                         candidates.end());
        if (candidates.empty()) break;
        result.push_back(pick(candidates));
        purgeIncompatible(candidates, result.back().enchId);
        level /= 2;
    }
    return result;
}

Target enchantmentType(int id) {
    // Java Enchantment.type (the EnchantmentTarget passed to each
    // Enchantment subclass) — used by creative tabs' containsEnchantments.
    // Mapped onto our Target bits; Java WEAPON maps to SWORD (both are
    // "melee weapon" categories for tab purposes) and Java ALL maps to
    // NONE so callers can special-case it.
    switch (id) {
        case PROTECTION:
        case FIRE_PROTECTION:
        case BLAST_PROTECTION:
        case PROJECTILE_PROTECTION: return TG::ARMOR;
        case FEATHER_FALLING:
        case DEPTH_STRIDER:
        case FROST_WALKER: return TG::ARMOR_FEET;
        case RESPIRATION:
        case AQUA_AFFINITY: return TG::ARMOR_HEAD;
        case THORNS: return TG::ARMOR_CHEST;
        case BINDING_CURSE: return TG::WEARABLE;
        case SHARPNESS: case SMITE: case BANE_OF_ARTHROPODS:
        case KNOCKBACK: case FIRE_ASPECT: case LOOTING:
        case SWEEPING_EDGE: return TG::SWORD;
        case EFFICIENCY: case SILK_TOUCH: case FORTUNE: return TG::DIGGER;
        case UNBREAKING: case MENDING: return TG::BREAKABLE;
        case POWER: case PUNCH: case FLAME:
        case INFINITY_ENCHANT: return TG::BOW;
        case LUCK_OF_THE_SEA: case LURE: return TG::FISHING_ROD;
        case LOYALTY: case IMPALING: case RIPTIDE:
        case CHANNELING: return TG::TRIDENT;
        case MULTISHOT: case QUICK_CHARGE: case PIERCING:
            return TG::CROSSBOW;
        case VANISHING_CURSE: return TG::NONE; // Java EnchantmentTarget.ALL
        default: return TG::NONE;
    }
}

// ---- combat helpers ------------------------------------------------------

MobGroup mobGroupForId(const std::string& mobId) {
    // Java EntityGroup tags: UNDEAD, ARTHROPOD, AQUATIC, DEFAULT.
    static const char* const kUndead[] = {
        "zombie", "skeleton", "wither", "phantom", "drowned", "husk",
        "stray", "bogged", "zombie_villager", "pillager", "vindicator",
        "evoker", "ravager", "ghast"};
    static const char* const kArthro[] = {
        "spider", "cave_spider", "bee", "silverfish", "endermite"};
    static const char* const kAquatic[] = {
        "drowned", "guardian", "elder_guardian", "cod", "salmon",
        "pufferfish", "tropical_fish", "squid", "glow_squid"};
    auto hasTag = [&](const char* const* tags, int n) {
        for (int i = 0; i < n; ++i)
            if (mobId.find(tags[i]) != std::string::npos) return true;
        return false;
    };
    if (hasTag(kArthro, 5)) return MobGroup::kArthropod;
    if (hasTag(kAquatic, 9)) return MobGroup::kAquatic;
    if (hasTag(kUndead, 14)) return MobGroup::kUndead;
    return MobGroup::kDefault;
}

float attackDamageBonus(const inventory::ItemStack& stack, MobGroup group) {
    // Java EnchantmentHelper.getAttackDamage(stack, group):
    // sharpness 1+(lvl-1)*0.5 always, smite lvl*2.5 vs undead,
    // bane lvl*2.5 vs arthropods, impaling lvl*2.5 vs aquatic.
    float bonus = 0.0f;
    const int sharp = effectiveLevel(stack, SHARPNESS);
    if (sharp > 0) bonus += 1.0f + std::max(0, sharp - 1) * 0.5f;
    if (group == MobGroup::kUndead)
        bonus += effectiveLevel(stack, SMITE) * 2.5f;
    else if (group == MobGroup::kArthropod)
        bonus += effectiveLevel(stack, BANE_OF_ARTHROPODS) * 2.5f;
    else if (group == MobGroup::kAquatic)
        bonus += effectiveLevel(stack, IMPALING) * 2.5f;
    return bonus;
}

int combatEnchantLevel(const inventory::ItemStack& stack, int enchId) {
    return effectiveLevel(stack, enchId);
}

} // namespace enchantment
