#include "client/network/ClientPlayerInteractionManager.h"

#include "block/Blocks.h"
#include "client/ClientPlayerEntity.h"
#include "client/StatusEffects.h"
#include "effect/StatusEffect.h"
#include "enchantment/Enchantment.h"
#include "inventory/ItemRegistry.h"
#include "inventory/PlayerInventory.h"
#include "item/Item.h"
#include "item/ToolItem.h"
#include "network/Packets.h"
#include "network/packet/HandSwingC2SPacket.h"
#include "network/packet/PlayerInteractBlockC2CPacket.h"
#include "network/packet/PlayerInteractEntityC2SPacket.h"
#include "network/packet/PlayerInteractItemC2SPacket.h"
#include "network/packet/UpdateSelectedSlotC2SPacket.h"
#include "stat/Stats.h"
#include "util/Logger.h"
#include "util/math/Box.h"
#include "world/WorldGenSettings.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <unordered_set>

namespace client::network {
namespace {

// Approximation of Java's client-side itemStack.use() prediction for the
// MP packet flow: items whose use() can succeed "in air" — food and
// drinkables, buckets, bows, throwables and item GUIs. doItemUse uses the
// real prediction result to decide whether the off hand gets tried, so a
// usable off-hand item only matters when the main hand's use() fails.
bool itemMayUseInAir(int itemId) {
    const inventory::ItemDefinition* def = inventory::ItemRegistry::byId(itemId);
    if (!def) return false;
    if (const item::Item* it = inventory::ItemRegistry::itemForId(itemId)) {
        if (it->isFood() || it->getMaxUseTime() > 0) return true;
        // ArmorItem.use equips/swaps — always succeeds server-side.
        if (it->getArmorSlot() >= 0) return true;
    }
    static const std::unordered_set<std::string> kAirUsable = {
        "minecraft:bucket", "minecraft:water_bucket", "minecraft:lava_bucket",
        "minecraft:milk_bucket", "minecraft:pufferfish_bucket",
        "minecraft:salmon_bucket", "minecraft:cod_bucket",
        "minecraft:tropical_fish_bucket", "minecraft:powder_snow_bucket",
        "minecraft:bow", "minecraft:crossbow", "minecraft:fishing_rod",
        "minecraft:shield", "minecraft:trident",
        "minecraft:carrot_on_a_stick", "minecraft:warped_fungus_on_a_stick",
        "minecraft:spyglass", "minecraft:ender_eye",
        "minecraft:snowball", "minecraft:egg", "minecraft:ender_pearl",
        "minecraft:experience_bottle", "minecraft:splash_potion",
        "minecraft:lingering_potion", "minecraft:potion", "minecraft:honey_bottle",
        "minecraft:book", "minecraft:written_book", "minecraft:writable_book",
        "minecraft:filled_map"
    };
    return kAirUsable.count(def->identifier) != 0;
}

// Java FireworkItem: useOnBlock always succeeds on a block click (rocket
// lobbed skyward) and use() only succeeds while fall flying — both gate
// the doItemUse hand-iteration the same way.
bool isFireworkRocketItem(int itemId) {
    const inventory::ItemDefinition* def = inventory::ItemRegistry::byId(itemId);
    return def && def->identifier == "minecraft:firework_rocket";
}

// Items entities actually respond to on right-click (Java AnimalEntity.
// interact / VillagerEntity.interact): food for breeding/feeding and
// buckets. Used to predict whether the entity interact "succeeded" so
// doItemUse stops like vanilla instead of also firing interactItem.
bool itemMayInteractEntity(int itemId) {
    const item::Item* it = inventory::ItemRegistry::itemForId(itemId);
    if (it && it->isFood()) return true;
    const inventory::ItemDefinition* def = inventory::ItemRegistry::byId(itemId);
    if (!def) return false;
    static const std::unordered_set<std::string> kEntityUsable = {
        "minecraft:bucket", "minecraft:water_bucket", "minecraft:lava_bucket",
        "minecraft:milk_bucket", "minecraft:pufferfish_bucket",
        "minecraft:salmon_bucket", "minecraft:cod_bucket",
        "minecraft:tropical_fish_bucket", "minecraft:powder_snow_bucket",
        "minecraft:name_tag", "minecraft:shears",
        // Java AbstractHorseEntity.interactMob: saddle + horse armor.
        "minecraft:saddle"
    };
    if (kEntityUsable.count(def->identifier) != 0) return true;
    // *_horse_armor items equip on horses (Java HorseArmorItem).
    const std::string& id = def->identifier;
    return id.size() > 12 &&
           id.compare(id.size() - 12, 12, "_horse_armor") == 0;
}

// Client-side approximation of Java Block.activate(): blocks whose
// activation consumes the click so the item-use path should not also run.
// Resolved from the block name because the port has no per-block activate().
bool blockMayActivate(const std::string& blockName) {
    static const std::unordered_set<std::string> interactiveBlocks = {
        "minecraft:chest", "minecraft:trapped_chest", "minecraft:ender_chest",
        "minecraft:barrel", "minecraft:furnace", "minecraft:blast_furnace",
        "minecraft:smoker", "minecraft:hopper", "minecraft:dispenser",
        "minecraft:dropper", "minecraft:crafting_table",
        "minecraft:enchanting_table", "minecraft:anvil",
        "minecraft:grindstone", "minecraft:stonecutter",
        "minecraft:cartography_table", "minecraft:loom",
        "minecraft:smithing_table", "minecraft:bed",
        "minecraft:beacon", "minecraft:brewing_stand",
        "minecraft:note_block", "minecraft:jukebox",
        "minecraft:campfire", "minecraft:sweet_berry_bush",
        "minecraft:cake", "minecraft:composter", "minecraft:daylight_detector",
        "minecraft:flower_pot", "minecraft:bee_nest", "minecraft:beehive",
        "minecraft:bell",
        "minecraft:respawn_anchor"
    };
    const bool isDoorLike = blockName.size() > 14 &&
        (blockName.find("_door") != std::string::npos ||
         blockName.find("trapdoor") != std::string::npos ||
         blockName.find("fence_gate") != std::string::npos ||
         blockName == "minecraft:button" || blockName == "minecraft:lever" ||
         blockName == "minecraft:stone_button" || blockName == "minecraft:oak_button" ||
         blockName.find("_button") != std::string::npos);
    return interactiveBlocks.count(blockName) != 0 || isDoorLike;
}

// Eye position used for reach/distance comparisons (Java getCameraPosVec).
struct EyePos { double x, y, z; };

EyePos eyePosition(const ClientPlayerEntity& player) {
    const Math::Box bounds = player.getBoundingBox();
    return {(bounds.x1 + bounds.x2) * 0.5,
            bounds.y1 + player.getStandingEyeHeight(),
            (bounds.z1 + bounds.z2) * 0.5};
}

// Euclidean distance from the eyes to a block hit point.
double distanceToBlockHit(const EyePos& eye, const ClientPlayerInteractionManager::BlockHitResult& hit) {
    const double dx = (hit.pos.getX() + hit.hitX) - eye.x;
    const double dy = (hit.pos.getY() + hit.hitY) - eye.y;
    const double dz = (hit.pos.getZ() + hit.hitZ) - eye.z;
    return std::sqrt(dx * dx + dy * dy + dz * dz);
}

} // namespace

ClientPlayerInteractionManager::ClientPlayerInteractionManager(
    ClientPlayerEntity& player,
    std::shared_ptr<inventory::PlayerInventory> inventory)
    : player_(player), inventory_(std::move(inventory)) {}

void ClientPlayerInteractionManager::setSendPacket(
    std::function<void(std::shared_ptr<::network::Packet>)> fn) {
    sendPacket_ = std::move(fn);
}

void ClientPlayerInteractionManager::setWorldSnapshot(
    std::function<std::shared_ptr<::network::WorldSnapshot>()> fn) {
    snapshotProvider_ = std::move(fn);
}

void ClientPlayerInteractionManager::setGameModeProvider(
    std::function<std::string()> fn) {
    gameModeProvider_ = std::move(fn);
}

void ClientPlayerInteractionManager::setPredictBlock(
    std::function<void(int, int, int, std::uint16_t)> fn) {
    // Java debug worlds reject every World.setBlockState — the client
    // must not predict breaks/placements the server will never confirm.
    predictBlock_ = [fn = std::move(fn)](int x, int y, int z,
                                       std::uint16_t state) {
        if (!::world::activeIsDebugWorld()) fn(x, y, z, state);
    };
}

void ClientPlayerInteractionManager::setEntityPicker(
    std::function<std::optional<EntityHitResult>(double)> fn) {
    entityPicker_ = std::move(fn);
}

bool ClientPlayerInteractionManager::isCreative() const {
    return gameModeProvider_ && gameModeProvider_() == "creative";
}

bool ClientPlayerInteractionManager::isAdventure() const {
    return gameModeProvider_ && gameModeProvider_() == "adventure";
}

bool ClientPlayerInteractionManager::isSpectator() const {
    return gameModeProvider_ && gameModeProvider_() == "spectator";
}

// Java ClientPlayerInteractionManager.getReachDistance.
double ClientPlayerInteractionManager::getReachDistance() const {
    return isCreative() ? 5.0 : 4.5;
}

// Java GameRenderer.updateTargetedEntity: creative gets extended reach
// (hasExtendedReach -> 6.0); survival/adventure entity hits beyond 3.0 are
// discarded, so the effective entity range is 3.0 there.
double ClientPlayerInteractionManager::getEntityReachDistance() const {
    return isCreative() ? 6.0 : 3.0;
}

// Java ClientPlayerInteractionManager.syncSelectedSlot — diffed so the
// packet only goes out when the hotbar selection actually changed.
void ClientPlayerInteractionManager::syncSelectedSlot() {
    if (!sendPacket_ || !inventory_) return;
    const int slot = inventory_->getSelectedSlot();
    if (slot != lastSelectedSlot_) {
        lastSelectedSlot_ = slot;
        // Weapon swap restarts the attack-charge meter: the HUD indicator
        // shows the new weapon charging and the first hit is uncharged
        // (server resets its clock on UpdateSelectedSlotC2SPacket too).
        player_.noteAttack();
        auto packet = std::make_shared<
            ::network::packet::c2s::play::UpdateSelectedSlotC2SPacket>();
        packet->selectedSlot = slot;
        sendPacket_(packet);
    }
}

void ClientPlayerInteractionManager::sendHandSwing(int hand) {
    // Java LivingEntity.swingHand: the arm animation is local and every
    // caller here is a successful use/interact/attack, so start it here —
    // callers that already swung (doAttack) just reset the same 8 ticks.
    player_.swingHand();
    if (!sendPacket_) return;
    auto packet = std::make_shared<
        ::network::packet::c2s::play::HandSwingC2SPacket>();
    packet->hand = hand;
    sendPacket_(packet);
}

void ClientPlayerInteractionManager::sendBlockAction(
    ::network::packet::c2s::play::PlayerActionC2SPacket::Action action,
    const Math::BlockPos& pos, Math::Direction side) {
    if (!sendPacket_) return;
    auto packet = std::make_shared<
        ::network::packet::c2s::play::PlayerActionC2SPacket>();
    packet->action = action;
    packet->blockX = pos.getX();
    packet->blockY = pos.getY();
    packet->blockZ = pos.getZ();
    packet->direction = static_cast<int>(side);
    // ::util::Logger::info("Dig", "action=" + std::to_string(static_cast<int>(action)) +
    //                      " pos=(" + std::to_string(pos.getX()) + "," +
    //                      std::to_string(pos.getY()) + "," + std::to_string(pos.getZ()) +
    //                      ") side=" + std::to_string(static_cast<int>(side)) +
    //                      " gameMode=" + (gameModeProvider_ ? gameModeProvider_() : ""));
    sendPacket_(packet);
}

// Java MinecraftClient.doItemUse: iterate hands (main, then off) until one
// interaction succeeds. Block interaction is tried first per hand; item use
// in air follows when the hand holds a usable item.
void ClientPlayerInteractionManager::doItemUse() {
    if (isSpectator() || !inventory_) return;
    const auto snapshot = snapshotProvider_ ? snapshotProvider_()
                                            : std::shared_ptr<::network::WorldSnapshot>();
    if (!snapshot) return;

    const auto hit = raycastBlock(getReachDistance());
    // Java GameRenderer.updateTargetedEntity picks ONE crosshair target:
    // the entity hit only counts when closer than the block hit.
    std::optional<EntityHitResult> entityHit;
    if (entityPicker_) {
        entityHit = entityPicker_(getEntityReachDistance());
        if (entityHit) {
            const double blockDistance = hit
                ? distanceToBlockHit(eyePosition(player_), *hit)
                : std::numeric_limits<double>::infinity();
            if (entityHit->distance > blockDistance) entityHit.reset();
        }
    }
    const int selectedSlot = inventory_->getSelectedSlot();
    inventory::ItemStack mainStack = inventory_->getStack(selectedSlot);
    inventory::ItemStack offStack = inventory_->getSlotByIndex(
        inventory::PlayerInventory::OFFHAND_INDEX);
    const bool hasAnyItem = !mainStack.isEmpty() || !offStack.isEmpty();
    // Java interactBlock: sneaking while holding any item skips block
    // activation, so food/buckets still work on chests.
    const bool sneaking = player_.isSneaking();

    // Does the targeted block consume the click via activate()? Resolved
    // once — Java evaluates the same BlockHitResult for every hand tried.
    bool blockActivates = false;
    if (hit && !(sneaking && hasAnyItem)) {
        const int blx = hit->pos.getX() - snapshot->originX;
        const int blz = hit->pos.getZ() - snapshot->originZ;
        if (blx >= 0 && blz >= 0 && blx < snapshot->width && blz < snapshot->depth &&
            hit->pos.getY() >= snapshot->minY &&
            hit->pos.getY() < snapshot->minY + snapshot->height) {
            blockActivates = blockMayActivate(block::Blocks::fromRawId(
                snapshot->getBlock(blx, hit->pos.getY(), blz)).name);
        }
    }

    // Java doItemUse iterates hands (main, then off) until one interaction
    // succeeds — a usable off-hand item works even when the main hand holds
    // something inert. HandSwing is sent after the interaction packet,
    // matching vanilla's swingHand-on-success order.
    for (int hand = 0; hand < 2; ++hand) {
        inventory::ItemStack& stack = hand == 0 ? mainStack : offStack;
        if (entityHit) {
            // Java doItemUse ENTITY case: interactEntityAtLocation then
            // interactEntity for this hand. The server stays authoritative;
            // the item check approximates the client-side interact()
            // prediction that decides whether to keep iterating.
            interactEntity(hand, *entityHit);
            if (!stack.isEmpty() && itemMayInteractEntity(stack.item)) {
                sendHandSwing(hand);
                return;
            }
            if (stack.isEmpty()) continue;
        }
        // Java's crosshairTarget is a single hit: an entity target replaces
        // the block target, so block interact/placement never runs then.
        if (hit && !entityHit) {
            // Java's interactBlock: the server runs the item's useOnBlock
            // authoritatively. Sent even with an empty hand — doors,
            // trapdoors, fence gates and chests respond to bare-handed
            // clicks server-side.
            interactBlock(hand, *hit);
            if (blockActivates) {
                sendHandSwing(hand);
                return;
            }
        }
        if (stack.isEmpty()) continue;

        // Client-side prediction for block placement only; item behaviour
        // (buckets, food) is server-authoritative.
        if (hit && !entityHit) {
            const Math::BlockPos target = hit->pos.offset(hit->side);
            const int localX = target.getX() - snapshot->originX;
            const int localZ = target.getZ() - snapshot->originZ;
            const bool insideSnapshot = localX >= 0 && localZ >= 0 &&
                localX < snapshot->width && localZ < snapshot->depth &&
                target.getY() >= snapshot->minY &&
                target.getY() < snapshot->minY + snapshot->height;
            const Math::Box placementBounds(target);
            const bool intersectsPlayer =
                placementBounds.intersects(player_.getBoundingBox());
            const auto placeBlockId = inventory::blockIdForItem(stack.item);
            const std::uint16_t targetId =
                snapshot->getBlock(localX, target.getY(), localZ);
            // Java canReplace(): air variants (air/cave_air/void_air) and
            // fluids are replaceable — predict the placement.
            const bool targetAir =
                block::Blocks::isPlacementReplaceable(targetId);
            // Beds occupy two cells with facing/part state; the server
            // resolves the real placement, so don't predict a single block.
            const bool isBedItem = [&] {
                const auto* def = inventory::ItemRegistry::byId(stack.item);
                return def && def->block && def->block->size() >= 4 &&
                    def->block->compare(def->block->size() - 4, 4, "_bed") == 0;
            }();
            // Debug worlds reject every server-side write (Java
            // World.setBlockState), so don't predict or consume — the
            // server will never confirm the placement.
            if (insideSnapshot && !intersectsPlayer && placeBlockId && targetAir &&
                !isBedItem && !isAdventure() &&
                !::world::activeIsDebugWorld()) {
                // Java StatType.USED counts successful item uses, including
                // block placement.
                if (const auto* def = inventory::ItemRegistry::byId(stack.item))
                    stat::record("used", def->identifier);
                if (predictBlock_) {
                    predictBlock_(target.getX(), target.getY(), target.getZ(),
                                  *placeBlockId);
                }
                // Creative mode does not consume blocks, like Java.
                if (!isCreative()) {
                    if (stack.count > 1) {
                        --stack.count;
                    } else {
                        stack = inventory::ItemStack();
                    }
                    if (hand == 0) {
                        inventory_->setStack(selectedSlot, stack);
                    } else {
                        inventory_->setSlotByIndex(
                            inventory::PlayerInventory::OFFHAND_INDEX, stack);
                    }
                }
                sendHandSwing(hand);
                return;
            }
        }

        // Java FireworkItem.useOnBlock always succeeds on a block click,
        // so doItemUse never reaches use() for it — the rocket is lobbed
        // (predicted visual) instead of firing the interact-item packet.
        if (hit && !entityHit && isFireworkRocketItem(stack.item)) {
            if (fireworkLauncher_) {
                fireworkLauncher_(hit->pos.getX() + hit->hitX,
                                  hit->pos.getY() + hit->hitY,
                                  hit->pos.getZ() + hit->hitZ, stack);
            }
            sendHandSwing(hand);
            return;
        }

        // Item use — eating, emptying/filling buckets, drawing a bow, item
        // GUIs (Java's PlayerInteractItemC2SPacket).
        interactItem(hand);
        // Probable use() success → stop, like Java's doItemUse. A rocket
        // only "uses" while gliding (FireworkItem.use -> isFallFlying).
        if (itemMayUseInAir(stack.item) ||
            (isFireworkRocketItem(stack.item) && player_.isFallFlying())) {
            sendHandSwing(hand);
            return;
        }
    }
}

// Java ClientPlayerInteractionManager.interactItem — sends
// PlayerInteractItemC2SPacket for the given hand.
void ClientPlayerInteractionManager::interactItem(int hand) {
    // Java StatType.USED: item use attempts count toward the held item.
    inventory::ItemStack heldStack;
    if (inventory_) {
        heldStack = hand == 0
            ? inventory_->getMainHandStack()
            : inventory_->getSlotByIndex(inventory::PlayerInventory::OFFHAND_INDEX);
        if (!heldStack.isEmpty()) {
            if (const auto* def = inventory::ItemRegistry::byId(heldStack.item)) {
                stat::record("used", def->identifier);
            }
        }
    }
    // Java WritableBookItem.use -> openEditBookScreen: the client opens
    // the editor locally for writable_book (written_book waits for the
    // server's OpenWrittenBookS2CPacket instead).
    if (bookEditorOpener_ && !heldStack.isEmpty()) {
        if (const auto* def = inventory::ItemRegistry::byId(heldStack.item)) {
            if (def->identifier == "minecraft:writable_book")
                bookEditorOpener_(heldStack, hand);
        }
    }
    if (!sendPacket_) return;
    auto packet = std::make_shared<
        ::network::packet::c2s::play::PlayerInteractItemC2SPacket>();
    packet->hand = hand;
    sendPacket_(packet);
    // Java FireworkItem.use while isFallFlying: the server consumes the
    // rocket; predict the elytra boost + trail/burst particles locally.
    if (!heldStack.isEmpty() && player_.isFallFlying() &&
        isFireworkRocketItem(heldStack.item)) {
        player_.useFireworkRocket(heldStack);
    }
}

// Java ClientPlayerInteractionManager.interactBlock — sends
// PlayerInteractBlockC2CPacket for the given hand and hit.
void ClientPlayerInteractionManager::interactBlock(int hand,
                                                 const BlockHitResult& hit) {
    if (!sendPacket_) return;
    auto packet = std::make_shared<
        ::network::packet::c2s::play::PlayerInteractBlockC2CPacket>();
    packet->hand = hand;
    packet->blockX = hit.pos.getX();
    packet->blockY = hit.pos.getY();
    packet->blockZ = hit.pos.getZ();
    packet->face = static_cast<int>(hit.side);
    packet->hitX = hit.hitX;
    packet->hitY = hit.hitY;
    packet->hitZ = hit.hitZ;
    sendPacket_(packet);
}

// Java interactEntityAtLocation + interactEntity: INTERACT_AT carries the
// hit position relative to the entity origin, INTERACT is the plain use.
// Vanilla only sends INTERACT when its local interactAt prediction fails;
// the client has no local entity-use simulation, so both go out — servers
// treat INTERACT_AT as interact() anyway when no at-location handler exists.
void ClientPlayerInteractionManager::interactEntity(int hand,
                                                  const EntityHitResult& target) {
    if (!sendPacket_) return;
    // ::util::Logger::info("[Boat] client interactEntity id=" +
    //     std::to_string(target.entityId) + " hand=" + std::to_string(hand));
    syncSelectedSlot();
    auto at = std::make_shared<
        ::network::packet::c2s::play::PlayerInteractEntityC2SPacket>();
    at->entityId = target.entityId;
    at->type = ::network::packet::c2s::play::PlayerInteractEntityC2SPacket::InteractionType::INTERACT_AT;
    at->hand = hand;
    at->hitPosX = static_cast<float>(target.hitX - target.entityX);
    at->hitPosY = static_cast<float>(target.hitY - target.entityY);
    at->hitPosZ = static_cast<float>(target.hitZ - target.entityZ);
    at->sneaking = player_.isSneaking();
    sendPacket_(at);
    auto interact = std::make_shared<
        ::network::packet::c2s::play::PlayerInteractEntityC2SPacket>();
    interact->entityId = target.entityId;
    interact->type = ::network::packet::c2s::play::PlayerInteractEntityC2SPacket::InteractionType::INTERACT;
    interact->hand = hand;
    interact->sneaking = player_.isSneaking();
    sendPacket_(interact);
}

// Java ClientPlayerInteractionManager.attackEntity.
void ClientPlayerInteractionManager::attackEntity(const EntityHitResult& target) {
    if (onEntityAttack_) onEntityAttack_(target.entityId);
    // Java PlayerEntity.attack -> resetLastAttackedTicks: restart the
    // client-side attack-charge meter for the HUD indicator.
    player_.noteAttack();
    sendHandSwing(0);
    auto attack = std::make_shared<
        ::network::packet::c2s::play::PlayerInteractEntityC2SPacket>();
    attack->entityId = target.entityId;
    attack->type = ::network::packet::c2s::play::PlayerInteractEntityC2SPacket::InteractionType::ATTACK;
    attack->sneaking = player_.isSneaking();
    if (sendPacket_) sendPacket_(attack);
}

// Java MinecraftClient.doAttack: the entity target only counts when it is
// closer than the block hit (GameRenderer's crosshairTarget comparison).
bool ClientPlayerInteractionManager::attackEntityIfCloserThanBlock() {
    if (!entityPicker_) return false;
    const auto entityHit = entityPicker_(getEntityReachDistance());
    if (!entityHit) return false;

    const auto blockHit = raycastBlock(getReachDistance());
    const double blockDistance = blockHit
        ? distanceToBlockHit(eyePosition(player_), *blockHit)
        : std::numeric_limits<double>::infinity();
    if (entityHit->distance > blockDistance) return false;

    attackEntity(*entityHit);
    return true;
}

void ClientPlayerInteractionManager::doAttack() {
    if (isSpectator()) return;
    // Every left click restarts the charge meter for the HUD indicator —
    // hits, misses and block starts alike.
    player_.noteAttack();
    player_.swingHand();
    attackRepeatProgress_ = 0.0;
    if (attackEntityIfCloserThanBlock()) return;
    // Adventure mode attacks entities but cannot break blocks.
    if (isAdventure()) return;

    const auto hit = raycastBlock(getReachDistance());
    if (!hit) return;

    const auto snapshot = snapshotProvider_ ? snapshotProvider_()
                                            : std::shared_ptr<::network::WorldSnapshot>();
    if (snapshot) {
        // Nether portal cells are unbreakable by hand (Java: they only pop
        // when the obsidian frame breaks) — don't mine or predict.
        const int lx = hit->pos.getX() - snapshot->originX;
        const int lz = hit->pos.getZ() - snapshot->originZ;
        if (lx >= 0 && lz >= 0 && lx < snapshot->width && lz < snapshot->depth &&
            hit->pos.getY() >= snapshot->minY &&
            hit->pos.getY() < snapshot->minY + snapshot->height &&
            block::Blocks::fromRawId(
                snapshot->getBlock(lx, hit->pos.getY(), lz)).name ==
                "minecraft:nether_portal") {
            return;
        }
    }
    attackBlock(hit->pos, hit->side);
}

// Java ClientPlayerInteractionManager.attackBlock: START_DESTROY, and in
// creative the break resolves instantly client-side.
void ClientPlayerInteractionManager::attackBlock(const Math::BlockPos& pos,
                                                 Math::Direction side) {
    breakingBlock_ = true;
    currentBreakingPos_ = pos;
    currentBreakingSide_ = side;
    curBlockDamage_ = 0.0;
    sendHandSwing(0);
    sendBlockAction(
        ::network::packet::c2s::play::PlayerActionC2SPacket::Action::START_DESTROY_BLOCK,
        pos, side);
    if (isCreative()) {
        sendBlockAction(
            ::network::packet::c2s::play::PlayerActionC2SPacket::Action::STOP_DESTROY_BLOCK,
            pos, side);
        recordMinedAt(pos);
        if (predictBlock_) predictBlock_(pos.getX(), pos.getY(), pos.getZ(), 0);
        breakingBlock_ = false;
        currentBreakingPos_.reset();
        curBlockDamage_ = 0.0;
    }
}

// Java ClientPlayerInteractionManager.method_2902
// (updateBlockBreakingProgress): while the button stays held on the same
// block, accumulate break progress; a retarget aborts the break.
void ClientPlayerInteractionManager::updateBlockBreakingProgress() {
    if (!currentBreakingPos_ || !snapshotProvider_ || !inventory_) return;
    const auto snapshot = snapshotProvider_();
    if (!snapshot) return;

    const auto hit = raycastBlock(getReachDistance());
    const bool sameTarget = hit && hit->pos.getX() == currentBreakingPos_->getX() &&
        hit->pos.getY() == currentBreakingPos_->getY() &&
        hit->pos.getZ() == currentBreakingPos_->getZ();
    if (!sameTarget) {
        sendBlockAction(
            ::network::packet::c2s::play::PlayerActionC2SPacket::Action::ABORT_DESTROY_BLOCK,
            *currentBreakingPos_, currentBreakingSide_);
        currentBreakingPos_.reset();
        breakingBlock_ = false;
        curBlockDamage_ = 0.0;
        return;
    }

    const int localX = currentBreakingPos_->getX() - snapshot->originX;
    const int localZ = currentBreakingPos_->getZ() - snapshot->originZ;
    const std::uint16_t blockId =
        snapshot->getBlock(localX, currentBreakingPos_->getY(), localZ);
    const float hardness = block::Blocks::getHardness(static_cast<block::BlockId>(blockId));
    const block::BlockDefinition& definition = block::Blocks::fromRawId(blockId);
    const inventory::ItemStack heldItem = inventory_->getMainHandStack();
    const item::Item* heldTool = inventory::ItemRegistry::itemForId(heldItem.item);
    // Java PlayerEntity.getBlockBreakingSpeed: tool speed, then EFFICIENCY
    // adds level^2+1 when the tool is effective (f > 1), /5 in water
    // unless AQUA_AFFINITY, /5 while airborne.
    float blockBreakingSpeed =
        heldTool ? heldTool->getMiningSpeed(definition) : 1.0f;
    if (blockBreakingSpeed > 1.0f && !heldItem.isEmpty()) {
        const int efficiency =
            enchantment::effectiveLevel(heldItem, enchantment::EFFICIENCY);
        if (efficiency > 0) blockBreakingSpeed += efficiency * efficiency + 1;
    }
    // Java PlayerEntity.getBlockBreakingSpeed status modifiers: HASTE
    // multiplies by 1 + 0.2*(amp+1); MINING_FATIGUE by the per-level
    // table {0.3, 0.09, 0.0027, 8.1e-4}.
    {
        // Java StatusEffectUtil.getHasteAmplifier: max of HASTE and
        // CONDUIT_POWER amplifiers — conduit power counts as haste.
        const int hasteAmp = std::max(
            ::client::StatusEffects::amplifier(effect::Id::HASTE),
            ::client::StatusEffects::amplifier(effect::Id::CONDUIT_POWER));
        const int fatigueAmp =
            ::client::StatusEffects::amplifier(effect::Id::MINING_FATIGUE);
        if (hasteAmp >= 0)
            blockBreakingSpeed *= 1.0f + 0.2f * (hasteAmp + 1);
        if (fatigueAmp >= 0) {
            static const float kFatigue[] = {0.3f, 0.09f, 0.0027f, 8.1e-4f};
            blockBreakingSpeed *= kFatigue[std::min(fatigueAmp, 3)];
        }
    }
    // Java: isInFluid(WATER) && !hasAquaAffinity -> /5. Aqua affinity is
    // checked on the armor (helmet) like EnchantmentHelper.getEquipmentLevel.
    bool aquaAffinity = false;
    if (inventory_) {
        for (const auto& stack : inventory_->armor) {
            if (enchantment::effectiveLevel(stack, enchantment::AQUA_AFFINITY) > 0) {
                aquaAffinity = true;
                break;
            }
        }
    }
    if (player_.isInWater() && !aquaAffinity) blockBreakingSpeed /= 5.0f;
    if (!player_.isOnGround()) blockBreakingSpeed /= 5.0f;
    // Java PlayerEntity.isUsingEffectiveTool: Material.canBreakByHand() or the
    // held stack being effective on the block chooses the 30/100 divisor.
    const bool effectiveTool = item::blockCanBreakByHand(definition) ||
        (heldTool && heldTool->isEffectiveOn(definition));
    if (hardness < 0.0f) {
        curBlockDamage_ = 0.0;
    } else if (hardness == 0.0f) {
        sendBlockAction(
            ::network::packet::c2s::play::PlayerActionC2SPacket::Action::STOP_DESTROY_BLOCK,
            *currentBreakingPos_, currentBreakingSide_);
        recordMinedBlockId(blockId);
        if (predictBlock_) {
            predictBlock_(currentBreakingPos_->getX(), currentBreakingPos_->getY(),
                          currentBreakingPos_->getZ(), 0);
        }
        currentBreakingPos_.reset();
        breakingBlock_ = false;
        curBlockDamage_ = 0.0;
    } else {
        // Java Block.calcBlockBreakingDelta: speed / hardness / (30|100).
        curBlockDamage_ += static_cast<double>(blockBreakingSpeed) / hardness /
            (effectiveTool ? 30.0 : 100.0);
        if (curBlockDamage_ >= 1.0) {
            sendBlockAction(
                ::network::packet::c2s::play::PlayerActionC2SPacket::Action::STOP_DESTROY_BLOCK,
                *currentBreakingPos_, currentBreakingSide_);
            recordMinedBlockId(blockId);
            if (predictBlock_) {
                predictBlock_(currentBreakingPos_->getX(), currentBreakingPos_->getY(),
                              currentBreakingPos_->getZ(), 0);
            }
            currentBreakingPos_.reset();
            breakingBlock_ = false;
            curBlockDamage_ = 0.0;
        }
    }
}

// Java ClientPlayerInteractionManager.cancelBlockBreaking.
void ClientPlayerInteractionManager::cancelBlockBreaking() {
    if (!breakingBlock_ || !currentBreakingPos_) {
        breakingBlock_ = false;
        curBlockDamage_ = 0.0;
        return;
    }
    sendBlockAction(
        ::network::packet::c2s::play::PlayerActionC2SPacket::Action::ABORT_DESTROY_BLOCK,
        *currentBreakingPos_, currentBreakingSide_);
    currentBreakingPos_.reset();
    breakingBlock_ = false;
    curBlockDamage_ = 0.0;
}

void ClientPlayerInteractionManager::onUseReleased() {
    // Java ClientPlayerEntity.stopUsingItem: releasing the use button stops
    // item use (eating/drinking); the server ignores it when not using.
    sendBlockAction(
        ::network::packet::c2s::play::PlayerActionC2SPacket::Action::RELEASE_USE_ITEM,
        Math::BlockPos(0, 0, 0), Math::Direction::DOWN);
}

void ClientPlayerInteractionManager::onAttackReleased() {
    cancelBlockBreaking();
}

// Java ClientPlayerEntity.dropSelectedItem: remove one (or the whole stack
// with Ctrl) from the held hotbar slot and let the server spawn the item
// entity; the slot sync confirms the local prediction.
void ClientPlayerInteractionManager::dropSelectedItem(bool dropAll) {
    if (isSpectator() || !inventory_) return;
    using Action = ::network::packet::c2s::play::PlayerActionC2SPacket::Action;
    sendBlockAction(dropAll ? Action::DROP_ALL_ITEMS : Action::DROP_ITEM,
                    Math::BlockPos(0, 0, 0), Math::Direction::DOWN);
    const int slot = inventory_->getSelectedSlot();
    if (slot < 0 || slot >= inventory::PlayerInventory::HOTBAR_SIZE) return;
    inventory::ItemStack stack = inventory_->getSlotByIndex(slot);
    if (stack.isEmpty()) return;
    const int dropped = dropAll ? stack.count : 1;
    // Java StatType.DROPPED counts items, not stacks.
    if (const auto* def = inventory::ItemRegistry::byId(stack.item)) {
        stat::record("dropped", def->identifier, dropped);
    }
    stack.count -= dropped;
    if (stack.count <= 0) stack = inventory::ItemStack();
    inventory_->setSlotByIndex(slot, stack);
}

// Java keySwapHands: PlayerActionC2SPacket SWAP_HELD_ITEMS; the server
// swaps main-hand and off-hand and the inventory sync confirms it.
void ClientPlayerInteractionManager::swapHeldItems() {
    if (isSpectator()) return;
    // F-key hand swap re-equips the main hand — restart the attack-charge
    // meter so the indicator shows the new weapon charging (server resets
    // its clock on SWAP_HELD_ITEMS too).
    player_.noteAttack();
    sendBlockAction(
        ::network::packet::c2s::play::PlayerActionC2SPacket::Action::SWAP_HELD_ITEMS,
        Math::BlockPos(0, 0, 0), Math::Direction::DOWN);
}

// Java ClientPlayerInteractionManager.tick + MinecraftClient's hold-to-
// attack repeat: while the attack button is held, re-attack ~6 times a
// second; block breaking keeps progressing through breakingBlock_.
void ClientPlayerInteractionManager::tick(bool uiOpen, bool attackHeld) {
    syncSelectedSlot();

    if (!uiOpen && attackHeld && !isSpectator()) {
        attackRepeatProgress_ += 0.3;
        if (attackRepeatProgress_ >= 1.0) {
            attackRepeatProgress_ -= 1.0;
            player_.swingHand();
            attackEntityIfCloserThanBlock();
        }
    } else {
        attackRepeatProgress_ = 0.0;
    }

    if (uiOpen && breakingBlock_) {
        cancelBlockBreaking();
    } else if (!uiOpen && breakingBlock_) {
        updateBlockBreakingProgress();
    }
}

// Java Entity.raycast — DDA block pick from the eye along the view vector.
// Fluids and air-family blocks have no collision shape, so they are skipped.
std::optional<ClientPlayerInteractionManager::BlockHitResult>
ClientPlayerInteractionManager::raycastBlock(double maxDistance) const {
    const auto snapshot = snapshotProvider_ ? snapshotProvider_()
                                            : std::shared_ptr<::network::WorldSnapshot>();
    if (!snapshot || maxDistance < 0.0) return std::nullopt;

    const Math::Box playerBounds = player_.getBoundingBox();
    const double startX = (playerBounds.x1 + playerBounds.x2) * 0.5;
    const double startY = playerBounds.y1 + player_.getStandingEyeHeight();
    const double startZ = (playerBounds.z1 + playerBounds.z2) * 0.5;

    const double yawRad = player_.getYaw() * (M_PI / 180.0);
    const double pitchRad = player_.getPitch() * (M_PI / 180.0);
    double dirX = -std::sin(yawRad) * std::cos(pitchRad);
    double dirY = -std::sin(pitchRad);
    double dirZ = std::cos(yawRad) * std::cos(pitchRad);

    const double length = std::sqrt(dirX * dirX + dirY * dirY + dirZ * dirZ);
    if (length == 0.0) return std::nullopt;
    dirX /= length;
    dirY /= length;
    dirZ /= length;

    int blockX = static_cast<int>(std::floor(startX));
    int blockY = static_cast<int>(std::floor(startY));
    int blockZ = static_cast<int>(std::floor(startZ));
    const int stepX = (dirX > 0.0) - (dirX < 0.0);
    const int stepY = (dirY > 0.0) - (dirY < 0.0);
    const int stepZ = (dirZ > 0.0) - (dirZ < 0.0);
    const double deltaX = stepX == 0 ? INFINITY : std::abs(1.0 / dirX);
    const double deltaY = stepY == 0 ? INFINITY : std::abs(1.0 / dirY);
    const double deltaZ = stepZ == 0 ? INFINITY : std::abs(1.0 / dirZ);
    double nextX = stepX > 0 ? (blockX + 1.0 - startX) * deltaX :
                   stepX < 0 ? (startX - blockX) * deltaX : INFINITY;
    double nextY = stepY > 0 ? (blockY + 1.0 - startY) * deltaY :
                   stepY < 0 ? (startY - blockY) * deltaY : INFINITY;
    double nextZ = stepZ > 0 ? (blockZ + 1.0 - startZ) * deltaZ :
                   stepZ < 0 ? (startZ - blockZ) * deltaZ : INFINITY;

    double distance = 0.0;
    Math::Direction enteredSide = Math::Direction::DOWN;
    while (distance <= maxDistance) {
        const int localX = blockX - snapshot->originX;
        const int localZ = blockZ - snapshot->originZ;
        const std::uint16_t hitId =
            snapshot->getBlock(localX, blockY, localZ);
        const auto& hitDef = block::Blocks::fromRawId(hitId);
        const bool airFamily = hitDef.name == "minecraft:air" ||
            hitDef.name == "minecraft:cave_air" ||
            hitDef.name == "minecraft:void_air";
        if (hitId != 0 && !hitDef.fluid && !airFamily) {
            const auto* shapes = &block::Blocks::collisionShapes(hitId);
            if (!shapes->empty()) {
                // Java rayTraceBlock: intersect the ray with the block's
                // voxel shapes; a cell whose shapes are missed does not
                // register a hit and the DDA continues.
                double bestT = std::numeric_limits<double>::infinity();
                Math::Direction bestSide = enteredSide;
                bool found = false;
                const double origin[3] = {startX, startY, startZ};
                const double dir[3] = {dirX, dirY, dirZ};
                for (const auto& s : *shapes) {
                    const double bMin[3] = {static_cast<double>(blockX) + s[0],
                                            static_cast<double>(blockY) + s[1],
                                            static_cast<double>(blockZ) + s[2]};
                    const double bMax[3] = {static_cast<double>(blockX) + s[3],
                                            static_cast<double>(blockY) + s[4],
                                            static_cast<double>(blockZ) + s[5]};
                    double tEnter = -std::numeric_limits<double>::infinity();
                    double tExit = std::numeric_limits<double>::infinity();
                    int enterAxis = -1;
                    bool enterLow = false;
                    bool ok = true;
                    for (int a = 0; a < 3 && ok; ++a) {
                        if (std::abs(dir[a]) < 1e-12) {
                            if (origin[a] < bMin[a] || origin[a] > bMax[a])
                                ok = false;
                            continue;
                        }
                        double ta = (bMin[a] - origin[a]) / dir[a];
                        double tb = (bMax[a] - origin[a]) / dir[a];
                        const bool lowFirst = ta < tb;
                        if (!lowFirst) std::swap(ta, tb);
                        if (ta > tEnter) {
                            tEnter = ta;
                            enterAxis = a;
                            enterLow = lowFirst;
                        }
                        if (tb < tExit) tExit = tb;
                        if (tEnter > tExit) ok = false;
                    }
                    if (ok && tExit >= 0.0 && tEnter <= tExit &&
                        tEnter <= maxDistance && tEnter < bestT) {
                        bestT = std::max(tEnter, 0.0);
                        // Entry through the low bound hits the negative-axis
                        // face (west/down/north), matching the DDA's
                        // enteredSide convention.
                        if (enterAxis == 0)
                            bestSide = enterLow ? Math::Direction::WEST
                                                : Math::Direction::EAST;
                        else if (enterAxis == 1)
                            bestSide = enterLow ? Math::Direction::DOWN
                                                : Math::Direction::UP;
                        else
                            bestSide = enterLow ? Math::Direction::NORTH
                                                : Math::Direction::SOUTH;
                        found = true;
                    }
                }
                if (found) {
                    const float hitX = static_cast<float>(std::clamp(
                        startX + dirX * bestT - blockX, 0.0, 1.0));
                    const float hitY = static_cast<float>(std::clamp(
                        startY + dirY * bestT - blockY, 0.0, 1.0));
                    const float hitZ = static_cast<float>(std::clamp(
                        startZ + dirZ * bestT - blockZ, 0.0, 1.0));
                    return BlockHitResult{Math::BlockPos(blockX, blockY, blockZ),
                                          bestSide, hitX, hitY, hitZ};
                }
            } else {
                const float hitX = static_cast<float>(
                    std::clamp(startX + dirX * distance - blockX, 0.0, 1.0));
                const float hitY = static_cast<float>(
                    std::clamp(startY + dirY * distance - blockY, 0.0, 1.0));
                const float hitZ = static_cast<float>(
                    std::clamp(startZ + dirZ * distance - blockZ, 0.0, 1.0));
                return BlockHitResult{Math::BlockPos(blockX, blockY, blockZ),
                                      enteredSide, hitX, hitY, hitZ};
            }
        }

        if (nextX <= nextY && nextX <= nextZ) {
            distance = nextX;
            if (distance > maxDistance) break;
            blockX += stepX;
            nextX += deltaX;
            enteredSide = stepX > 0 ? Math::Direction::WEST : Math::Direction::EAST;
        } else if (nextY <= nextZ) {
            distance = nextY;
            if (distance > maxDistance) break;
            blockY += stepY;
            nextY += deltaY;
            enteredSide = stepY > 0 ? Math::Direction::DOWN : Math::Direction::UP;
        } else {
            distance = nextZ;
            if (distance > maxDistance) break;
            blockZ += stepZ;
            nextZ += deltaZ;
            enteredSide = stepZ > 0 ? Math::Direction::NORTH : Math::Direction::SOUTH;
        }
    }
    return std::nullopt;
}

void ClientPlayerInteractionManager::recordMinedBlockId(std::uint16_t blockId) {
    stat::record("mined", block::Blocks::fromRawId(blockId).name);
}

void ClientPlayerInteractionManager::recordMinedAt(const Math::BlockPos& pos) {
    const auto snapshot = snapshotProvider_ ? snapshotProvider_() : nullptr;
    if (!snapshot) return;
    const int localX = pos.getX() - snapshot->originX;
    const int localZ = pos.getZ() - snapshot->originZ;
    if (localX < 0 || localZ < 0 || localX >= snapshot->width ||
        localZ >= snapshot->depth || pos.getY() < snapshot->minY ||
        pos.getY() >= snapshot->minY + snapshot->height) {
        return;
    }
    recordMinedBlockId(snapshot->getBlock(localX, pos.getY(), localZ));
}

} // namespace client::network
