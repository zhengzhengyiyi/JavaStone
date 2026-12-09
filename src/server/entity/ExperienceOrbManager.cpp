#include "server/IntegratedServer.h"
#include "server/IntegratedServerInternal.h"

#include "entity/EntityType.h"
#include "util/Logger.h"
#include "util/math/Box.h"
#include "network/PacketByteBuf.h"
#include "network/packet/ExperienceOrbSpawnS2CPacket.h"
#include "network/packet/EntityDespawnS2CPacket.h"
#include "network/packet/TeleportEntityS2CPacket.h"

#include <algorithm>
#include <cmath>
#include <random>

namespace server {

namespace {

// Java ExperienceOrbEntity.roundToOrbSize: orb denominations.
int roundToOrbSize(int value) {
    static const int sizes[] = {2477, 1237, 617, 307, 149, 73, 37, 17, 7, 3, 1};
    for (const int s : sizes) {
        if (value >= s) return s;
    }
    return 1;
}

} // namespace

// Java LivingEntity.updatePostDeath / method_6824: total XP is split into
// orbs of the largest fitting denomination, each with Java's spawn scatter
// velocity. Spawn packets go out immediately (orbs are short-lived and the
// player is usually right there).
void IntegratedServer::spawnExperienceOrbs(double x, double y, double z,
                                           int totalXp,
                                           ::world::Dimension dimension) {
    if (totalXp <= 0) return;
    std::mt19937 rng(std::random_device{}());
    std::uniform_real_distribution<double> unit(0.0, 1.0);
    std::vector<std::shared_ptr<::network::packet::s2c::play::
        ExperienceOrbSpawnS2CPacket>> spawns;
    {
        std::lock_guard<std::mutex> lock(experienceOrbsMutex_);
        while (totalXp > 0) {
            const int amount = roundToOrbSize(totalXp);
            totalXp -= amount;
            ExperienceOrbEntry orb;
            orb.id = nextExperienceOrbId_++;
            orb.x = x;
            orb.y = y;
            orb.z = z;
            // Java ctor: (rand*0.2-0.1)*2 on x/z, rand*0.2*2 on y.
            orb.vx = (unit(rng) * 0.2 - 0.1) * 2.0;
            orb.vy = unit(rng) * 0.2 * 2.0;
            orb.vz = (unit(rng) * 0.2 - 0.1) * 2.0;
            orb.xpValue = amount;
            orb.dimension = dimension;
            experienceOrbs_.push_back(orb);
            auto packet = std::make_shared<
                ::network::packet::s2c::play::ExperienceOrbSpawnS2CPacket>();
            packet->entityId = orb.id;
            packet->x = orb.x; packet->y = orb.y; packet->z = orb.z;
            packet->xpValue = orb.xpValue;
            spawns.push_back(std::move(packet));
        }
    }
    if (spawns.empty()) return;
    std::lock_guard<std::mutex> sendLock(networkSendMutex_);
    if (!networkHandler_) return;
    for (const auto& packet : spawns) networkHandler_->sendPacket(packet);
}

void IntegratedServer::sendExperienceOrbDespawn(std::int32_t id) {
    std::lock_guard<std::mutex> sendLock(networkSendMutex_);
    if (!networkHandler_) return;
    auto despawn = std::make_shared<
        ::network::packet::s2c::play::EntityDespawnS2CPacket>();
    despawn->entityId = id;
    networkHandler_->sendPacket(despawn);
}

// Java ExperienceOrbEntity.tick: gravity, player magnet (8-block target
// scan, accelerate inside 8 blocks), axis-separated collision, 0.98 drag,
// ground bounce, 6000-tick lifetime, pickup on player-box contact.
void IntegratedServer::tickExperienceOrbs() {
    if (experienceOrbs_.empty()) return;

    double px = 0.0, py = 0.0, pz = 0.0;
    const bool playerAlive = true;   // single-player: the local player exists
    {
        std::lock_guard<std::mutex> lock(playerStateMutex_);
        px = playerX_; py = playerY_; pz = playerZ_;
    }
    const bool playerIsSpectator =
        networkHandler_ && networkHandler_->gameModeId() == 3;
    if (playerXpPickupDelay_ > 0) --playerXpPickupDelay_;

    std::vector<std::int32_t> despawnIds;
    std::vector<std::shared_ptr<::network::packet::s2c::play::
        EntityPositionS2CPacket>> moves;

    {
        std::lock_guard<std::mutex> lock(experienceOrbsMutex_);
        for (auto& orb : experienceOrbs_) {
            if (orb.age >= 6000) { despawnIds.push_back(orb.id); continue; }
            ++orb.age;
            if (orb.pickupDelay > 0) --orb.pickupDelay;

            // Only the player's current dimension simulates (Java ticks
            // entities near players; orbs elsewhere stay frozen).
            if (orb.dimension != playerDimension_) continue;

            world::ServerWorld* world = worldFor(orb.dimension);
            if (!world) continue;

            // Magnet: Java retargets the closest player within 8 blocks
            // every 20 ticks, then accelerates toward them inside 64.
            // Single player: the local player is always the target.
            const double tx = px;
            const double ty = py + 0.9;   // standingEyeHeight/2 ≈ 0.9
            const double tz = pz;
            const double mdx = tx - orb.x, mdy = ty - orb.y, mdz = tz - orb.z;
            const double md2 = mdx * mdx + mdy * mdy + mdz * mdz;
            if (!playerIsSpectator && md2 < 64.0 && md2 > 1.0e-6) {
                const double f = 1.0 - std::sqrt(md2) / 8.0;
                const double inv = 1.0 / std::sqrt(md2);
                orb.vx += mdx * inv * f * f * 0.1;
                orb.vy += mdy * inv * f * f * 0.1;
                orb.vz += mdz * inv * f * f * 0.1;
            }

            // Gravity (Java: -0.03 velocity add per tick when airborne).
            orb.vy -= 0.03;

            // Axis-separated move with collision (Java Entity.move).
            const double half = 0.25;
            auto boxAt = [&](double bx, double by, double bz) {
                return Math::Box(bx - half, by - half, bz - half,
                                 bx + half, by + half, bz + half);
            };
            bool grounded = false;
            // X axis
            if (!world->collides(boxAt(orb.x + orb.vx, orb.y, orb.z))) {
                orb.x += orb.vx;
            } else {
                orb.vx = 0.0;
            }
            // Z axis
            if (!world->collides(boxAt(orb.x, orb.y, orb.z + orb.vz))) {
                orb.z += orb.vz;
            } else {
                orb.vz = 0.0;
            }
            // Y axis
            if (!world->collides(boxAt(orb.x, orb.y + orb.vy, orb.z))) {
                orb.y += orb.vy;
            } else {
                if (orb.vy < 0.0) grounded = true;
                orb.vy = 0.0;
            }
            orb.onGround = grounded;

            // Pickup: Java onPlayerCollision fires on bounding-box overlap.
            const Math::Box orbBox = boxAt(orb.x, orb.y, orb.z);
            const Math::Box playerBox(px - 0.3, py, pz - 0.3,
                                      px + 0.3, py + 1.8, pz + 0.3);
            if (orb.pickupDelay == 0 && playerXpPickupDelay_ == 0 &&
                !playerIsSpectator && orbBox.intersects(playerBox)) {
                addExperience(static_cast<float>(orb.xpValue));
                playerXpPickupDelay_ = 2;
                despawnIds.push_back(orb.id);
                continue;
            }

            // Drag: horizontal 0.98, vertical 0.98; ground bounce -0.9.
            orb.vx *= 0.98;
            orb.vz *= 0.98;
            orb.vy *= 0.98;
            if (orb.onGround) orb.vy *= -0.9;
            // Only re-broadcast when the orb actually moved.
            if (std::abs(orb.vx) + std::abs(orb.vy) + std::abs(orb.vz) >
                1.0e-4)
                orb.netDirty = true;
        }
        experienceOrbs_.erase(
            std::remove_if(experienceOrbs_.begin(), experienceOrbs_.end(),
                [&](const ExperienceOrbEntry& orb) {
                    return std::find(despawnIds.begin(), despawnIds.end(),
                                     orb.id) != despawnIds.end();
                }),
            experienceOrbs_.end());
    }

    for (const std::int32_t id : despawnIds) sendExperienceOrbDespawn(id);

    // Broadcast positions of orbs in the player's dimension (same channel
    // as dropped items — the client routes by id range).
    {
        std::lock_guard<std::mutex> lock(experienceOrbsMutex_);
        for (const auto& orb : experienceOrbs_) {
            if (orb.dimension != playerDimension_ || !orb.netDirty)
                continue;
            auto packet = std::make_shared<
                ::network::packet::s2c::play::EntityPositionS2CPacket>();
            packet->id = orb.id;
            packet->x = orb.x; packet->y = orb.y; packet->z = orb.z;
            packet->yaw = 0.0f; packet->pitch = 0.0f;
            packet->onGround = orb.onGround;
            moves.push_back(std::move(packet));
        }
        for (auto& orb : experienceOrbs_) orb.netDirty = false;
    }
    if (!moves.empty()) {
        std::lock_guard<std::mutex> sendLock(networkSendMutex_);
        if (networkHandler_) {
            for (const auto& packet : moves)
                networkHandler_->sendPacket(packet);
        }
    }
}

} // namespace server
