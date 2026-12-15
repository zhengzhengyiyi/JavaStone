#pragma once

#include "network/listener/ServerPlayPacketListener.h"
#include "network/packet/ChatMessageC2SPacket.h"
#include "network/packet/KeepAliveC2SPacket.h"
#include "network/packet/PlayerMoveC2SPacket.h"
#include "network/packet/RequestChunksC2SPacket.h"
#include "network/packet/PlayerActionC2SPacket.h"
#include "network/packet/PlayerInteractBlockC2CPacket.h"
#include "network/packet/PlayerInteractItemC2SPacket.h"
#include "network/packet/UpdateSelectedSlotC2SPacket.h"
#include "network/packet/ClientCommandC2SPacket.h"
#include "network/packet/PlayerInteractEntityC2SPacket.h"
#include "network/packet/SetInventorySlotC2SPacket.h"
#include "network/packet/SetChestSlotC2SPacket.h"
#include "network/packet/CloseContainerC2SPacket.h"
#include "network/packet/SetCraftingSlotC2SPacket.h"
#include "network/packet/CraftResultC2SPacket.h"
#include "network/packet/ClickWindowC2SPacket.h"
#include "network/packet/DropItemStackC2SPacket.h"
#include "network/packet/RenameItemC2SPacket.h"
#include "network/packet/BookUpdateC2SPacket.h"
#include "network/packet/AdvancementTabC2SPacket.h"
#include "network/packet/MerchantTradeC2SPacket.h"
#include "network/packet/SetEnchantingSlotC2SPacket.h"
#include "network/packet/EnchantItemC2SPacket.h"
#include "network/packet/TeleportConfirmC2SPacket.h"
#include "network/packet/VehicleMoveC2SPacket.h"
#include "network/packet/PlayerInputC2SPacket.h"
#include "network/packet/UpdatePlayerAbilitiesC2SPacket.h"
#include "network/Packet.h"
#include "inventory/ItemStack.h"
#include "server/command/CommandManager.h"

#include <functional>
#include <array>
#include <atomic>
#include <chrono>
#include <optional>
#include <string>

namespace server::network {

/**
 * Server-side play network handler
 * Mirrors net.minecraft.server.network.ServerPlayNetworkHandler
 * - Receives packets from client
 * - Sends packets to client
 */
class ServerPlayNetworkHandler : public ::network::listener::ServerPlayPacketListener {
public:
    using SendPacketCallback = std::function<void(const ::network::Packet&)>;
    using PlayerPositionCallback = std::function<void(double, double, double, float, float, bool)>;
    using ChunkRequestCallback = std::function<void(double, double, int)>;
    using PlayerActionCallback = std::function<void(const ::network::packet::c2s::play::PlayerActionC2SPacket&)>;
    using BlockInteractCallback = std::function<void(const ::network::packet::c2s::play::PlayerInteractBlockC2CPacket&, int)>;
    using ItemUseCallback = std::function<void(const ::network::packet::c2s::play::PlayerInteractItemC2SPacket&)>;
    using SelectedSlotCallback = std::function<void(int)>;
    using InventorySlotCallback = std::function<void(int, const inventory::ItemStack&)>;
    using ChestSlotCallback = std::function<void(int, const inventory::ItemStack&)>;
    using CraftingSlotCallback = std::function<void(int, const inventory::ItemStack&)>;
    using CraftResultCallback = std::function<void(const inventory::ItemStack&, const std::string& recipeId)>;
    // Java ClickWindowC2SPacket -> ServerPlayNetworkHandler.onClickWindow:
    // (syncId, slot, button, actionType ordinal). The expected post-click
    // stack in the packet is validated inside IntegratedServer.
    using ClickWindowCallback = std::function<void(int, int, int, int)>;
    using CloseContainerCallback = std::function<void()>;
    using DropItemStackCallback = std::function<void(const inventory::ItemStack&)>;
    using RenameItemCallback = std::function<void(const std::string&)>;
    // Java ServerPlayNetworkHandler -> player.attack(entity): the server
    // computes cooldown progress, damage, crits and knockback itself.
    using EntityAttackCallback = std::function<bool(int)>;
    // (entityId, hand, type) — hand is the Java Hand ordinal
    // (0=main, 1=off); type is PlayerInteractEntityC2SPacket's
    // InteractionType ordinal (0=INTERACT, 1=ATTACK, 2=INTERACT_AT).
    using EntityInteractCallback = std::function<void(int, int, int)>;
    using MerchantTradeCallback = std::function<void(int, int)>;
    using SetEnchantingSlotCallback = std::function<void(int, const inventory::ItemStack&)>;
    using EnchantItemCallback = std::function<void(int)>;
    // Java BookUpdateC2SPacket -> written/writable book mutation. Args:
    // edited stack, signed flag, hand (0 main / 1 off), player name.
    using BookUpdateCallback = std::function<void(const inventory::ItemStack&, bool, int, const std::string&)>;
    using RespawnCallback = std::function<void()>;
    // Java ClientCommandC2SPacket START_FALL_FLYING -> LivingEntity flag 7.
    using FallFlyingCallback = std::function<void()>;
    // Private-protocol ELYTRA_WALL_HIT: client-computed FLY_INTO_WALL
    // damage (Java computes it in LivingEntity.travel, which the server
    // never runs for players). mountJumpHeight = damage * 1000.
    using ElytraWallHitCallback = std::function<void(float)>;
    using TeleportConfirmCallback = std::function<void(std::int32_t)>;
    // Java AdvancementTabC2SPacket -> ServerPlayNetworkHandler.
    // onAdvancementTab: openedTab + tabId ("" for CLOSED_SCREEN).
    using AdvancementTabCallback = std::function<void(bool, const std::string&)>;
    // Java VehicleMoveC2SPacket / BoatPaddleStateC2SPacket /
    // PlayerInputC2SPacket while riding.
    using VehicleMoveCallback = std::function<void(double, double, double, float, float)>;
    using BoatPaddleCallback = std::function<void(bool, bool)>;
    using PlayerInputCallback = std::function<void(float, float, bool, bool)>;
    // Java UpdatePlayerAbilitiesC2SPacket -> onPlayerAbilities: the flying
    // flag byte (bit 1). Server clamps it against allowFlying.
    using AbilitiesCallback = std::function<void(bool)>;

    explicit ServerPlayNetworkHandler(SendPacketCallback sendPacket);

    // Incoming: dispatch a decoded client->server packet to the right
    // listener method. Used by both the in-memory bridge and the real socket
    // transport.
    void handlePacket(const ::network::Packet& packet);
    void handlePacket(std::unique_ptr<::network::Packet> packet);

    void onChatMessage(const ::network::packet::c2s::play::ChatMessageC2SPacket& packet) override;
    void onPlayerMove(const ::network::packet::c2s::play::PlayerMoveC2SPacket& packet) override;
    void onRequestChunks(const ::network::packet::c2s::play::RequestChunksC2SPacket& packet) override;
    void onPlayerAction(const ::network::packet::c2s::play::PlayerActionC2SPacket& packet) override;
    void onPlayerInteractBlock(const ::network::packet::c2s::play::PlayerInteractBlockC2CPacket& packet) override;
    void onPlayerInteractItem(const ::network::packet::c2s::play::PlayerInteractItemC2SPacket& packet);
    void onUpdateSelectedSlot(const ::network::packet::c2s::play::UpdateSelectedSlotC2SPacket& packet) override;
    void onClientCommand(const ::network::packet::c2s::play::ClientCommandC2SPacket& packet) override;
    void onPlayerInteractEntity(const ::network::packet::c2s::play::PlayerInteractEntityC2SPacket& packet) override;
    void onTeleportConfirm(const ::network::packet::c2s::play::TeleportConfirmC2SPacket& packet) override;
    void onSetInventorySlot(const ::network::packet::c2s::play::SetInventorySlotC2SPacket& packet);
    void onSetChestSlot(const ::network::packet::c2s::play::SetChestSlotC2SPacket& packet);
    void onSetCraftingSlot(const ::network::packet::c2s::play::SetCraftingSlotC2SPacket& packet);
    void onCraftResult(const ::network::packet::c2s::play::CraftResultC2SPacket& packet);
    void onClickWindow(const ::network::packet::c2s::play::ClickWindowC2SPacket& packet);
    void onCloseContainer(const ::network::packet::c2s::play::CloseContainerC2SPacket& packet);
    void onDropItemStack(const ::network::packet::c2s::play::DropItemStackC2SPacket& packet);
    void onRenameItem(const ::network::packet::c2s::play::RenameItemC2SPacket& packet);
    void onMerchantTrade(const ::network::packet::c2s::play::MerchantTradeC2SPacket& packet);
    void onSetEnchantingSlot(const ::network::packet::c2s::play::SetEnchantingSlotC2SPacket& packet);
    void onEnchantItem(const ::network::packet::c2s::play::EnchantItemC2SPacket& packet);
    void onBookUpdate(const ::network::packet::c2s::play::BookUpdateC2SPacket& packet);
    void onAdvancementTab(const ::network::packet::c2s::play::AdvancementTabC2SPacket& packet);
    void onVehicleMove(const ::network::packet::c2s::play::VehicleMoveC2SPacket& packet) override;
    void onBoatPaddleState(const ::network::packet::c2s::play::BoatPaddleStateC2SPacket& packet) override;
    void onPlayerInput(const ::network::packet::c2s::play::PlayerInputC2SPacket& packet) override;
    void onUpdatePlayerAbilities(const ::network::packet::c2s::play::UpdatePlayerAbilitiesC2SPacket& packet);
    void onKeepAlive(const ::network::packet::c2s::play::KeepAliveC2SPacket& packet) override;
    void onDisconnected(const std::string& reason) override;

    // Outgoing: send messages to client
    void sendChatMessage(const std::string& message);
    void setPlayerName(std::string playerName);
    const std::string& playerName() const { return playerName_; }
    void setGameModeId(int gameModeId);
    int gameModeId() const { return gameModeId_; }
    // ClientCommandC2SPacket START/STOP_SPRINTING state — read by
    // IntegratedServer's hunger tick for movement exhaustion.
    bool isSprinting() const { return sprinting_; }

    // Send any packet to client
    void sendPacket(std::shared_ptr<::network::Packet> packet);

    // Set command source (player position, world seed, biome lookup)
    void setCommandSource(const server::command::CommandSource& source);
    void setPlayerPositionCallback(PlayerPositionCallback callback);
    void setChunkRequestCallback(ChunkRequestCallback callback);
    void setPlayerActionCallback(PlayerActionCallback callback);
    void setBlockInteractCallback(BlockInteractCallback callback);
    void setItemUseCallback(ItemUseCallback callback);
    void setSelectedSlotCallback(SelectedSlotCallback callback);
    void setInventorySlotCallback(InventorySlotCallback callback);
    void setChestSlotCallback(ChestSlotCallback callback);
    void setCraftingSlotCallback(CraftingSlotCallback callback);
    void setCraftResultCallback(CraftResultCallback callback);
    void setClickWindowCallback(ClickWindowCallback callback);
    void setCloseContainerCallback(CloseContainerCallback callback);
    void setDropItemStackCallback(DropItemStackCallback callback);
    void setRenameItemCallback(RenameItemCallback callback);
    void setEntityAttackCallback(EntityAttackCallback callback);
    void setEntityInteractCallback(EntityInteractCallback callback);
    void setMerchantTradeCallback(MerchantTradeCallback callback);
    void setSetEnchantingSlotCallback(SetEnchantingSlotCallback callback);
    void setEnchantItemCallback(EnchantItemCallback callback);
    void setBookUpdateCallback(BookUpdateCallback callback);
    void setRespawnCallback(RespawnCallback callback);
    void setFallFlyingCallback(FallFlyingCallback callback);
    void setElytraWallHitCallback(ElytraWallHitCallback callback);
    void setTeleportConfirmCallback(TeleportConfirmCallback callback);
    void setAdvancementTabCallback(AdvancementTabCallback callback);
    void setVehicleMoveCallback(VehicleMoveCallback callback);
    void setBoatPaddleCallback(BoatPaddleCallback callback);
    void setPlayerInputCallback(PlayerInputCallback callback);
    // Java sneak -> BoatEntity.interact returns false and the client
    // dismounts; the server mirrors it via START_SNEAKING while riding.
    void setSneakCallback(std::function<void(bool)> callback);
    void setAbilitiesCallback(AbilitiesCallback callback);
    // Fired whenever the effective game mode changes (/gamemode or
    // setGameModeId) so IntegratedServer can keep saveGameMode_ in sync —
    // damage/gamemode checks read it, not this handler's gameModeId_.
    void setGameModeChangedCallback(std::function<void(int)> callback);

private:
    SendPacketCallback sendPacket_;
    server::command::CommandManager commandManager_;
    server::command::CommandSource commandSource_;
    std::string playerName_ = "Player";
    PlayerPositionCallback playerPositionCallback_;
    ChunkRequestCallback chunkRequestCallback_;
    PlayerActionCallback playerActionCallback_;
    BlockInteractCallback blockInteractCallback_;
    ItemUseCallback itemUseCallback_;
    SelectedSlotCallback selectedSlotCallback_;
    InventorySlotCallback inventorySlotCallback_;
    ChestSlotCallback chestSlotCallback_;
    CraftingSlotCallback craftingSlotCallback_;
    CraftResultCallback craftResultCallback_;
    ClickWindowCallback clickWindowCallback_;
    CloseContainerCallback closeContainerCallback_;
    DropItemStackCallback dropItemStackCallback_;
    RenameItemCallback renameItemCallback_;
    EntityAttackCallback entityAttackCallback_;
    EntityInteractCallback entityInteractCallback_;
    MerchantTradeCallback merchantTradeCallback_;
    SetEnchantingSlotCallback setEnchantingSlotCallback_;
    EnchantItemCallback enchantItemCallback_;
    BookUpdateCallback bookUpdateCallback_;
    AdvancementTabCallback advancementTabCallback_;
    VehicleMoveCallback vehicleMoveCallback_;
    BoatPaddleCallback boatPaddleCallback_;
    PlayerInputCallback playerInputCallback_;
    std::function<void(bool)> sneakCallback_;
    RespawnCallback respawnCallback_;
    FallFlyingCallback fallFlyingCallback_;
    ElytraWallHitCallback elytraWallHitCallback_;
    TeleportConfirmCallback teleportConfirmCallback_;
    std::function<void(int)> gameModeChangedCallback_;
    AbilitiesCallback abilitiesCallback_;
    double playerX_ = 0.0;
    double playerY_ = 0.0;
    double playerZ_ = 0.0;
    float playerYaw_ = 0.0f;
    float playerPitch_ = 0.0f;
    bool hasPlayerPosition_ = false;
    int gameModeId_ = 0;
    bool sneaking_ = false;
    // Written on the packet-dispatch thread, read by the animal/vitals
    // thread — atomic to avoid a data race.
    std::atomic<bool> sprinting_{false};
    bool onGround_ = false;
    double fallDistance_ = 0.0;
    std::chrono::steady_clock::time_point lastAttackTime_{};
    bool hasAttacked_ = false;
    int selectedSlot_ = 0;
    std::optional<std::array<int, 3>> breakingPos_;
};

} // namespace server::network
