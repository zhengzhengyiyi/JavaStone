#pragma once

#include <cstdint>
#include <random>
#include <string>
#include <vector>

namespace inventory { class ItemStack; class PlayerInventory; }

namespace enchantment {

// One (enchantment, level) pair stored on an ItemStack — Java's
// {id, lvl} compound inside the "Enchantments"/"StoredEnchantments" tags.
struct Slot {
    int id = 0;
    int level = 0;
    bool operator==(const Slot& other) const {
        return id == other.id && level == other.level;
    }
};

// Enchantment ids follow Java's Registries.ENCHANTMENT order (1.14.4).
enum Id {
    PROTECTION = 0,
    FIRE_PROTECTION,
    FEATHER_FALLING,
    BLAST_PROTECTION,
    PROJECTILE_PROTECTION,
    RESPIRATION,
    AQUA_AFFINITY,
    THORNS,
    DEPTH_STRIDER,
    FROST_WALKER,
    BINDING_CURSE,
    SHARPNESS,
    SMITE,
    BANE_OF_ARTHROPODS,
    KNOCKBACK,
    FIRE_ASPECT,
    LOOTING,
    SWEEPING_EDGE,
    EFFICIENCY,
    SILK_TOUCH,
    UNBREAKING,
    FORTUNE,
    POWER,
    PUNCH,
    FLAME,
    INFINITY_ENCHANT,
    LUCK_OF_THE_SEA,
    LURE,
    LOYALTY,
    IMPALING,
    RIPTIDE,
    CHANNELING,
    MULTISHOT,
    QUICK_CHARGE,
    PIERCING,
    MENDING,
    VANISHING_CURSE,
    COUNT
};

// Acceptable-item categories, mirroring Java's EnchantmentTarget plus the
// per-class isAcceptableItem overrides (axes on damage enchants, shears on
// efficiency, any armor on thorns/unbreaking).
enum class Target : std::uint32_t {
    NONE         = 0,
    ARMOR        = 1u << 0,   // any armor piece
    ARMOR_HEAD   = 1u << 1,
    ARMOR_CHEST  = 1u << 2,
    ARMOR_LEGS   = 1u << 3,
    ARMOR_FEET   = 1u << 4,
    SWORD        = 1u << 5,   // sword only (Java WEAPON)
    WEAPON_AXE   = 1u << 6,   // sword or axe (DamageEnchantment)
    DIGGER       = 1u << 7,   // pickaxe/axe/shovel/hoe (MiningToolItem)
    SHEARS       = 1u << 8,   // efficiency override
    BREAKABLE    = 1u << 9,   // any damageable item
    BOW          = 1u << 10,
    TRIDENT      = 1u << 11,
    FISHING_ROD  = 1u << 12,
    CROSSBOW     = 1u << 13,
    WEARABLE     = 1u << 14,  // armor + elytra + skull/pumpkin blocks
    BOOK         = 1u << 15,  // plain book always qualifies (bl2 path)
    ANY          = 0xFFFFFFFFu
};

inline Target operator|(Target a, Target b) {
    return static_cast<Target>(static_cast<std::uint32_t>(a) |
                               static_cast<std::uint32_t>(b));
}
inline bool hasTarget(Target set, Target bit) {
    return (static_cast<std::uint32_t>(set) &
            static_cast<std::uint32_t>(bit)) != 0;
}

struct Def {
    const char* name;        // registry name, e.g. "sharpness"
    int weight;              // Enchantment.Weight.getWeight(): 10/5/2/1
    int maxLevel;
    int minConst;            // getMinimumPower(l) = minConst + (l-1)*minStep
    int minStep;
    int maxExtra;            // getMaximumPower = minPower + maxExtra
                             // (-1 = Java's flat 50)
    bool treasure;
    bool cursed;
    Target target;
    std::uint64_t conflicts; // bit i set = cannot coexist with enchant i
    int damageKind;          // 0 none, 1 bonus vs undead, 2 vs arthropods,
                             // 3 vs aquatic (impaling)
};

const Def& def(int id);
const Def* defByName(const std::string& name);
// Registry id for a name ("silk_touch" -> id), -1 when unknown.
int idForName(const std::string& name);
std::string displayName(int id, int level); // "Sharpness V" style

// Item classification (Java Item/ArmorItem/ToolItem/SwordItem checks by
// registry identifier — our Item classes don't carry Java's type info).
Target targetMaskForItem(int itemId);
// Java Item.getEnchantability: 0 = cannot be enchanted at all.
int enchantabilityForItem(int itemId);
// Java ItemStack.isEnchantable(): unstackable damageable (or a lone book)
// with no existing enchantments.
bool isEnchantableStack(const inventory::ItemStack& stack);
// Java Enchantment.type.isAcceptableItem + per-class overrides.
bool isAcceptableItem(int enchId, int itemId);
// True when the two enchantments may coexist (Java isDifferent).
bool compatible(int a, int b);

int getLevel(const inventory::ItemStack& stack, int enchId);
// Compact "id:lvl,s_id:lvl" encoding for world-save string fields.
std::string encodeEnchants(const inventory::ItemStack& stack);
void decodeEnchants(inventory::ItemStack& stack, const std::string& encoded);
void addEnchantment(inventory::ItemStack& stack, int enchId, int level);
// Adds to a book's StoredEnchantments (Java EnchantedBookItem.addEnchantment).
void addStoredEnchantment(inventory::ItemStack& stack, int enchId, int level);
// Effective level for gameplay: books read StoredEnchantments.
int effectiveLevel(const inventory::ItemStack& stack, int enchId);
// Java EnchantmentHelper.getEquipmentLevel: the highest level of `enchId`
// across the player's armor, main hand and off hand.
int equipmentLevel(const inventory::PlayerInventory& inv, int enchId);

// Java Enchantment.type — the single EnchantmentTarget category used by
// creative inventory tabs (ItemGroup.containsEnchantments). Returns a
// Target bit; NONE represents Java's EnchantmentTarget.ALL.
Target enchantmentType(int id);
// Java EnchantmentHelper.calculateEnchantmentPower.
int calculatePower(std::mt19937& rng, int slot, int bookshelfPower,
                   const inventory::ItemStack& stack);
struct Roll { int enchId; int level; };
// Java EnchantmentHelper.getEnchantments(random, stack, level, treasure).
std::vector<Roll> rollEnchantments(std::mt19937& rng,
                                   const inventory::ItemStack& stack,
                                   int level, bool treasure);
// Java getHighestApplicableEnchantmentsAtPower: every enchant whose
// [minPower,maxPower] contains `power`, at its highest valid level.
std::vector<Roll> applicableAtPower(int power, int itemId, bool allowBook,
                                    bool includeTreasure);

// ---- combat helpers (Java EnchantmentHelper / PlayerEntity.attack) ----
// Java EntityGroup for enchant damage bonuses.
enum class MobGroup { kDefault, kUndead, kArthropod, kAquatic };
// Classify a mob by registry identifier substring (tags like Java's
// EntityType tags: undead, arthropod, aquatic).
MobGroup mobGroupForId(const std::string& mobId);
// Java EnchantmentHelper.getAttackDamage(stack, group): sharpness
// 1+(lvl-1)*0.5, smite/bane lvl*2.5 vs undead/arthropods, impaling
// lvl*2.5 vs aquatic.
float attackDamageBonus(const inventory::ItemStack& stack, MobGroup group);
// Java EnchantmentHelper.getKnockback / getFireAspect / sweeping level on
// the held stack (stored enchants on books count too via effectiveLevel).
int combatEnchantLevel(const inventory::ItemStack& stack, int enchId);

} // namespace enchantment
