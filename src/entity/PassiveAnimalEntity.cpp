#include "entity/PassiveAnimalEntity.h"
#include "block/Blocks.h"

#include <algorithm>
#include <array>
#include <random>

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
        const auto kind = static_cast<PassiveAnimalKind>(random() % 3);
        const std::int32_t entityId = 1000000000 + static_cast<std::int32_t>(idHash & 0x3fffffff);
        spawns.push_back({entityId, kind, worldX + 0.5, static_cast<double>(localY), worldZ + 0.5});
    }
    return spawns;
}

PassiveAnimalEntity::PassiveAnimalEntity(PassiveAnimalKind kind, std::int32_t id,
                                         double x, double y, double z)
    : LivingEntity(id), kind_(kind),
      width_(kind == PassiveAnimalKind::COW ? 0.9 : 0.9),
      height_(kind == PassiveAnimalKind::COW ? 1.4 : kind == PassiveAnimalKind::SHEEP ? 1.3 : 0.9) {
    maxHealth_ = kind == PassiveAnimalKind::SHEEP ? 8.0f : 10.0f;
    health_ = maxHealth_;
    setPosition(x, y, z);
    groundY_ = y;
}

void PassiveAnimalEntity::tick() {
    tickWithCollision([this](const Math::Box& box) {
        return box.y1 < groundY_ - 1.0e-7;
    });
}

void PassiveAnimalEntity::tickWithCollision(const std::function<bool(const Math::Box&)>& collides) {
    if (hurtTime_ > 0) --hurtTime_;
    if (dead_) return;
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
    double nextY = y_ + velocityY_;
    bool landed = false;
    if (collides(boundsAt(nextX, nextY, nextZ))) {
        landed = velocityY_ < 0.0;
        nextY = y_;
        velocityY_ = 0.0;
    }
    setPosition(nextX, nextY, nextZ);
    onGround_ = landed || collides(boundsAt(x_, y_ - 0.05, z_));
    if (!onGround_) velocityY_ = (velocityY_ - 0.08) * 0.98;
    velocityX_ *= 0.91;
    velocityZ_ *= 0.91;
    if (std::abs(velocityX_) < 0.003) velocityX_ = 0.0;
    if (std::abs(velocityZ_) < 0.003) velocityZ_ = 0.0;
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
}

void PassiveAnimalEntity::applyServerHit(float health, bool dead, double x, double y, double z,
                                         double velocityX, double velocityY, double velocityZ) {
    health_ = std::clamp(health, 0.0f, maxHealth_);
    dead_ = dead || health_ <= 0.0f;
    setPosition(x, y, z);
    velocityX_ = velocityX;
    velocityY_ = velocityY;
    velocityZ_ = velocityZ;
    if (!dead_) hurtTime_ = 10;
    onGround_ = y_ <= groundY_;
}

void PassiveAnimalEntity::dropLoot() {
    // Loot drops are intentionally left as a stub until item entities exist.
}

} // namespace entity