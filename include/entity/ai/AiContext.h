#pragma once

#include "util/math/Box.h"
#include "world/Dimension.h"
#include "inventory/ItemStack.h"

#include <array>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>

namespace entity::ai {

/**
 * World view exposed to entity AI goals. Mirrors the bits of World/ServerWorld
 * that goals need: collision queries, block lookups and the nearest player.
 * Any callback left empty degrades gracefully (no collision / air blocks /
 * no player / grass cannot be eaten).
 */
struct AiContext {
    struct PiglinItemTarget {
        int entityId = 0;
        double x = 0.0, y = 0.0, z = 0.0;
    };
    struct PiglinMobTarget {
        int entityId = 0;
        Math::Vec3d position;
        float health = 20.0f;
    };

    std::function<bool(const Math::Box&)> collides;
    // Returns the raw block id at a world position, or AIR when unknown.
    std::function<std::uint16_t(int, int, int)> getBlockId;
    // Optional world edit used by EatGrassGoal. Returns false when unsupported.
    std::function<bool(int, int, int, std::uint16_t)> setBlockId;
    // Feet position of the nearest player, when one exists.
    std::function<std::optional<Math::Vec3d>()> nearestPlayer;
    // Slipperiness of the ground under the given bounds (default 0.6).
    // Mirrors BlockState.getSlipperiness used by LivingEntity travel friction.
    std::function<float(const Math::Box&)> getSlipperiness;
    // Mirrors the mobGriefing gamerule: when false, goals must not modify the world.
    bool mobGriefing = true;
    // Hostile-mob hooks (Java MobEntity.attack / EndermanEntity stare
    // aggro). playerLookAngles returns the player's (yaw, pitch); when
    // unset, stare-based aggro simply never triggers. hurtPlayer deals
    // `amount` damage to the player (armor reduction is the impl's job);
    // attackerId is the damaging entity's id (-1 = none, e.g. projectiles)
    // so THORNS can reflect — Java EnchantmentHelper.onUserDamaged.
    std::function<std::optional<std::array<float, 2>>()> playerLookAngles;
    // Java player targeting rules: spectators are invisible to mob AI
    // entirely (the impl returns empty from nearestPlayer/lookAngles).
    // Creative players can PROVOKE mobs (stare/hit aggro) but are not
    // valid attack targets — chase/melee/fireball paths must check this
    // before moving toward or hitting the player. Empty = attackable.
    std::function<bool()> playerAttackable;
    // attackerX/Z is the attacker's position, used for Java's
    // LivingEntity.takeKnockback direction on the player.
    std::function<void(float, int, double, double)> hurtPlayer;
    // Java EndermanEntity.isPlayerStaring extras: carved-pumpkin helmet
    // check and the player.canSee(mob) raycast. Both empty = pumpkin never
    // worn / always visible (graceful degradation).
    std::function<bool()> playerWearingPumpkin;
    std::function<bool()> playerWearingGoldArmor;
    // playerHeldItems: {main-hand, off-hand} item identifiers of the
    // nearest player ("" = empty hand), for TemptGoal food checks.
    // Empty optional = no targetable player (spectator).
    std::function<std::optional<std::array<std::string, 2>>()>
        playerHeldItems;
    // PiglinBrain: visible dropped gold ingots are wanted items. The
    // server owns item removal and barter loot generation; entity AI only
    // steers toward the nearest candidate and requests one-item pickup.
    std::function<std::optional<PiglinItemTarget>(
        ::world::Dimension, double, double, double, double)>
        nearestPiglinGold;
    std::function<bool(::world::Dimension, int)> pickupPiglinGold;
    std::function<std::optional<PiglinMobTarget>(
        ::world::Dimension, double, double, double, double)>
        nearestZombifiedPiglin;
    std::function<std::optional<PiglinMobTarget>(
        ::world::Dimension, double, double, double, double)>
        nearestPiglinHoglin;
    std::function<std::optional<Math::Vec3d>(double, double, double, double)>
        nearestPiglinRepellent;
    std::function<void(int, ::world::Dimension, double, double, double)>
        completePiglinBarter;
    std::function<void(int, const std::string&)> syncEntityVariant;
    std::function<bool(const Math::Vec3d&, const Math::Vec3d&)>
        hasLineOfSight;
    // Iron-golem hooks (Java IronGolemEntity.attackMob): nearestHostile
    // returns the closest Category::Monster entity within maxDistance of
    // (x,y,z) — feet position + entity id; damageEntity deals `amount`
    // damage to a hostile entity id. Both empty = no golem combat.
    std::function<std::optional<std::pair<int, Math::Vec3d>>(
        double, double, double, double)> nearestHostile;
    std::function<void(int, float)> damageEntity;
    // Villager POI job claiming (Java VillagerEntity brain WORK activity):
    // villagerNeedsJob reports whether the entity is unemployed; findJobSite
    // scans for the nearest unclaimed job-site block; claimJobSite marks it
    // and assigns the profession server-side.
    std::function<bool(int)> villagerNeedsJob;
    std::function<std::optional<Math::Vec3d>(double, double, double, double)>
        findJobSite;
    std::function<bool(int, const Math::Vec3d&)> claimJobSite;
    // Java DoorInteractGoal/OpenDoorsTask: sets a wooden door's "open"
    // state on both halves (iron doors excluded). Returns false when the
    // block at (x,y,z) is not a wooden door.
    std::function<bool(int, int, int, bool)> setDoorOpen;

    // Hostile-mob hooks (Java MobEntity.attack / CreeperEntity.explode /
    // ranged goals / potion throws). All run server-side only — clients
    // never simulate hostile AI for server-owned entities.
    // explode mirrors Explosion ctor: creepers call with power 3.
    std::function<void(double, double, double, float)> explode;
    // shootProjectile queues a mob-fired projectile (Java
    // MonsterEntity/ProjectileUtil). The server instantiates the entity
    // described by the shot on its next advanceAnimalsToNow.
    struct ProjectileShot {
        int typeId = 0;
        double x = 0.0, y = 0.0, z = 0.0;
        double vx = 0.0, vy = 0.0, vz = 0.0;
        float damage = 0.0f;                 // direct-hit damage (arrows)
        int effectId = -1;                   // effect::Id on hit, -1 none
        int effectAmplifier = 0;
        int effectDurationTicks = 0;
        std::int32_t ownerId = -1;           // shooter entity id (kill credit)
        ::world::Dimension dimension = ::world::Dimension::Overworld;
    };
    std::function<void(const ProjectileShot&)> shootProjectile;
    // applyPlayerEffect: status effect on the player from a mob attack
    // (stray arrow slowness, cave spider poison, husk hunger, phantom
    // hunger, wither skeleton wither). id/amplifier/durationTicks mirror
    // effect::ActiveEffect.
    std::function<void(int, int, int)> applyPlayerEffect;
    // splashPotion: Java WitchEntity.throwPotion — lobs a splash potion
    // of the given potionType ("minecraft:harming", ...) from (x,y,z)
    // with the given velocity in the shooter's dimension; the server
    // flies it as a potion projectile and applies the splash on landing.
    std::function<void(double, double, double, double, double, double,
                       const std::string&, ::world::Dimension)>
        splashPotion;
    // Projectile-hit extras (Java PersistentProjectileEntity punch /
    // ignite / per-group damage). animalGroup returns the victim's
    // enchantment::MobGroup as int (0=default 1=undead 2=arthropod
    // 3=aquatic); impulseAnimal/impulsePlayer apply the punch
    // knockback velocity; ignite* set burn ticks on the victim;
    // returnProjectileItem delivers a thrown trident's carried stack
    // back to its owner (loyalty -> inventory, otherwise world drop).
    std::function<int(std::int32_t)> animalGroup;
    std::function<void(std::int32_t, double, double, double)> impulseAnimal;
    std::function<void(double, double, double)> impulsePlayer;
    std::function<void(int)> ignitePlayer;
    std::function<void(std::int32_t, int)> igniteAnimal;
    std::function<void(std::int32_t, const inventory::ItemStack&, int,
                       double, double, double)> returnProjectileItem;
    // exposedToDaylight: true when the position is in the Overworld,
    // it's daytime, and no opaque block sits above (Java
    // Entity.isAffectedByDaylight). Drives zombie/skeleton burning.
    std::function<bool(double, double, double)> exposedToDaylight;
    // Java World.isDay / Entity.isTouchingWater for DrownedEntity's
    // method_7012 target predicate: drowned only aggro players at night
    // or while the player is touching water. Both empty = always day /
    // never wet (drowned would never aggro — impls must provide them).
    std::function<bool()> isDaytime;
    std::function<bool()> playerTouchingWater;
    // Projectile entity hits (Java ProjectileEntity.onEntityHit ->
    // damageEntity): animalInBox returns the id of a living animal in
    // the shooter's dimension whose bounding box intersects `box`
    // (-1 = none, excludeId skipped); damageAnimal deals `amount`
    // damage to that animal from the impact point — dragon hits route
    // through the phase brain like melee. Empty = no mob hits.
    std::function<std::int32_t(const Math::Box&, std::int32_t)> animalInBox;
    std::function<bool(std::int32_t, float, double, double, double)>
        damageAnimal;
};

} // namespace entity::ai
