#pragma once

#include "inventory/ItemStack.h"
#include "network/packet/PlayerActionC2SPacket.h"
#include "util/math/BlockPos.h"
#include "util/math/Direction.h"

#include <functional>
#include <memory>
#include <optional>
#include <string>

namespace client { class ClientPlayerEntity; }
namespace client::network { class ClientPlayNetworkHandler; }
namespace inventory { class PlayerInventory; }
namespace network { class Packet; struct WorldSnapshot; }

namespace client::network {

/**
 * Port of Java's net.minecraft.client.network.ClientPlayerInteractionManager
 * plus the MinecraftClient.doItemUse/doAttack input actions that drive it.
 *
 * Owns every player-initiated world interaction: item use (eat, buckets,
 * bow), block breaking, and entity attacks. The in-game screen only forwards
 * raw input here — it never sends interaction packets itself.
 *
 * World/render state the manager cannot own (entity lists, chunk readiness,
 * snapshot replacement, block prediction) is injected as callbacks, mirroring
 * how Java's manager reaches through client.world/client.player.
 */
class ClientPlayerInteractionManager {
public:
    // Port of Java's util.hit.BlockHitResult fields needed on the wire.
    struct BlockHitResult {
        Math::BlockPos pos;
        Math::Direction side = Math::Direction::DOWN;
        float hitX = 0.5f;
        float hitY = 0.5f;
        float hitZ = 0.5f;
    };
    // Port of Java's util.hit.EntityHitResult for ATTACK/INTERACT
    // interactions — the screen's entity picker resolves the entity to its
    // network id and reports the world-space hit point plus the entity's
    // origin so INTERACT_AT can send the click position relative to it
    // (Java PlayerInteractEntityC2SPacket.hitPos = hit - entity.pos).
    struct EntityHitResult {
        int entityId = -1;
        double distance = 0.0;
        double hitX = 0.0, hitY = 0.0, hitZ = 0.0;
        double entityX = 0.0, entityY = 0.0, entityZ = 0.0;
    };

    ClientPlayerInteractionManager(
        ClientPlayerEntity& player,
        std::shared_ptr<inventory::PlayerInventory> inventory);

    // --- Wiring (called once by the owning in-game screen) ---
    void setSendPacket(std::function<void(std::shared_ptr<::network::Packet>)> fn);
    // Java client.world — the snapshot is replaced on rechunk/dimension
    // change, so it is provided per call rather than captured.
    void setWorldSnapshot(
        std::function<std::shared_ptr<::network::WorldSnapshot>()> fn);
    void setGameModeProvider(std::function<std::string()> fn);
    // Java client-side block prediction (screen writes the local snapshot).
    void setPredictBlock(std::function<void(int, int, int, std::uint16_t)> fn);
    // Java GameRenderer.updateTargetedEntity's entity half: pick the nearest
    // attackable entity within reach, or nullopt. Implemented by the screen,
    // which owns the entity lists.
    void setEntityPicker(
        std::function<std::optional<EntityHitResult>(double reach)> fn);
    // Fired with the entity id each time the local player attacks an entity
    // (Java's attack attribution for kill/damage stats).
    void setOnEntityAttack(std::function<void(int entityId)> fn) {
        onEntityAttack_ = std::move(fn);
    }
    // Java ClientPlayerEntity.openEditBookScreen: right-clicking a
    // writable_book opens the BookEditScreen for that hand. Wired by the
    // in-game screen, which owns openScreen.
    void setBookEditorOpener(
        std::function<void(const inventory::ItemStack&, int hand)> fn) {
        bookEditorOpener_ = std::move(fn);
    }
    // Java FireworkItem.useOnBlock: right-clicking a block with a rocket
    // lobs it skyward — the screen spawns the rising/burst visual since
    // the item behaviour is otherwise server-authoritative.
    void setFireworkLauncher(
        std::function<void(double x, double y, double z,
                           const inventory::ItemStack& stack)> fn) {
        fireworkLauncher_ = std::move(fn);
    }

    // --- Input actions (Java MinecraftClient.doItemUse / doAttack) ---
    void doItemUse();
    void doAttack();
    // Button releases: RELEASE_USE_ITEM stops eating/drinking; releasing the
    // attack button cancels an in-progress block break (Java cancelBlockBreaking).
    void onUseReleased();
    void onAttackReleased();

    // Java MinecraftClient keyDrop / keySwapHands: PlayerActionC2SPacket
    // DROP_ITEM / DROP_ALL_ITEMS (Ctrl) and SWAP_HELD_ITEMS.
    void dropSelectedItem(bool dropAll);
    void swapHeldItems();

    // Java ClientPlayerInteractionManager.tick — runs every client tick:
    // auto-syncs the selected hotbar slot and advances block breaking.
    // uiOpen mirrors the screen's "a GUI has the cursor" state; attackHeld is
    // the raw left mouse button for hold-to-attack.
    void tick(bool uiOpen, bool attackHeld);

    // Java syncSelectedSlot — sends UpdateSelectedSlotC2SPacket when the
    // hotbar selection changed since the last sync.
    void syncSelectedSlot();
    std::shared_ptr<inventory::PlayerInventory> inventory() const { return inventory_; }

    // Java Entity.raycast equivalent — block picking used by interactions and
    // by the screen's selection-outline render.
    std::optional<BlockHitResult> raycastBlock(double maxDistance) const;

    // Java getReachDistance / hasExtendedReach equivalents.
    double getReachDistance() const;
    double getEntityReachDistance() const;

    // Render-facing state (Java isBreakingBlock / currentBreakingPos /
    // currentBreakingProgress).
    bool isBreakingBlock() const { return breakingBlock_; }
    const std::optional<Math::BlockPos>& currentBreakingPos() const {
        return currentBreakingPos_;
    }
    double blockBreakingProgress() const { return curBlockDamage_; }

private:
    void interactItem(int hand);
    void interactBlock(int hand, const BlockHitResult& hit);
    // Java interactEntityAtLocation + interactEntity: sends INTERACT_AT
    // (with the click position relative to the entity) then INTERACT.
    void interactEntity(int hand, const EntityHitResult& target);
    void attackEntity(const EntityHitResult& target);
    // Picks the entity target and attacks it only when it is closer than
    // the block hit — Java GameRenderer's crosshairTarget comparison.
    bool attackEntityIfCloserThanBlock();
    void attackBlock(const Math::BlockPos& pos, Math::Direction side);
    void updateBlockBreakingProgress();
    void cancelBlockBreaking();
    void sendHandSwing(int hand);
    // StatType.MINED recording: blockId variant for sites that already know
    // the broken block, pos variant resolves it through the world snapshot.
    void recordMinedBlockId(std::uint16_t blockId);
    void recordMinedAt(const Math::BlockPos& pos);
    void sendBlockAction(
        ::network::packet::c2s::play::PlayerActionC2SPacket::Action action,
        const Math::BlockPos& pos, Math::Direction side);

    // Java game-mode checks (GameMode.isCreative/isSurvivalLike/etc).
    bool isCreative() const;
    bool isAdventure() const;
    bool isSpectator() const;

    ClientPlayerEntity& player_;
    std::shared_ptr<inventory::PlayerInventory> inventory_;

    std::function<void(std::shared_ptr<::network::Packet>)> sendPacket_;
    std::function<std::shared_ptr<::network::WorldSnapshot>()> snapshotProvider_;
    std::function<std::string()> gameModeProvider_;
    std::function<void(int, int, int, std::uint16_t)> predictBlock_;
    std::function<std::optional<EntityHitResult>(double)> entityPicker_;
    std::function<void(int)> onEntityAttack_;
    std::function<void(const inventory::ItemStack&, int)> bookEditorOpener_;
    std::function<void(double, double, double, const inventory::ItemStack&)>
        fireworkLauncher_;

    // Java fields: currentBreakingPos / currentBreakingProgress /
    // breakingBlock / lastSelectedSlot.
    std::optional<Math::BlockPos> currentBreakingPos_;
    Math::Direction currentBreakingSide_ = Math::Direction::DOWN;
    double curBlockDamage_ = 0.0;
    bool breakingBlock_ = false;
    int lastSelectedSlot_ = 0;

    // Hold-to-attack repeat (~6 attacks/second, like holding the key in Java).
    double attackRepeatProgress_ = 0.0;
};

} // namespace client::network
