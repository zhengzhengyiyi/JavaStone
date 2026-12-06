#include "entity/PassiveAnimalEntity.h"

#include "block/Blocks.h"
#include "entity/EntityType.h"
#include "entity/ai/goal/BlazeGoal.h"
#include "entity/ai/goal/EndermanGoal.h"
#include "entity/ai/goal/DoorInteractGoal.h"
#include "entity/ai/goal/AcquireJobSiteGoal.h"
#include "entity/ai/goal/GolemGoal.h"
#include "entity/ai/goal/EatGrassGoal.h"
#include "entity/ai/goal/EscapeDangerGoal.h"
#include "entity/ai/goal/LookAroundGoal.h"
#include "entity/ai/goal/LookAtEntityGoal.h"
#include "entity/ai/goal/WanderAroundFarGoal.h"
#include "world/structure/StructureFeature.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <random>
#include <unordered_set>

namespace entity {

std::vector<PassiveAnimalSpawn> generatePassiveAnimalSpawns(
    std::int64_t worldSeed, int chunkX, int chunkZ,
    const std::vector<std::uint16_t>& chunkBlocks) {
    constexpr std::size_t expectedSize = 16u * 16u * 256u;
    if (chunkBlocks.size() != expectedSize) return {};

    std::uint32_t seed = static_cast<std::uint32_t>(worldSeed) ^
        static_cast<std::uint32_t>(static_cast<std::uint64_t>(worldSeed) >> 32) ^
        static_cast<std::uint32_t>(chunkX * 0x9e3779b9u) ^
        static_cast<std::uint32_t>(chunkZ * 0x85ebca6bu);
    std::mt19937 random(seed);
    std::vector<std::array<int, 3>> grassColumns;
    for (int z = 1; z < 15; ++z) {
        for (int x = 1; x < 15; ++x) {
            for (int y = 254; y >= 1; --y) {
                const std::uint16_t block = chunkBlocks[(static_cast<std::size_t>(y) * 16 + z) * 16 + x];
                if (block == static_cast<std::uint16_t>(block::BlockId::AIR) ||
                    block == static_cast<std::uint16_t>(block::BlockId::WATER)) continue;
                if (block == static_cast<std::uint16_t>(block::BlockId::GRASS_BLOCK)) {
                    grassColumns.push_back({x, z, y + 1});
                }
                break;
            }
        }
    }
    if (grassColumns.empty()) return {};
    std::shuffle(grassColumns.begin(), grassColumns.end(), random);

    // Spawn pool comes from the entity-type registry's OverworldPassive
    // group, so newly registered passive types spawn automatically.
    const auto spawnableIds = EntityTypes::typeIdsInSpawnGroup(
        EntityTypeDefinition::SpawnGroup::OverworldPassive);

    std::vector<PassiveAnimalSpawn> spawns;
    const std::size_t count = std::min<std::size_t>(2, grassColumns.size());
    spawns.reserve(count);
    for (std::size_t index = 0; index < count; ++index) {
        const int localX = grassColumns[index][0];
        const int localZ = grassColumns[index][1];
        const int localY = grassColumns[index][2];
        const int worldX = chunkX * 16 + localX;
        const int worldZ = chunkZ * 16 + localZ;
        std::uint32_t idHash = seed ^ static_cast<std::uint32_t>(worldX * 0x45d9f3b) ^
                               static_cast<std::uint32_t>(worldZ * 0x119de1f3);
        idHash ^= idHash >> 16;
        idHash *= 0x7feb352d;
        idHash ^= idHash >> 15;
        const std::int32_t entityId = 1000000000 + static_cast<std::int32_t>(idHash & 0x3fffffff);
        const int typeId = spawnableIds.empty()
            ? static_cast<int>(PassiveAnimalKind::COW)
            : spawnableIds[random() % spawnableIds.size()];
        spawns.push_back({entityId, typeId, worldX + 0.5, static_cast<double>(localY), worldZ + 0.5});
    }
    return spawns;
}

std::vector<PassiveAnimalSpawn> generateNetherMobSpawns(
    std::int64_t worldSeed, int chunkX, int chunkZ,
    const std::vector<std::uint16_t>& chunkBlocks) {
    constexpr std::size_t expectedSize = 16u * 16u * 256u;
    if (chunkBlocks.size() != expectedSize) return {};

    std::uint32_t seed = static_cast<std::uint32_t>(worldSeed) ^
        static_cast<std::uint32_t>(static_cast<std::uint64_t>(worldSeed) >> 32) ^
        static_cast<std::uint32_t>(chunkX * 0x9e3779b9u) ^
        static_cast<std::uint32_t>(chunkZ * 0x85ebca6bu);
    std::mt19937 random(seed);

    // Java NetherBiome MONSTER entries weighted zombie pigman 100 / ghast
    // 50 — pick proportionally from the registry's NetherMonster group.
    const auto pigmanId = EntityTypes::registry().getId("minecraft:zombie_pigman");
    const auto ghastId = EntityTypes::registry().getId("minecraft:ghast");
    if (pigmanId < 0 || ghastId < 0) return {};

    // Find netherrack surface columns: the topmost solid block must be
    // netherrack (Java pigman spawn rule), with air above it.
    std::vector<std::array<int, 3>> surfaceColumns;
    const std::uint16_t air = static_cast<std::uint16_t>(block::BlockId::AIR);
    for (int z = 1; z < 15; ++z) {
        for (int x = 1; x < 15; ++x) {
            for (int y = 127; y >= 1; --y) {
                const std::uint16_t block =
                    chunkBlocks[(static_cast<std::size_t>(y) * 16 + z) * 16 + x];
                if (block == air) continue;
                const std::string& name = block::Blocks::fromRawId(block).name;
                if (name == "minecraft:lava") continue;
                // Need two air blocks above: pigmen are 1.95 tall.
                if (name == "minecraft:netherrack" && y + 2 <= 127 &&
                    chunkBlocks[(static_cast<std::size_t>(y + 1) * 16 + z) * 16 + x] == air &&
                    chunkBlocks[(static_cast<std::size_t>(y + 2) * 16 + z) * 16 + x] == air) {
                    surfaceColumns.push_back({x, z, y});
                }
                break; // only the topmost solid matters
            }
        }
    }
    if (surfaceColumns.empty()) return {};
    std::shuffle(surfaceColumns.begin(), surfaceColumns.end(), random);

    std::vector<PassiveAnimalSpawn> spawns;
    const std::size_t count = std::min<std::size_t>(2, surfaceColumns.size());
    spawns.reserve(count);
    for (std::size_t index = 0; index < count; ++index) {
        const int localX = surfaceColumns[index][0];
        const int localZ = surfaceColumns[index][1];
        const int surfaceY = surfaceColumns[index][2];
        const int worldX = chunkX * 16 + localX;
        const int worldZ = chunkZ * 16 + localZ;
        std::uint32_t idHash = seed ^ static_cast<std::uint32_t>(worldX * 0x45d9f3b) ^
                               static_cast<std::uint32_t>(worldZ * 0x119de1f3);
        idHash ^= idHash >> 16;
        idHash *= 0x7feb352d;
        idHash ^= idHash >> 15;
        const std::int32_t entityId = 1000000000 + static_cast<std::int32_t>(idHash & 0x3fffffff);
        // Java weights: pigman 100, ghast 50.
        const bool ghast = (random() % 3) == 0;
        const int typeId = ghast ? ghastId : pigmanId;
        // Ghasts hover above the terrain like Java's flying mobs; pigmen
        // stand on the surface. Cap below the bedrock roof (y>=128).
        const double spawnY = ghast
            ? std::min(static_cast<double>(surfaceY) + 1.0 + (random() % 8), 120.0)
            : static_cast<double>(surfaceY) + 1.0;
        spawns.push_back({entityId, typeId, worldX + 0.5, spawnY, worldZ + 0.5});
    }
    return spawns;
}

std::vector<PassiveAnimalSpawn> generateEndMobSpawns(
    std::int64_t worldSeed, int chunkX, int chunkZ,
    const std::vector<std::uint16_t>& chunkBlocks) {
    constexpr std::size_t expectedSize = 16u * 16u * 256u;
    if (chunkBlocks.size() != expectedSize) return {};

    std::uint32_t seed = static_cast<std::uint32_t>(worldSeed) ^
        static_cast<std::uint32_t>(static_cast<std::uint64_t>(worldSeed) >> 32) ^
        static_cast<std::uint32_t>(chunkX * 0x9e3779b9u) ^
        static_cast<std::uint32_t>(chunkZ * 0x85ebca6bu);
    std::mt19937 random(seed);

    // Java EndBiome MONSTER: enderman is the only natural End mob we
    // register (endermite is not implemented).
    const auto endermanId = EntityTypes::registry().getId("minecraft:enderman");
    if (endermanId < 0) return {};

    // End stone surface columns with three air blocks above — endermen
    // are 2.9 blocks tall.
    std::vector<std::array<int, 3>> surfaceColumns;
    const std::uint16_t air = static_cast<std::uint16_t>(block::BlockId::AIR);
    for (int z = 1; z < 15; ++z) {
        for (int x = 1; x < 15; ++x) {
            for (int y = 127; y >= 1; --y) {
                const std::uint16_t block =
                    chunkBlocks[(static_cast<std::size_t>(y) * 16 + z) * 16 + x];
                if (block == air) continue;
                if (block::Blocks::fromRawId(block).name == "minecraft:end_stone" &&
                    y + 3 <= 127 &&
                    chunkBlocks[(static_cast<std::size_t>(y + 1) * 16 + z) * 16 + x] == air &&
                    chunkBlocks[(static_cast<std::size_t>(y + 2) * 16 + z) * 16 + x] == air &&
                    chunkBlocks[(static_cast<std::size_t>(y + 3) * 16 + z) * 16 + x] == air) {
                    surfaceColumns.push_back({x, z, y});
                }
                break; // only the topmost solid matters
            }
        }
    }
    if (surfaceColumns.empty()) return {};
    std::shuffle(surfaceColumns.begin(), surfaceColumns.end(), random);

    std::vector<PassiveAnimalSpawn> spawns;
    const std::size_t count = std::min<std::size_t>(2, surfaceColumns.size());
    spawns.reserve(count);
    for (std::size_t index = 0; index < count; ++index) {
        const int localX = surfaceColumns[index][0];
        const int localZ = surfaceColumns[index][1];
        const int surfaceY = surfaceColumns[index][2];
        const int worldX = chunkX * 16 + localX;
        const int worldZ = chunkZ * 16 + localZ;
        std::uint32_t idHash = seed ^ static_cast<std::uint32_t>(worldX * 0x45d9f3b) ^
                               static_cast<std::uint32_t>(worldZ * 0x119de1f3);
        idHash ^= idHash >> 16;
        idHash *= 0x7feb352d;
        idHash ^= idHash >> 15;
        const std::int32_t entityId = 1000000000 + static_cast<std::int32_t>(idHash & 0x3fffffff);
        spawns.push_back({entityId, endermanId, worldX + 0.5,
                          static_cast<double>(surfaceY) + 1.0, worldZ + 0.5});
    }
    return spawns;
}

std::vector<PassiveAnimalSpawn> generateVillageSpawns(
    std::int64_t worldSeed, int chunkX, int chunkZ,
    const std::vector<std::uint16_t>& chunkBlocks) {
    constexpr std::size_t expectedSize = 16u * 16u * 256u;
    if (chunkBlocks.size() != expectedSize) return {};

    const auto villagerId = EntityTypes::registry().getId("minecraft:villager");
    const auto golemId = EntityTypes::registry().getId("minecraft:iron_golem");
    if (villagerId < 0) return {};

    std::uint32_t seed = static_cast<std::uint32_t>(worldSeed) ^
        static_cast<std::uint32_t>(static_cast<std::uint64_t>(worldSeed) >> 32) ^
        static_cast<std::uint32_t>(chunkX * 0x9e3779b9u) ^
        static_cast<std::uint32_t>(chunkZ * 0x85ebca6bu);
    std::mt19937 random(seed);

    // Village structure starts use Java's spaced grid: spacing 32,
    // separation 8, salt 10387312 (same as StructureManager/TemplateFeature).
    // A chunk belongs to a village when it sits within ~2 chunks (32
    // blocks) of any neighbouring region's start chunk.
    int bestDist = 100;
    for (int rz = -1; rz <= 1; ++rz) {
        for (int rx = -1; rx <= 1; ++rx) {
            const auto start = ::world::structure::StructureFeature::
                getSpacedStartChunk(worldSeed, chunkX + rx * 32, chunkZ + rz * 32,
                                    32, 8, 10387312);
            const int dx = std::abs(chunkX - start.first);
            const int dz = std::abs(chunkZ - start.second);
            bestDist = std::min(bestDist, std::max(dx, dz));
        }
    }
    // Java spawns villagers through village jigsaw pieces (the
    // village/*/villagers pool elements): a handful clustered at the
    // meeting point, never per chunk. Gate to the village start chunk
    // (bestDist == 0) so a whole village gets ~3-5 villagers total.
    if (bestDist != 0) return {};

    // Surface columns: topmost solid block with 3 air blocks above
    // (covers the 2.7-block golem). Village paths/gravel/grass all count.
    std::vector<std::array<int, 3>> surfaceColumns;
    const std::uint16_t air = static_cast<std::uint16_t>(block::BlockId::AIR);
    for (int z = 1; z < 15; ++z) {
        for (int x = 1; x < 15; ++x) {
            for (int y = 200; y >= 1; --y) {
                const std::uint16_t block =
                    chunkBlocks[(static_cast<std::size_t>(y) * 16 + z) * 16 + x];
                if (block == air) continue;
                const std::string& name = block::Blocks::fromRawId(block).name;
                if (name == "minecraft:water" || name == "minecraft:lava" ||
                    name == "minecraft:leaves" || name == "minecraft:leaves2")
                    break;
                if (y + 3 <= 200 &&
                    chunkBlocks[(static_cast<std::size_t>(y + 1) * 16 + z) * 16 + x] == air &&
                    chunkBlocks[(static_cast<std::size_t>(y + 2) * 16 + z) * 16 + x] == air &&
                    chunkBlocks[(static_cast<std::size_t>(y + 3) * 16 + z) * 16 + x] == air) {
                    surfaceColumns.push_back({x, z, y});
                }
                break;
            }
        }
    }
    if (surfaceColumns.empty()) return {};
    // Nearest-to-centre first so the villager cluster lands by the
    // meeting point like Java's pool placement.
    std::sort(surfaceColumns.begin(), surfaceColumns.end(),
              [](const std::array<int, 3>& a, const std::array<int, 3>& b) {
                  return std::max(std::abs(a[0] - 8), std::abs(a[1] - 8)) <
                         std::max(std::abs(b[0] - 8), std::abs(b[1] - 8));
              });

    std::vector<PassiveAnimalSpawn> spawns;
    auto nextId = [&](int wx, int wz) {
        std::uint32_t idHash = seed ^ static_cast<std::uint32_t>(wx * 0x45d9f3b) ^
                               static_cast<std::uint32_t>(wz * 0x119de1f3);
        idHash ^= idHash >> 16;
        idHash *= 0x7feb352d;
        idHash ^= idHash >> 15;
        return 1000000000 + static_cast<std::int32_t>(idHash & 0x3fffffff);
    };

    // Villagers: Java's villagers pool places a few unemployed/nitwit
    // elements near the meeting point — 3-5 per village.
    const int villagerCount = 3 + static_cast<int>(random() % 3);
    for (int i = 0; i < villagerCount &&
                    i < static_cast<int>(surfaceColumns.size()); ++i) {
        const auto& col = surfaceColumns[static_cast<std::size_t>(i)];
        const int wx = chunkX * 16 + col[0];
        const int wz = chunkZ * 16 + col[1];
        spawns.push_back({nextId(wx, wz), villagerId, wx + 0.5,
                          static_cast<double>(col[2]) + 1.0, wz + 0.5});
    }

    // Iron golem: Java's common/iron_golem pool element places one near
    // the village centre — ~45% of villages get one.
    if (golemId >= 0 && !surfaceColumns.empty() &&
        static_cast<int>(random() % 100) < 45) {
        const auto& col = surfaceColumns.front();
        const int wx = chunkX * 16 + col[0];
        const int wz = chunkZ * 16 + col[1];
        spawns.push_back({nextId(wx ^ 0x5bd1e995, wz), golemId, wx + 0.5,
                          static_cast<double>(col[2]) + 1.0, wz + 0.5});
    }
    return spawns;
}

const EntityTypeDefinition* PassiveAnimalEntity::getType() const {
    return EntityTypes::byId(typeId_);
}

PassiveAnimalKind PassiveAnimalEntity::getKind() const {
    if (const auto* def = getType()) return def->kind;
    return PassiveAnimalKind::COW;
}

bool PassiveAnimalEntity::isFlying() const {
    const auto* def = getType();
    return def && def->flying;
}

PassiveAnimalEntity::PassiveAnimalEntity(int typeId, std::int32_t id,
                                         double x, double y, double z)
    : LivingEntity(id), typeId_(typeId),
      width_(0.6), height_(1.95),
      random_(static_cast<std::uint32_t>(id) * 2654435761u + 0x9e3779b9u) {
    if (const auto* def = EntityTypes::byId(typeId_)) {
        width_ = def->width;
        height_ = def->height;
        maxHealth_ = def->maxHealth;
    } else {
        maxHealth_ = 10.0f;
    }
    health_ = maxHealth_;
    setPosition(x, y, z);
    groundY_ = y;
    lastAnimX_ = x;
    lastAnimZ_ = z;
    initGoals();
}

int PassiveAnimalEntity::nextInt(int bound) {
    if (bound <= 0) return 0;
    return std::uniform_int_distribution<int>(0, bound - 1)(random_);
}

void PassiveAnimalEntity::initGoals() {
    // Mirrors AnimalEntity.initGoals / SheepEntity.initGoals goal priorities.
    const auto* type = getType();
    const std::string& id = type ? type->identifier : std::string{};
    if (id == "minecraft:blaze") {
        // Java BlazeEntity: hovers around its spawn and attacks with
        // fireballs (the shot itself is driven by the server).
        goalSelector_.add(2, std::make_unique<ai::BlazeGoal>(*this));
        goalSelector_.add(7, std::make_unique<ai::LookAtEntityGoal>(*this, 8.0f));
        goalSelector_.add(8, std::make_unique<ai::LookAroundGoal>(*this));
        return;
    }
    if (id == "minecraft:enderman") {
        // Java EndermanEntity: neutral until stared at, then hostile.
        goalSelector_.add(1, std::make_unique<ai::EndermanGoal>(*this));
        goalSelector_.add(6, std::make_unique<ai::WanderAroundFarGoal>(*this, 1.0));
        goalSelector_.add(7, std::make_unique<ai::LookAtEntityGoal>(*this, 6.0f));
        goalSelector_.add(8, std::make_unique<ai::LookAroundGoal>(*this));
        return;
    }
    if (id == "minecraft:small_fireball" ||
        id == "minecraft:dragon_fireball") {
        // Projectile: FireballEntity::tickWithCollision drives motion.
        return;
    }
    if (id == "minecraft:iron_golem") {
        // Java IronGolemEntity: hunts hostile mobs; otherwise wanders.
        goalSelector_.add(1, std::make_unique<ai::GolemGoal>(*this));
        goalSelector_.add(6, std::make_unique<ai::WanderAroundFarGoal>(*this, 1.0));
        goalSelector_.add(7, std::make_unique<ai::LookAtEntityGoal>(*this, 6.0f));
        goalSelector_.add(8, std::make_unique<ai::LookAroundGoal>(*this));
        return;
    }
    if (id == "minecraft:villager" || id == "minecraft:zombie_villager") {
        // Java VillagerEntity brain: work-seeking outranks wandering —
        // unemployed villagers walk to an unclaimed job site (POI) and
        // claim it. Zombie villagers never had professions.
        if (id == "minecraft:villager") {
            goalSelector_.add(2, std::make_unique<ai::AcquireJobSiteGoal>(*this));
            // Java OpenDoorsTask (priority-0 brain task): villagers swing
            // wooden doors open while pathing and close them behind.
            goalSelector_.add(3, std::make_unique<ai::DoorInteractGoal>(*this));
        }
        goalSelector_.add(6, std::make_unique<ai::WanderAroundFarGoal>(*this, 0.6));
        goalSelector_.add(7, std::make_unique<ai::LookAtEntityGoal>(*this, 6.0f));
        goalSelector_.add(8, std::make_unique<ai::LookAroundGoal>(*this));
        return;
    }
    goalSelector_.add(1, std::make_unique<ai::EscapeDangerGoal>(*this, 1.25));
    if (getKind() == PassiveAnimalKind::SHEEP) {
        goalSelector_.add(5, std::make_unique<ai::EatGrassGoal>(*this));
    }
    goalSelector_.add(6, std::make_unique<ai::WanderAroundFarGoal>(*this, 1.0));
    goalSelector_.add(7, std::make_unique<ai::LookAtEntityGoal>(*this, 6.0f));
    goalSelector_.add(8, std::make_unique<ai::LookAroundGoal>(*this));
}

void PassiveAnimalEntity::tick() {
    tickWithCollision([this](const Math::Box& box) {
        return box.y1 < groundY_ - 1.0e-7;
    });
}

void PassiveAnimalEntity::tickWithCollision(const std::function<bool(const Math::Box&)>& collides,
                                            const ai::AiContext& context) {
    tickStatusEffects();
    if (dead_) return;

    // AI goals write their steering intent for this tick, then it is merged
    // into the physics velocity so knockback momentum can still carry over.
    steerX_ = 0.0;
    steerY_ = 0.0;
    steerZ_ = 0.0;
    jumpRequested_ = false;
    goalSelector_.tick(context);
    velocityX_ = steerX_ + velocityX_ * 0.6;
    velocityZ_ = steerZ_ + velocityZ_ * 0.6;
    if (isFlying()) velocityY_ = steerY_ + velocityY_ * 0.6;
    if (jumpRequested_ && onGround_) velocityY_ = 0.42;

    if (velocityX_ == 0.0 && velocityY_ == 0.0 && velocityZ_ == 0.0) return;

    const auto boundsAt = [&](double x, double y, double z) {
        return Math::Box(x - width_ * 0.5, y, z - width_ * 0.5,
                         x + width_ * 0.5, y + height_, z + width_ * 0.5);
    };
    double nextX = x_ + velocityX_;
    if (collides(boundsAt(nextX, y_, z_))) {
        nextX = x_;
        velocityX_ = 0.0;
    }
    double nextZ = z_ + velocityZ_;
    if (collides(boundsAt(nextX, y_, nextZ))) {
        nextZ = z_;
        velocityZ_ = 0.0;
    }
    // Flying types (Java FlyingEntity, e.g. ghast) ignore gravity and hold
    // their hover height; only horizontal collision applies.
    const bool flying = isFlying();
    double nextY = y_ + velocityY_;
    bool landed = false;
    if (flying) {
        // Flying types (Java FlyingEntity, e.g. ghast/blaze) ignore
        // gravity; steerY drives altitude like Java's moveControl.
        if (collides(boundsAt(nextX, nextY, nextZ))) {
            nextY = y_;
            velocityY_ = 0.0;
        }
    } else if (collides(boundsAt(nextX, nextY, nextZ))) {
        landed = velocityY_ < 0.0;
        nextY = y_;
        velocityY_ = 0.0;
    }
    setPosition(nextX, nextY, nextZ);
    onGround_ = flying ? false : (landed || collides(boundsAt(x_, y_ - 0.05, z_)));
    if (!flying && !onGround_) velocityY_ = (velocityY_ - 0.08) * 0.98;
    // Mirrors LivingEntity travel friction: slipperiness * 0.91 on ground,
    // 0.91 in air (slipperiness defaults to the vanilla 0.6).
    float slipperiness = 0.6f;
    if (context.getSlipperiness) {
        slipperiness = context.getSlipperiness(boundsAt(x_, y_, z_));
    }
    const float friction = onGround_ ? 0.91f * slipperiness : 0.91f;
    velocityX_ *= friction;
    velocityZ_ *= friction;
    if (std::abs(velocityX_) < 0.003) velocityX_ = 0.0;
    if (std::abs(velocityZ_) < 0.003) velocityZ_ = 0.0;
}

bool PassiveAnimalEntity::isFireImmune() const {
    // Java EntityType.makeFireImmune registrations that exist as
    // PassiveAnimalEntity types.
    static const std::unordered_set<std::string> kImmune = {
        "minecraft:blaze", "minecraft:ender_dragon", "minecraft:ghast",
        "minecraft:magma_cube", "minecraft:zombie_pigman",
        "minecraft:shulker", "minecraft:vex", "minecraft:wither",
        "minecraft:wither_skeleton",
    };
    const auto* type = getType();
    return type && kImmune.count(type->identifier) != 0;
}

void PassiveAnimalEntity::tickStatusEffects() {
    if (hurtTime_ > 0) --hurtTime_;
    if (fleeTime_ > 0) --fleeTime_;
    if (eatingGrassTimer_ > 0) --eatingGrassTimer_;
    // Java Entity.baseTick fire damage: 1 damage per second on fire.
    if (burnTicks_ > 0) {
        --burnTicks_;
        if (burnDamageEnabled_ && ++burnDamageClock_ >= 20) {
            burnDamageClock_ = 0;
            damage(1.0f);
        }
    } else {
        burnDamageClock_ = 0;
    }
}

void PassiveAnimalEntity::updateWalkAnimationNet(float speed) {
    // Server-authoritative displacement: skip the position-delta probe so
    // network easing corrections can't register as limb swing.
    walkPhase_ += speed * 1.9f;
    if (walkPhase_ > 6.2831853f) walkPhase_ -= 6.2831853f;
    walkSwing_ = static_cast<float>(std::clamp(speed / 0.18f, 0.0f, 1.0f));
}

void PassiveAnimalEntity::triggerEmote(const std::string& emote) {
    emote_ = emote;
    emoteStart_ = std::chrono::steady_clock::now();
}

float PassiveAnimalEntity::getEmoteSeconds() const {
    // Java sayNo(): head roll lasts 40 ticks = 2 seconds.
    if (emote_.empty() || emote_ != "no") return -1.0f;
    const double elapsed = std::chrono::duration<double>(
        std::chrono::steady_clock::now() - emoteStart_).count();
    return elapsed < 2.0 ? static_cast<float>(elapsed) : -1.0f;
}

void PassiveAnimalEntity::updateWalkAnimation() {
    const double dx = x_ - lastAnimX_;
    const double dz = z_ - lastAnimZ_;
    lastAnimX_ = x_;
    lastAnimZ_ = z_;
    const double speed = std::sqrt(dx * dx + dz * dz);
    walkPhase_ += static_cast<float>(speed * 1.9);
    if (walkPhase_ > 6.2831853f) walkPhase_ -= 6.2831853f;
    walkSwing_ = static_cast<float>(std::clamp(speed / 0.18, 0.0, 1.0));

    updateDragonAnimation(static_cast<float>(speed));
}

void PassiveAnimalEntity::updateDragonAnimation(float speed) {
    // Ender dragon: Java EnderDragonEntity.tickMovement keeps a 64-entry
    // ring of (yaw, y) samples at the entity tick rate (~20 Hz) plus a
    // flap-phase accumulator. Sample on the same cadence here.
    const auto* type = getType();
    if (!type || type->identifier != "minecraft:ender_dragon") return;
    // Java's sitting phases (LANDING/HOVER/perch) hold the dragon
    // nearly stationary over the fountain; detect that locally
    // since phase state isn't synced to the client.
    dragonSitting_ = speed < 0.1 &&
        std::abs(x_) < 8.0 && std::abs(z_) < 8.0;
    const auto now = std::chrono::steady_clock::now();
    if (dragonLastSample_.time_since_epoch().count() == 0 ||
        now - dragonLastSample_ >= std::chrono::milliseconds(50)) {
        dragonPrevFlap_ = dragonFlap_;
        // Java: sitting phases advance flapPhase by 0.1/tick; flying
        // phases use a velocity-scaled increment (~0.005-0.05/tick).
        dragonFlap_ += dragonSitting_ ? 0.1f : 0.03f;
        if (dragonFlap_ > 1.0e6f) dragonFlap_ -= 1.0e6f;
        dragonLastSample_ = now;
        if (dragonHistoryIndex_ < 0) {
            for (int i = 0; i < 64; ++i) {
                dragonHistory_[i] = {getYaw(), getY()};
            }
            dragonHistoryIndex_ = 0;
        } else {
            dragonHistoryIndex_ = (dragonHistoryIndex_ + 1) & 63;
            dragonHistory_[dragonHistoryIndex_] = {getYaw(), getY()};
        }
    }
}

void PassiveAnimalEntity::dragonPosAt(int index, float alpha,
                                      double& yaw, double& y) const {
    if (dragonHistoryIndex_ < 0) {
        yaw = getYaw();
        y = getY();
        return;
    }
    // Java method_6817: j = (posIndex - i) & 63 is the newest of the pair,
    // k = j - 1 the older one; f = 1 - delta lerps j -> k. Our alpha is
    // the fraction toward the newest sample, so weight on k is 1-alpha.
    const int j = (dragonHistoryIndex_ - index) & 63;
    const int k = (dragonHistoryIndex_ - index - 1) & 63;
    const auto& a = dragonHistory_[j];
    const auto& b = dragonHistory_[k];
    double yawDelta = b.yaw - a.yaw;
    while (yawDelta > 180.0) yawDelta -= 360.0;
    while (yawDelta < -180.0) yawDelta += 360.0;
    const double w = static_cast<double>(1.0f - alpha);
    yaw = a.yaw + yawDelta * w;
    y = a.y + (b.y - a.y) * w;
    while (yaw > 180.0) yaw -= 360.0;
    while (yaw < -180.0) yaw += 360.0;
}

Math::Box PassiveAnimalEntity::getBoundingBox() const {
    return Math::Box(x_ - width_ * 0.5, y_, z_ - width_ * 0.5,
                     x_ + width_ * 0.5, y_ + height_, z_ + width_ * 0.5);
}

bool PassiveAnimalEntity::damage(float amount) {
    if (dead_ || amount <= 0.0f) return false;
    setHealth(health_ - amount);
    hurtTime_ = 10;
    if (!isAlive()) {
        dead_ = true;
        if (!lootDropHandled_) {
            lootDropHandled_ = true;
            dropLoot();
        }
    }
    return true;
}

void PassiveAnimalEntity::applyKnockback(double impulseX, double strength, double impulseZ) {
    if (dead_ || strength <= 0.0) return;
    velocityX_ = velocityX_ * 0.5 + impulseX;
    velocityZ_ = velocityZ_ * 0.5 + impulseZ;
    if (onGround_) velocityY_ = std::min(0.4, velocityY_ * 0.5 + strength);
    const double length = std::hypot(impulseX, impulseZ);
    if (length > 1.0e-4) {
        fleeDirX_ = impulseX / length;
        fleeDirZ_ = impulseZ / length;
        fleeTime_ = 60;
    }
}

void PassiveAnimalEntity::applyServerHit(float health, bool dead, double x, double y, double z,
                                         double velocityX, double velocityY, double velocityZ) {
    health_ = std::clamp(health, 0.0f, maxHealth_);
    dead_ = dead || health_ <= 0.0f;
    setPosition(x, y, z);
    velocityX_ = velocityX;
    velocityY_ = velocityY;
    velocityZ_ = velocityZ;
    if (!dead_) {
        hurtTime_ = 10;
        const double length = std::hypot(velocityX, velocityZ);
        if (length > 1.0e-4) {
            fleeDirX_ = velocityX / length;
            fleeDirZ_ = velocityZ / length;
            fleeTime_ = 60;
        }
    }
    onGround_ = y_ <= groundY_;
}

void PassiveAnimalEntity::dropLoot() {
    // Loot drops are intentionally left as a stub until item entities exist.
}

} // namespace entity
