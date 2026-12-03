#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace village {

// Java net.minecraft.village.VillagerType — cosmetic variant tied to biome.
enum class VillagerType : int {
    Plains = 0,
    Desert = 1,
    Savanna = 2,
    Taiga = 3,
    Snow = 4,
    Jungle = 5,
    Swamp = 6,
};

// Java net.minecraft.village.VillagerProfession (registry order).
enum class VillagerProfession : int {
    None = 0,
    Nitwit = 1,
    Armorer = 2,
    Butcher = 3,
    Cartographer = 4,
    Cleric = 5,
    Farmer = 6,
    Fisherman = 7,
    Fletcher = 8,
    Leatherworker = 9,
    Librarian = 10,
    Mason = 11,
    Shepherd = 12,
    Toolsmith = 13,
    Weaponsmith = 14,
};

const char* villagerTypeName(VillagerType type);
const char* villagerProfessionName(VillagerProfession profession);
// Java VillagerData display: "Farmer" / "Nitwit" etc.; None -> "Unemployed".
std::string professionDisplayName(VillagerProfession profession);
// Texture suffix for the per-profession villager skin
// (textures/entity/villager/profession/<name>.png). "" for None —
// unemployed villagers use the base villager.png.
const char* professionSkinName(VillagerProfession profession);
// Texture suffix for the biome type layer (textures/entity/villager/
// type/<name>.png) — always rendered like Java's clothing pass.
const char* typeSkinName(VillagerType type);
// Java VillagerClothingFeatureRenderer.LEVEL_TO_ID: profession_level
// badge texture per villager level (1..5).
const char* levelBadgeName(int level);
VillagerType villagerTypeForBiome(std::string_view biomeName);

// Java VillagerData.LEVEL_BASE_EXPERIENCE = {0, 10, 70, 150, 250}.
constexpr int kVillagerMaxLevel = 5;
int lowerLevelExperience(int level);   // xp required to be AT `level`
int upperLevelExperience(int level);   // xp required to LEAVE `level`
bool canLevelUp(int level);

// One villager's trade progression (Java VillagerData + TraderOfferList).
struct VillagerTradeState {
    VillagerType type = VillagerType::Plains;
    VillagerProfession profession = VillagerProfession::None;
    int level = 1;
    int experience = 0;
    // Per-offer use counts, flattened in display order (level 1 offers
    // first). Sized to match the generated offer list.
    std::vector<int> offerUses;
};

// A single trade offer as sent to the client / stored server-side.
// Item fields are ItemRegistry ids; -1 means "no second buy item".
struct TradeOffer {
    int buy1Item = -1;
    int buy1Count = 1;
    int buy2Item = -1;
    int buy2Count = 1;
    int sellItem = -1;
    int sellCount = 1;
    int maxUses = 12;
    int experience = 1;
    int uses = 0;
    // 1-based template ordinal — indexes VillagerTradeState::offerUses.
    // Not sent on the wire.
    int specIndex = 0;
    bool disabled() const { return uses >= maxUses; }
};

// Generates the villager's full offer list for levels 1..state.level
// (Java: offers unlock per level and stay available). Item identifiers in
// the table are resolved through ItemRegistry; offers whose items are
// missing from the registry are skipped, so the returned vector may be
// shorter than the template table — offerUses must be rebuilt whenever
// the list is regenerated.
std::vector<TradeOffer> generateOffers(const VillagerTradeState& state,
                                       int entityId = 0);
// Deterministic per-villager variant used at spawn so the list is stable
// before any trade state exists (entityId seeds any randomness).
std::vector<TradeOffer> generateOffers(VillagerType type,
                                       VillagerProfession profession,
                                       int level, int entityId);
// Number of offer slots (template specs) for levels 1..level — the size
// VillagerTradeState::offerUses must be allocated to.
int offerUsesSize(VillagerProfession profession, int level);

} // namespace village
