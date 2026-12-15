#include "server/network/ServerPlayNetworkHandler.h"
#include "util/Logger.h"
#include "network/packet/ChatMessageS2CPacket.h"
#include "network/packet/SetEnchantingSlotC2SPacket.h"
#include "network/packet/EnchantItemC2SPacket.h"
#include "network/packet/BookUpdateC2SPacket.h"
#include "network/packet/PlayerPositionLookS2CPacket.h"
#include "network/packet/GameStateChangeS2CPacket.h"
#include "inventory/PlayerInventory.h"
#include "world/ChunkDistance.h"
#include "util/math/Box.h"
#include <cmath>
#include <sstream>

namespace server::network {

ServerPlayNetworkHandler::ServerPlayNetworkHandler(SendPacketCallback sendPacket)
    : sendPacket_(std::move(sendPacket)) {
}

void ServerPlayNetworkHandler::handlePacket(const ::network::Packet& packet) {
    if (auto chatPacket = dynamic_cast<const ::network::packet::c2s::play::ChatMessageC2SPacket*>(&packet)) {
        onChatMessage(*chatPacket);
    } else if (auto movePacket = dynamic_cast<const ::network::packet::c2s::play::PlayerMoveC2SPacket*>(&packet)) {
        onPlayerMove(*movePacket);
    } else if (auto chunkRequest = dynamic_cast<const ::network::packet::c2s::play::RequestChunksC2SPacket*>(&packet)) {
        onRequestChunks(*chunkRequest);
    } else if (auto action = dynamic_cast<const ::network::packet::c2s::play::PlayerActionC2SPacket*>(&packet)) {
        onPlayerAction(*action);
    } else if (auto interact = dynamic_cast<const ::network::packet::c2s::play::PlayerInteractBlockC2CPacket*>(&packet)) {
        onPlayerInteractBlock(*interact);
    } else if (auto interactItem = dynamic_cast<const ::network::packet::c2s::play::PlayerInteractItemC2SPacket*>(&packet)) {
        onPlayerInteractItem(*interactItem);
    } else if (auto selectedSlot = dynamic_cast<const ::network::packet::c2s::play::UpdateSelectedSlotC2SPacket*>(&packet)) {
        onUpdateSelectedSlot(*selectedSlot);
    } else if (auto slotUpdate = dynamic_cast<const ::network::packet::c2s::play::SetInventorySlotC2SPacket*>(&packet)) {
        onSetInventorySlot(*slotUpdate);
    } else if (auto chestSlot = dynamic_cast<const ::network::packet::c2s::play::SetChestSlotC2SPacket*>(&packet)) {
        onSetChestSlot(*chestSlot);
    } else if (auto craftingSlot = dynamic_cast<const ::network::packet::c2s::play::SetCraftingSlotC2SPacket*>(&packet)) {
        onSetCraftingSlot(*craftingSlot);
    } else if (auto craftResult = dynamic_cast<const ::network::packet::c2s::play::CraftResultC2SPacket*>(&packet)) {
        onCraftResult(*craftResult);
    } else if (auto clickWindow = dynamic_cast<const ::network::packet::c2s::play::ClickWindowC2SPacket*>(&packet)) {
        onClickWindow(*clickWindow);
    } else if (auto closeContainer = dynamic_cast<const ::network::packet::c2s::play::CloseContainerC2SPacket*>(&packet)) {
        onCloseContainer(*closeContainer);
    } else if (auto dropStack = dynamic_cast<const ::network::packet::c2s::play::DropItemStackC2SPacket*>(&packet)) {
        onDropItemStack(*dropStack);
    } else if (auto renameItem = dynamic_cast<const ::network::packet::c2s::play::RenameItemC2SPacket*>(&packet)) {
        onRenameItem(*renameItem);
    } else if (auto merchantTrade = dynamic_cast<const ::network::packet::c2s::play::MerchantTradeC2SPacket*>(&packet)) {
        onMerchantTrade(*merchantTrade);
    } else if (auto enchSlot = dynamic_cast<const ::network::packet::c2s::play::SetEnchantingSlotC2SPacket*>(&packet)) {
        onSetEnchantingSlot(*enchSlot);
    } else if (auto enchantItem = dynamic_cast<const ::network::packet::c2s::play::EnchantItemC2SPacket*>(&packet)) {
        onEnchantItem(*enchantItem);
    } else if (auto bookUpdate = dynamic_cast<const ::network::packet::c2s::play::BookUpdateC2SPacket*>(&packet)) {
        onBookUpdate(*bookUpdate);
    } else if (auto advTab = dynamic_cast<const ::network::packet::c2s::play::AdvancementTabC2SPacket*>(&packet)) {
        onAdvancementTab(*advTab);
    } else if (auto command = dynamic_cast<const ::network::packet::c2s::play::ClientCommandC2SPacket*>(&packet)) {
        onClientCommand(*command);
    } else if (auto interactEntity = dynamic_cast<const ::network::packet::c2s::play::PlayerInteractEntityC2SPacket*>(&packet)) {
        onPlayerInteractEntity(*interactEntity);
    } else if (auto vehicleMove = dynamic_cast<const ::network::packet::c2s::play::VehicleMoveC2SPacket*>(&packet)) {
        onVehicleMove(*vehicleMove);
    } else if (auto paddle = dynamic_cast<const ::network::packet::c2s::play::BoatPaddleStateC2SPacket*>(&packet)) {
        onBoatPaddleState(*paddle);
    } else if (auto input = dynamic_cast<const ::network::packet::c2s::play::PlayerInputC2SPacket*>(&packet)) {
        onPlayerInput(*input);
    } else if (auto abilities = dynamic_cast<const ::network::packet::c2s::play::UpdatePlayerAbilitiesC2SPacket*>(&packet)) {
        onUpdatePlayerAbilities(*abilities);
    } else if (auto keepAlive = dynamic_cast<const ::network::packet::c2s::play::KeepAliveC2SPacket*>(&packet)) {
        onKeepAlive(*keepAlive);
    } else if (auto confirm = dynamic_cast<const ::network::packet::c2s::play::TeleportConfirmC2SPacket*>(&packet)) {
        onTeleportConfirm(*confirm);
    }
}

void ServerPlayNetworkHandler::onVehicleMove(
    const ::network::packet::c2s::play::VehicleMoveC2SPacket& p) {
    // Java ServerPlayNetworkHandler.onVehicleMove.
    if (vehicleMoveCallback_ &&
        std::isfinite(p.x) && std::isfinite(p.y) &&
        std::isfinite(p.z) &&
        std::isfinite(p.yaw) && std::isfinite(p.pitch)) {
        vehicleMoveCallback_(p.x, p.y, p.z, p.yaw, p.pitch);
    }
}

void ServerPlayNetworkHandler::onBoatPaddleState(
    const ::network::packet::c2s::play::BoatPaddleStateC2SPacket& p) {
    // Java ServerPlayNetworkHandler.onBoatPaddleState.
    if (boatPaddleCallback_) boatPaddleCallback_(p.leftPaddling, p.rightPaddling);
}

void ServerPlayNetworkHandler::onPlayerInput(
    const ::network::packet::c2s::play::PlayerInputC2SPacket& p) {
    // Java ServerPlayNetworkHandler.onPlayerInput.
    if (playerInputCallback_)
        playerInputCallback_(p.sideways, p.forward, p.jumping, p.sneaking);
}

void ServerPlayNetworkHandler::onUpdatePlayerAbilities(
    const ::network::packet::c2s::play::UpdatePlayerAbilitiesC2SPacket& p) {
    // Java ServerPlayNetworkHandler.onPlayerAbilities: only the flying
    // flag travels; the server clamps it against allowFlying.
    if (abilitiesCallback_) abilitiesCallback_(p.flying);
}

void ServerPlayNetworkHandler::onKeepAlive(
    const ::network::packet::c2s::play::KeepAliveC2SPacket& p) {
    // Client responded to a keep-alive; nothing to do for now.
    (void)p;
}

void ServerPlayNetworkHandler::handlePacket(std::unique_ptr<::network::Packet> packet) {
    if (packet) handlePacket(*packet);
}

void ServerPlayNetworkHandler::onChatMessage(const ::network::packet::c2s::play::ChatMessageC2SPacket& packet) {
    const std::string& message = packet.chatMessage;

    // Check if it's a command (starts with /)
    if (!message.empty() && message[0] == '/') {
        auto result = commandManager_.execute(message, commandSource_);
        if (result.gameModeId >= 0) {
            setGameModeId(result.gameModeId);
            ::network::packet::s2c::play::GameStateChangeS2CPacket gameModeChange;
            gameModeChange.reason = 3;
            gameModeChange.value = static_cast<float>(result.gameModeId);
            sendPacket_(gameModeChange);
        }

        // Send result back to client — Java commands without feedback
        // (e.g. /tellraw) return an empty message; don't echo a blank
        // chat line for those.
        if (!result.message.empty()) sendChatMessage(result.message);
    } else {
        sendChatMessage("<" + playerName_ + "> " + message);
    }
}

void ServerPlayNetworkHandler::onPlayerMove(const ::network::packet::c2s::play::PlayerMoveC2SPacket& packet) {
    const double previousY = playerY_;
    const double x = packet.getX(playerX_);
    const double y = packet.getY(playerY_);
    const double z = packet.getZ(playerZ_);
    const float yaw = packet.getYaw(playerYaw_);
    const float pitch = packet.getPitch(playerPitch_);
    const bool valid = std::isfinite(x) && std::isfinite(y) && std::isfinite(z) &&
                       std::isfinite(yaw) && std::isfinite(pitch) &&
                       std::abs(x) < 30000000.0 && std::abs(z) < 30000000.0 &&
                       y >= -2048.0 && y <= 4096.0;
    if (!valid) {
        if (hasPlayerPosition_) {
            ::network::packet::s2c::play::PlayerPositionLookS2CPacket correction;
            correction.x = playerX_;
            correction.y = playerY_;
            correction.z = playerZ_;
            correction.yaw = playerYaw_;
            correction.pitch = playerPitch_;
            sendPacket_(correction);
        }
        return;
    }

    playerX_ = x;
    playerY_ = y;
    playerZ_ = z;
    playerYaw_ = yaw;
    playerPitch_ = pitch;
    onGround_ = packet.isOnGround();
    if (onGround_) fallDistance_ = 0.0;
    else if (y < previousY) fallDistance_ += previousY - y;
    hasPlayerPosition_ = true;
    if (playerPositionCallback_) playerPositionCallback_(playerX_, playerY_, playerZ_, playerYaw_, playerPitch_, onGround_);
}

void ServerPlayNetworkHandler::onRequestChunks(
    const ::network::packet::c2s::play::RequestChunksC2SPacket& packet) {
    if (!std::isfinite(packet.x) || !std::isfinite(packet.z) ||
        std::abs(packet.x) >= 30000000.0 || std::abs(packet.z) >= 30000000.0) return;
    if (chunkRequestCallback_) {
        chunkRequestCallback_(packet.x, packet.z,
            world::ChunkDistance::clampClientViewDistance(packet.viewDistance));
    }
}

void ServerPlayNetworkHandler::onPlayerAction(
    const ::network::packet::c2s::play::PlayerActionC2SPacket& packet) {
    using Action = ::network::packet::c2s::play::PlayerActionC2SPacket::Action;
    if (!hasPlayerPosition_ || gameModeId_ == 3) return;

    // Non-positional actions (drop/swap/release) carry BlockPos.ORIGIN —
    // the block-distance check below only applies to destroy actions.
    // Adventure mode may drop, swap and release but not break blocks.
    switch (packet.action) {
    case Action::DROP_ALL_ITEMS:
    case Action::DROP_ITEM:
    case Action::SWAP_HELD_ITEMS:
    case Action::RELEASE_USE_ITEM:
        if (playerActionCallback_) playerActionCallback_(packet);
        return;
    default:
        break;
    }
    if (gameModeId_ == 2) return;

    const double dx = playerX_ - (packet.blockX + 0.5);
    const double dy = playerY_ - (packet.blockY + 0.5) + 1.5;
    const double dz = playerZ_ - (packet.blockZ + 0.5);
    if (dx * dx + dy * dy + dz * dz > 36.0) return;

    const std::array<int, 3> pos{packet.blockX, packet.blockY, packet.blockZ};
    if (packet.action == Action::START_DESTROY_BLOCK) {
        breakingPos_ = pos;
    } else if (packet.action == Action::ABORT_DESTROY_BLOCK) {
        if (breakingPos_ == pos) breakingPos_.reset();
    } else if (packet.action == Action::STOP_DESTROY_BLOCK && breakingPos_ == pos) {
        breakingPos_.reset();
        if (playerActionCallback_) playerActionCallback_(packet);
    } else if (packet.action == Action::RELEASE_USE_ITEM) {
        if (playerActionCallback_) playerActionCallback_(packet);
    }
}

void ServerPlayNetworkHandler::onPlayerInteractBlock(
    const ::network::packet::c2s::play::PlayerInteractBlockC2CPacket& packet) {
    if (!hasPlayerPosition_ || gameModeId_ == 2 || gameModeId_ == 3 ||
        packet.hand < 0 || packet.hand > 1 || packet.face < 0 || packet.face > 5) return;
    const double dx = playerX_ - (packet.blockX + 0.5);
    const double dy = playerY_ - (packet.blockY + 0.5) + 1.5;
    const double dz = playerZ_ - (packet.blockZ + 0.5);
    if (dx * dx + dy * dy + dz * dz >= 64.0) return;

    // Java has no player-bounds gate on interact: activation (doors,
    // chests, crafting tables, furnaces) must work even when the
    // face-adjacent cell overlaps the player. Placement collision is
    // enforced inside BlockItem::useOnBlock instead.
    if (blockInteractCallback_) blockInteractCallback_(packet, selectedSlot_);
}

void ServerPlayNetworkHandler::onUpdateSelectedSlot(
    const ::network::packet::c2s::play::UpdateSelectedSlotC2SPacket& packet) {
    if (packet.selectedSlot < 0 || packet.selectedSlot >= 9) return;
    selectedSlot_ = packet.selectedSlot;
    if (selectedSlotCallback_) selectedSlotCallback_(selectedSlot_);
}

void ServerPlayNetworkHandler::onSetInventorySlot(
    const ::network::packet::c2s::play::SetInventorySlotC2SPacket& packet) {
    // Java CreativeInventoryActionC2SPacket: slot < 0 drops the stack as
    // an item entity (creative mode only, like onCreativeInventoryAction).
    if (packet.slot == -1) {
        if (gameModeId_ == 1 && dropItemStackCallback_ &&
            !packet.stack.isEmpty() && packet.stack.count <= 64) {
            dropItemStackCallback_(packet.stack);
        }
        return;
    }
    if (packet.slot < 0 || packet.slot >= inventory::PlayerInventory::SLOT_COUNT) return;
    if (packet.stack.count < 0 || packet.stack.count > 64) return;
    if (packet.stack.item < 0 || packet.stack.count == 0) {
        if (packet.stack.count == 0) {
            if (inventorySlotCallback_) inventorySlotCallback_(packet.slot, inventory::ItemStack());
        }
        return;
    }
    if (inventorySlotCallback_) inventorySlotCallback_(packet.slot, packet.stack);
}

void ServerPlayNetworkHandler::onSetChestSlot(
    const ::network::packet::c2s::play::SetChestSlotC2SPacket& packet) {
    if (packet.slot < 0 || packet.slot >= 27) return;
    if (packet.stack.count < 0 || packet.stack.count > 64) return;
    if (packet.stack.item < 0) return;
    if (packet.stack.count == 0) {
        if (chestSlotCallback_) chestSlotCallback_(packet.slot, inventory::ItemStack());
        return;
    }
    if (chestSlotCallback_) chestSlotCallback_(packet.slot, packet.stack);
}

void ServerPlayNetworkHandler::onSetCraftingSlot(
    const ::network::packet::c2s::play::SetCraftingSlotC2SPacket& packet) {
    // Slots 0-8 are the crafting-table grid; 9-12 are the player
    // inventory's 2x2 crafting grid.
    if (packet.slot < 0 || packet.slot >= 13) return;
    if (packet.stack.count < 0 || packet.stack.count > 64) return;
    if (packet.stack.item < 0) return;
    if (packet.stack.count == 0) {
        if (craftingSlotCallback_) craftingSlotCallback_(packet.slot, inventory::ItemStack());
        return;
    }
    if (craftingSlotCallback_) craftingSlotCallback_(packet.slot, packet.stack);
}

void ServerPlayNetworkHandler::onCraftResult(
    const ::network::packet::c2s::play::CraftResultC2SPacket& packet) {
    if (packet.carried.count < 0 || packet.carried.count > 64) return;
    if (packet.carried.item < 0) return;
    if (craftResultCallback_) craftResultCallback_(packet.carried, packet.recipeId);
}

void ServerPlayNetworkHandler::onClickWindow(
    const ::network::packet::c2s::play::ClickWindowC2SPacket& packet) {
    // Java ServerPlayNetworkHandler.onClickWindow: sanity-checks then runs
    // currentScreenHandler.onSlotClick. IntegratedServer owns the handler.
    if (clickWindowCallback_) {
        clickWindowCallback_(packet.syncId, packet.slot, packet.button,
                             static_cast<int>(packet.actionType));
    }
}

void ServerPlayNetworkHandler::onCloseContainer(
    const ::network::packet::c2s::play::CloseContainerC2SPacket& packet) {
    (void)packet;
    if (closeContainerCallback_) closeContainerCallback_();
}

void ServerPlayNetworkHandler::onDropItemStack(
    const ::network::packet::c2s::play::DropItemStackC2SPacket& packet) {
    // Spectators can't drop items (Java ServerPlayerEntity.isSpectator).
    if (gameModeId_ == 3) return;
    const inventory::ItemStack& stack = packet.stack;
    if (stack.item < 0 || stack.count <= 0 || stack.count > 64) return;
    if (dropItemStackCallback_) dropItemStackCallback_(stack);
}

void ServerPlayNetworkHandler::onRenameItem(
    const ::network::packet::c2s::play::RenameItemC2SPacket& packet) {
    // Java RenameItemC2SPacket feeds AnvilContainer.setNewItemName.
    if (renameItemCallback_ && packet.itemName.size() <= 32767)
        renameItemCallback_(packet.itemName);
}

void ServerPlayNetworkHandler::onMerchantTrade(
    const ::network::packet::c2s::play::MerchantTradeC2SPacket& packet) {
    if (merchantTradeCallback_ && packet.offerIndex >= 0)
        merchantTradeCallback_(packet.entityId, packet.offerIndex);
}

void ServerPlayNetworkHandler::onSetEnchantingSlot(
    const ::network::packet::c2s::play::SetEnchantingSlotC2SPacket& packet) {
    if (packet.slot < 0 || packet.slot > 1) return;
    if (packet.stack.count < 0 || packet.stack.count > 64) return;
    if (packet.stack.item < 0) return;
    if (packet.stack.count == 0) {
        if (setEnchantingSlotCallback_) setEnchantingSlotCallback_(packet.slot, inventory::ItemStack());
        return;
    }
    if (setEnchantingSlotCallback_) setEnchantingSlotCallback_(packet.slot, packet.stack);
}

void ServerPlayNetworkHandler::onEnchantItem(
    const ::network::packet::c2s::play::EnchantItemC2SPacket& packet) {
    if (enchantItemCallback_ && packet.buttonIndex >= 0 && packet.buttonIndex <= 2)
        enchantItemCallback_(packet.buttonIndex);
}

void ServerPlayNetworkHandler::onBookUpdate(
    const ::network::packet::c2s::play::BookUpdateC2SPacket& packet) {
    // Java WritableBookItem.isValid: "pages" list, every page <= 32767.
    if (packet.book.isEmpty() || packet.book.bookPages.size() > 100)
        return;
    for (const auto& page : packet.book.bookPages)
        if (page.size() > 32767) return;
    if (packet.hand < 0 || packet.hand > 1) return;
    if (bookUpdateCallback_)
        bookUpdateCallback_(packet.book, packet.signedBook, packet.hand,
                            playerName_);
}

void ServerPlayNetworkHandler::onAdvancementTab(
    const ::network::packet::c2s::play::AdvancementTabC2SPacket& packet) {
    if (advancementTabCallback_)
        advancementTabCallback_(
            packet.action ==
                ::network::packet::c2s::play::AdvancementTabC2SPacket::
                    Action::OPENED_TAB,
            packet.tabId);
}

void ServerPlayNetworkHandler::onClientCommand(
    const ::network::packet::c2s::play::ClientCommandC2SPacket& packet) {
    using Mode = ::network::packet::c2s::play::ClientCommandC2SPacket::Mode;
    if (packet.mode == Mode::START_SNEAKING) {
        sneaking_ = true;
        if (sneakCallback_) sneakCallback_(true);
    } else if (packet.mode == Mode::STOP_SNEAKING) {
        sneaking_ = false;
        if (sneakCallback_) sneakCallback_(false);
    }
    else if (packet.mode == Mode::START_SPRINTING) sprinting_ = true;
    else if (packet.mode == Mode::STOP_SPRINTING) sprinting_ = false;
    else if (packet.mode == Mode::PERFORM_RESPAWN && respawnCallback_) {
        respawnCallback_();
    } else if (packet.mode == Mode::START_FALL_FLYING && fallFlyingCallback_) {
        fallFlyingCallback_();
    } else if (packet.mode == Mode::ELYTRA_WALL_HIT && elytraWallHitCallback_) {
        elytraWallHitCallback_(
            static_cast<float>(packet.mountJumpHeight) / 1000.0f);
    }
}

void ServerPlayNetworkHandler::onPlayerInteractEntity(
    const ::network::packet::c2s::play::PlayerInteractEntityC2SPacket& packet) {
    using InteractionType = ::network::packet::c2s::play::PlayerInteractEntityC2SPacket::InteractionType;
    // ::util::Logger::info("Net", "InteractEntity id=" + std::to_string(packet.entityId) +
    //     " type=" + std::to_string(static_cast<int>(packet.type)) +
    //     " hasPos=" + std::string(hasPlayerPosition_ ? "1" : "0") +
    //     " gm=" + std::to_string(gameModeId_) +
    //     " cb=" + std::string(entityAttackCallback_ ? "1" : "0"));
    if (!hasPlayerPosition_ || gameModeId_ == 3) return;
    if (packet.type == InteractionType::ATTACK) {
        // Java ServerPlayNetworkHandler: attack delegates to
        // player.attack(entity) — cooldown progress, damage, crits and
        // knockback are all computed server-side from the held item.
        if (entityAttackCallback_) entityAttackCallback_(packet.entityId);
        return;
    } else if (packet.type == InteractionType::INTERACT ||
               packet.type == InteractionType::INTERACT_AT) {
        // Java ServerPlayNetworkHandler.onPlayerInteractEntity INTERACT:
        // right-click use (villager trade, etc.).
        if (entityInteractCallback_)
            entityInteractCallback_(packet.entityId,
                                    static_cast<int>(packet.hand),
                                    static_cast<int>(packet.type));
        return;
    } else {
        return;
    }
}

void ServerPlayNetworkHandler::sendChatMessage(const std::string& message) {
    ::network::packet::s2c::play::ChatMessageS2CPacket packet;
    packet.message = message;
    packet.type = 0; // Chat message type
    sendPacket_(packet);
}

void ServerPlayNetworkHandler::setPlayerName(std::string playerName) {
    playerName_ = std::move(playerName);
}

void ServerPlayNetworkHandler::setGameModeId(int gameModeId) {
    if (gameModeId < 0 || gameModeId > 3 || gameModeId == gameModeId_) return;
    gameModeId_ = gameModeId;
    if (gameModeChangedCallback_) gameModeChangedCallback_(gameModeId);
}

void ServerPlayNetworkHandler::sendPacket(std::shared_ptr<::network::Packet> packet) {
    sendPacket_(*packet);
}

void ServerPlayNetworkHandler::setCommandSource(const server::command::CommandSource& source) {
    commandSource_ = source;
    commandSource_.playerName = playerName_;
}

void ServerPlayNetworkHandler::setPlayerPositionCallback(PlayerPositionCallback callback) {
    playerPositionCallback_ = std::move(callback);
}

void ServerPlayNetworkHandler::setChunkRequestCallback(ChunkRequestCallback callback) {
    chunkRequestCallback_ = std::move(callback);
}

void ServerPlayNetworkHandler::setPlayerActionCallback(PlayerActionCallback callback) {
    playerActionCallback_ = std::move(callback);
}

void ServerPlayNetworkHandler::onPlayerInteractItem(
    const ::network::packet::c2s::play::PlayerInteractItemC2SPacket& packet) {
    if (!hasPlayerPosition_ || gameModeId_ == 2 || gameModeId_ == 3 ||
        packet.hand < 0 || packet.hand > 1) return;
    if (itemUseCallback_) itemUseCallback_(packet);
}

void ServerPlayNetworkHandler::setBlockInteractCallback(BlockInteractCallback callback) {
    blockInteractCallback_ = std::move(callback);
}

void ServerPlayNetworkHandler::setItemUseCallback(ItemUseCallback callback) {
    itemUseCallback_ = std::move(callback);
}

void ServerPlayNetworkHandler::setSelectedSlotCallback(SelectedSlotCallback callback) {
    selectedSlotCallback_ = std::move(callback);
}

void ServerPlayNetworkHandler::setInventorySlotCallback(InventorySlotCallback callback) {
    inventorySlotCallback_ = std::move(callback);
}

void ServerPlayNetworkHandler::setChestSlotCallback(ChestSlotCallback callback) {
    chestSlotCallback_ = std::move(callback);
}

void ServerPlayNetworkHandler::setCraftingSlotCallback(CraftingSlotCallback callback) {
    craftingSlotCallback_ = std::move(callback);
}

void ServerPlayNetworkHandler::setCraftResultCallback(CraftResultCallback callback) {
    craftResultCallback_ = std::move(callback);
}

void ServerPlayNetworkHandler::setClickWindowCallback(ClickWindowCallback callback) {
    clickWindowCallback_ = std::move(callback);
}

void ServerPlayNetworkHandler::setCloseContainerCallback(CloseContainerCallback callback) {
    closeContainerCallback_ = std::move(callback);
}

void ServerPlayNetworkHandler::setDropItemStackCallback(DropItemStackCallback callback) {
    dropItemStackCallback_ = std::move(callback);
}

void ServerPlayNetworkHandler::setRenameItemCallback(RenameItemCallback callback) {
    renameItemCallback_ = std::move(callback);
}

void ServerPlayNetworkHandler::setEntityAttackCallback(EntityAttackCallback callback) {
    entityAttackCallback_ = std::move(callback);
}

void ServerPlayNetworkHandler::setEntityInteractCallback(EntityInteractCallback callback) {
    entityInteractCallback_ = std::move(callback);
}

void ServerPlayNetworkHandler::setMerchantTradeCallback(MerchantTradeCallback callback) {
    merchantTradeCallback_ = std::move(callback);
}

void ServerPlayNetworkHandler::setSetEnchantingSlotCallback(SetEnchantingSlotCallback callback) {
    setEnchantingSlotCallback_ = std::move(callback);
}

void ServerPlayNetworkHandler::setEnchantItemCallback(EnchantItemCallback callback) {
    enchantItemCallback_ = std::move(callback);
}

void ServerPlayNetworkHandler::setBookUpdateCallback(BookUpdateCallback callback) {
    bookUpdateCallback_ = std::move(callback);
}

void ServerPlayNetworkHandler::setRespawnCallback(RespawnCallback callback) {
    respawnCallback_ = std::move(callback);
}

void ServerPlayNetworkHandler::setFallFlyingCallback(FallFlyingCallback callback) {
    fallFlyingCallback_ = std::move(callback);
}

void ServerPlayNetworkHandler::setElytraWallHitCallback(ElytraWallHitCallback callback) {
    elytraWallHitCallback_ = std::move(callback);
}

void ServerPlayNetworkHandler::setTeleportConfirmCallback(TeleportConfirmCallback callback) {
    teleportConfirmCallback_ = std::move(callback);
}

void ServerPlayNetworkHandler::setAdvancementTabCallback(AdvancementTabCallback callback) {
    advancementTabCallback_ = std::move(callback);
}

void ServerPlayNetworkHandler::setVehicleMoveCallback(VehicleMoveCallback callback) {
    vehicleMoveCallback_ = std::move(callback);
}

void ServerPlayNetworkHandler::setBoatPaddleCallback(BoatPaddleCallback callback) {
    boatPaddleCallback_ = std::move(callback);
}

void ServerPlayNetworkHandler::setPlayerInputCallback(PlayerInputCallback callback) {
    playerInputCallback_ = std::move(callback);
}

void ServerPlayNetworkHandler::setSneakCallback(std::function<void(bool)> callback) {
    sneakCallback_ = std::move(callback);
}

void ServerPlayNetworkHandler::setGameModeChangedCallback(std::function<void(int)> callback) {
    gameModeChangedCallback_ = std::move(callback);
}

void ServerPlayNetworkHandler::setAbilitiesCallback(AbilitiesCallback callback) {
    abilitiesCallback_ = std::move(callback);
}

void ServerPlayNetworkHandler::onTeleportConfirm(
    const ::network::packet::c2s::play::TeleportConfirmC2SPacket& packet) {
    if (teleportConfirmCallback_) teleportConfirmCallback_(packet.teleportId);
}

void ServerPlayNetworkHandler::onDisconnected(const std::string& reason) {
    // Java ServerPlayNetworkHandler.onDisconnected: drop the session.
    ::util::Logger::info("Net", "Client disconnected: " + reason);
}

} // namespace server::network
