#include "client/network/ClientPlayNetworkHandler.h"
#include "network/PacketByteBuf.h"
#include "network/packet/TeleportConfirmC2SPacket.h"
#include "network/packet/PlayerMoveC2SPacket.h"
#include "network/packet/SpawnEntityS2CPacket.h"
#include "network/packet/EntityDespawnS2CPacket.h"
#include "network/packet/EntitiesDestroyS2CPacket.h"
#include "network/packet/InventoryS2CPacket.h"
#include "network/packet/ContainerSlotUpdateS2CPacket.h"
#include "network/packet/ContainerPropertyUpdateS2CPacket.h"
#include "network/packet/DroppedItemSpawnS2CPacket.h"
#include "network/packet/ExperienceOrbSpawnS2CPacket.h"
#include "network/packet/RemotePlayerSpawnS2CPacket.h"
#include "network/packet/CloseContainerS2CPacket.h"
#include "network/packet/CommandTreeS2CPacket.h"
#include "network/packet/ConfirmGuiActionS2CPacket.h"
#include "network/packet/ConfirmGuiActionC2SPacket.h"
#include "network/packet/DimensionChangeS2CPacket.h"
#include "network/packet/TitleS2CPacket.h"
#include "network/packet/DisconnectS2CPacket.h"
#include "network/packet/OpenChestS2CPacket.h"
#include "network/packet/OpenCraftingTableS2CPacket.h"
#include "network/packet/CraftingResultS2CPacket.h"
#include "network/packet/CraftingCursorS2CPacket.h"
#include "network/packet/OpenMerchantS2CPacket.h"
#include "network/packet/OpenEnchantingTableS2CPacket.h"
#include "network/packet/OpenWrittenBookS2CPacket.h"
#include "network/packet/CooldownUpdateS2CPacket.h"
#include "network/packet/PlayerAbilitiesS2CPacket.h"
#include "network/JavaItemMap.h"
#include "inventory/ItemRegistry.h"
#include "network/packet/EntityVariantS2CPacket.h"
#include "network/packet/EntityBeamTargetS2CPacket.h"
#include "network/packet/ResourcePackSendS2CPacket.h"
#include "network/packet/MapUpdateS2CPacket.h"
#include "network/packet/StatusEffectsS2CPacket.h"
#include "network/packet/SetPassengersS2CPacket.h"
#include "network/packet/PlayerKnockbackS2CPacket.h"
#include "client/StatusEffects.h"
#include "network/packet/KeepAliveC2SPacket.h"
#include "network/packet/AdvancementTabC2SPacket.h"
#include "inventory/PlayerInventory.h"
#include "util/Logger.h"

#include <algorithm>
#include <string_view>

namespace client::network {

ClientPlayNetworkHandler::ClientPlayNetworkHandler(SendPacketCallback sendPacket)
    : sendPacket_(std::move(sendPacket)) {
}

void ClientPlayNetworkHandler::sendChatMessage(const std::string& message) {
    ::network::packet::c2s::play::ChatMessageC2SPacket packet;
    packet.chatMessage = message;
    sendPacket_(packet);
}

void ClientPlayNetworkHandler::sendPacket(std::shared_ptr<::network::Packet> packet) {
    sendPacket_(*packet);
}

void ClientPlayNetworkHandler::requestCommandCompletions(std::int32_t completionId,
                                                         const std::string& partialCommand) {
    auto packet = std::make_shared<::network::packet::c2s::play::RequestCommandCompletionsC2SPacket>();
    packet->completionId = completionId;
    packet->partialCommand = partialCommand;
    sendPacket(packet);
}

std::optional<ClientPlayNetworkHandler::CommandSuggestionsResult>
ClientPlayNetworkHandler::pollCommandSuggestions() {
    std::lock_guard<std::mutex> lock(commandSuggestionsMutex_);
    if (!commandSuggestionsResult_) return std::nullopt;
    CommandSuggestionsResult result = std::move(*commandSuggestionsResult_);
    commandSuggestionsResult_.reset();
    return result;
}

void ClientPlayNetworkHandler::handlePacket(const ::network::Packet& packet) {
    if (auto disconnect = dynamic_cast<const ::network::packet::DisconnectS2CPacket*>(&packet)) {
        onDisconnected(disconnect->reason);
        return;
    }
if (auto chatPacket = dynamic_cast<const ::network::packet::s2c::play::ChatMessageS2CPacket*>(&packet)) {
        onChatMessage(*chatPacket);
    } else if (auto gameJoinPacket = dynamic_cast<const ::network::packet::s2c::play::GameJoinS2CPacket*>(&packet)) {
        onGameJoin(*gameJoinPacket);
    } else if (auto chunkPacket = dynamic_cast<const ::network::packet::s2c::play::ChunkDataS2CPacket*>(&packet)) {
        onChunkData(*chunkPacket);
    } else if (auto positionPacket = dynamic_cast<const ::network::packet::s2c::play::PlayerPositionLookS2CPacket*>(&packet)) {
        onPlayerPositionLook(*positionPacket);
    } else if (auto blockUpdate = dynamic_cast<const ::network::packet::s2c::play::BlockUpdateS2CPacket*>(&packet)) {
        onBlockUpdate(*blockUpdate);
    } else if (auto gameState = dynamic_cast<const ::network::packet::s2c::play::GameStateChangeS2CPacket*>(&packet)) {
        onGameStateChange(*gameState);
    } else if (auto entityDamage = dynamic_cast<const ::network::packet::s2c::play::EntityDamageS2CPacket*>(&packet)) {
        onEntityDamage(*entityDamage);
    } else if (auto cooldown = dynamic_cast<const ::network::packet::s2c::play::CooldownUpdateS2CPacket*>(&packet)) {
        onCooldownUpdate(*cooldown);
    } else if (auto abilities = dynamic_cast<const ::network::packet::s2c::play::PlayerAbilitiesS2CPacket*>(&packet)) {
        onPlayerAbilities(*abilities);
    } else if (auto entityPosition = dynamic_cast<const ::network::packet::s2c::play::EntityPositionS2CPacket*>(&packet)) {
        onEntityPosition(*entityPosition);
    } else if (auto entityVelocity = dynamic_cast<const ::network::packet::s2c::play::EntityVelocityS2CPacket*>(&packet)) {
        onEntityVelocity(*entityVelocity);
    } else if (auto entityHeadYaw = dynamic_cast<const ::network::packet::s2c::play::EntitySetHeadYawS2CPacket*>(&packet)) {
        onEntitySetHeadYaw(*entityHeadYaw);
    } else if (auto entityStatus = dynamic_cast<const ::network::packet::s2c::play::EntityStatusS2CPacket*>(&packet)) {
        onEntityStatus(*entityStatus);
    } else if (auto statistics = dynamic_cast<const ::network::packet::s2c::play::StatisticsS2CPacket*>(&packet)) {
        onStatistics(*statistics);
    } else if (auto worldTime = dynamic_cast<const ::network::packet::s2c::play::WorldTimeUpdateS2CPacket*>(&packet)) {
        onWorldTimeUpdate(*worldTime);
    } else if (auto entitySpawn = dynamic_cast<const ::network::packet::s2c::play::EntitySpawnS2CPacket*>(&packet)) {
        onEntitySpawn(*entitySpawn);
    } else if (auto entityDespawn = dynamic_cast<const ::network::packet::s2c::play::EntityDespawnS2CPacket*>(&packet)) {
        onEntityDespawn(*entityDespawn);
    } else if (auto entitiesDestroy = dynamic_cast<const ::network::packet::s2c::play::EntitiesDestroyS2CPacket*>(&packet)) {
        onEntitiesDestroy(*entitiesDestroy);
    } else if (auto inventory = dynamic_cast<const ::network::packet::s2c::play::InventoryS2CPacket*>(&packet)) {
        onInventory(*inventory);
    } else if (auto slotUpdate = dynamic_cast<const ::network::packet::s2c::play::ContainerSlotUpdateS2CPacket*>(&packet)) {
        onContainerSlotUpdate(*slotUpdate);
    } else if (auto containerClose = dynamic_cast<const ::network::packet::s2c::play::CloseContainerS2CPacket*>(&packet)) {
        onCloseContainer(*containerClose);
    } else if (auto propertyUpdate = dynamic_cast<const ::network::packet::s2c::play::ContainerPropertyUpdateS2CPacket*>(&packet)) {
        onContainerPropertyUpdate(*propertyUpdate);
    } else if (auto guiConfirm = dynamic_cast<const ::network::packet::s2c::play::ConfirmGuiActionS2CPacket*>(&packet)) {
        onConfirmGuiAction(*guiConfirm);
    } else if (auto commandTree = dynamic_cast<const ::network::packet::s2c::play::CommandTreeS2CPacket*>(&packet)) {
        onCommandTree(*commandTree);
    } else if (auto heldItem = dynamic_cast<const ::network::packet::s2c::play::HeldItemChangeS2CPacket*>(&packet)) {
        onHeldItemChange(*heldItem);
    } else if (auto suggestions = dynamic_cast<const ::network::packet::s2c::play::CommandSuggestionsS2CPacket*>(&packet)) {
        onCommandSuggestions(*suggestions);
    } else if (auto healthUpdate = dynamic_cast<const ::network::packet::s2c::play::HealthUpdateS2CPacket*>(&packet)) {
        onHealthUpdate(*healthUpdate);
    } else if (auto xpUpdate = dynamic_cast<const ::network::packet::s2c::play::ExperienceBarUpdateS2CPacket*>(&packet)) {
        onExperienceUpdate(*xpUpdate);
    } else if (auto remotePlayer = dynamic_cast<const ::network::packet::s2c::play::RemotePlayerSpawnS2CPacket*>(&packet)) {
        onRemotePlayerSpawn(*remotePlayer);
    } else if (auto itemSpawn = dynamic_cast<const ::network::packet::s2c::play::DroppedItemSpawnS2CPacket*>(&packet)) {
        onDroppedItemSpawn(*itemSpawn);
    } else if (auto orbSpawn = dynamic_cast<const ::network::packet::s2c::play::ExperienceOrbSpawnS2CPacket*>(&packet)) {
        onExperienceOrbSpawn(*orbSpawn);
    } else if (auto frameUpdate = dynamic_cast<const ::network::packet::s2c::play::ItemFrameUpdateS2CPacket*>(&packet)) {
        onItemFrameUpdate(*frameUpdate);
    } else if (auto dimensionChange = dynamic_cast<const ::network::packet::s2c::play::DimensionChangeS2CPacket*>(&packet)) {
        onDimensionChange(*dimensionChange);
    } else if (auto bossBar = dynamic_cast<const ::network::packet::s2c::play::BossBarS2CPacket*>(&packet)) {
        onBossBar(*bossBar);
    } else if (auto title = dynamic_cast<const ::network::packet::s2c::play::TitleS2CPacket*>(&packet)) {
        onTitle(*title);
    } else if (auto display = dynamic_cast<const ::network::packet::s2c::play::ScoreboardDisplayS2CPacket*>(&packet)) {
        onScoreboardDisplay(*display);
    } else if (auto objective = dynamic_cast<const ::network::packet::s2c::play::ScoreboardObjectiveS2CPacket*>(&packet)) {
        onScoreboardObjective(*objective);
    } else if (auto score = dynamic_cast<const ::network::packet::s2c::play::ScoreboardScoreS2CPacket*>(&packet)) {
        onScoreboardScore(*score);
    } else if (auto team = dynamic_cast<const ::network::packet::s2c::play::TeamsS2CPacket*>(&packet)) {
        onTeams(*team);
    } else if (auto openChest = dynamic_cast<const ::network::packet::s2c::play::OpenChestS2CPacket*>(&packet)) {
        onOpenChest(*openChest);
    } else if (auto openCrafting = dynamic_cast<const ::network::packet::s2c::play::OpenCraftingTableS2CPacket*>(&packet)) {
        onOpenCraftingTable(*openCrafting);
    } else if (auto craftingResult = dynamic_cast<const ::network::packet::s2c::play::CraftingResultS2CPacket*>(&packet)) {
        onCraftingResult(*craftingResult);
    } else if (auto craftingCursor = dynamic_cast<const ::network::packet::s2c::play::CraftingCursorS2CPacket*>(&packet)) {
        onCraftingCursor(*craftingCursor);
    } else if (auto openMerchant = dynamic_cast<const ::network::packet::s2c::play::OpenMerchantS2CPacket*>(&packet)) {
        onOpenMerchant(*openMerchant);
    } else if (auto openEnchant = dynamic_cast<const ::network::packet::s2c::play::OpenEnchantingTableS2CPacket*>(&packet)) {
        onOpenEnchantingTable(*openEnchant);
    } else if (auto openBook = dynamic_cast<const ::network::packet::s2c::play::OpenWrittenBookS2CPacket*>(&packet)) {
        onOpenWrittenBook(*openBook);
    } else if (auto entityVariant = dynamic_cast<const ::network::packet::s2c::play::EntityVariantS2CPacket*>(&packet)) {
        onEntityVariant(*entityVariant);
    } else if (auto entityBeamTarget = dynamic_cast<const ::network::packet::s2c::play::EntityBeamTargetS2CPacket*>(&packet)) {
        onEntityBeamTarget(*entityBeamTarget);
    } else if (auto entityEmote = dynamic_cast<const ::network::packet::s2c::play::EntityEmoteS2CPacket*>(&packet)) {
        onEntityEmote(*entityEmote);
    } else if (auto passengers = dynamic_cast<const ::network::packet::s2c::play::SetPassengersS2CPacket*>(&packet)) {
        onSetPassengers(*passengers);
    } else if (auto knockback = dynamic_cast<const ::network::packet::s2c::play::PlayerKnockbackS2CPacket*>(&packet)) {
        onPlayerKnockback(*knockback);
    } else if (auto explosion = dynamic_cast<const ::network::packet::s2c::play::ExplosionS2CPacket*>(&packet)) {
        onExplosion(*explosion);
    } else if (auto unloadChunk = dynamic_cast<const ::network::packet::s2c::play::UnloadChunkS2CPacket*>(&packet)) {
        onUnloadChunk(*unloadChunk);
    } else if (auto particle = dynamic_cast<const ::network::packet::s2c::play::ParticleS2CPacket*>(&packet)) {
        onParticle(*particle);
    } else if (auto worldEvent = dynamic_cast<const ::network::packet::s2c::play::WorldEventS2CPacket*>(&packet)) {
        onWorldEvent(*worldEvent);
    } else if (auto playerList = dynamic_cast<const ::network::packet::s2c::play::PlayerListS2CPacket*>(&packet)) {
        onPlayerList(*playerList);
    } else if (auto equipment = dynamic_cast<const ::network::packet::s2c::play::EntityEquipmentS2CPacket*>(&packet)) {
        onEntityEquipment(*equipment);
    } else if (auto mapUpdate = dynamic_cast<const ::network::packet::s2c::play::MapUpdateS2CPacket*>(&packet)) {
        onMapUpdate(*mapUpdate);
    } else if (auto advancements = dynamic_cast<const ::network::packet::s2c::play::AdvancementsS2CPacket*>(&packet)) {
        onAdvancements(*advancements);
    } else if (auto selectTab = dynamic_cast<const ::network::packet::s2c::play::SelectAdvancementTabS2CPacket*>(&packet)) {
        onSelectAdvancementTab(*selectTab);
    } else if (auto keepAlive = dynamic_cast<const ::network::packet::s2c::play::KeepAliveS2CPacket*>(&packet)) {
        onKeepAlive(*keepAlive);
    } else if (auto effects = dynamic_cast<const ::network::packet::s2c::play::StatusEffectsS2CPacket*>(&packet)) {
        onStatusEffects(*effects);
    } else if (auto resourcePack = dynamic_cast<const ::network::packet::s2c::play::ResourcePackSendS2CPacket*>(&packet)) {
        onResourcePackSend(*resourcePack);
    }
}

void ClientPlayNetworkHandler::onEntityVelocity(const ::network::packet::s2c::play::EntityVelocityS2CPacket& p) {
        if (entityVelocityCallback_) entityVelocityCallback_(p);
}

void ClientPlayNetworkHandler::onEntitySetHeadYaw(const ::network::packet::s2c::play::EntitySetHeadYawS2CPacket& p) {
        if (entityHeadYawCallback_) entityHeadYawCallback_(p);
}

void ClientPlayNetworkHandler::onEntityStatus(const ::network::packet::s2c::play::EntityStatusS2CPacket& p) {
        if (entityStatusCallback_) entityStatusCallback_(p);
}

void ClientPlayNetworkHandler::onStatistics(const ::network::packet::s2c::play::StatisticsS2CPacket& p) {
        if (statisticsCallback_) statisticsCallback_(p);
}

void ClientPlayNetworkHandler::onWorldTimeUpdate(const ::network::packet::s2c::play::WorldTimeUpdateS2CPacket& p) {
        if (worldTimeCallback_) worldTimeCallback_(p.time, p.timeOfDay);
}

void ClientPlayNetworkHandler::onEntitiesDestroy(const ::network::packet::s2c::play::EntitiesDestroyS2CPacket& p) {
        if (entityDespawnCallback_) {
            for (const int entityId : p.entityIds) {
                ::network::packet::s2c::play::EntityDespawnS2CPacket despawn;
                despawn.entityId = entityId;
                entityDespawnCallback_(despawn);
            }
        }
}

void ClientPlayNetworkHandler::onInventory(const ::network::packet::s2c::play::InventoryS2CPacket& p) {
        if (p.syncId != 0 && containerInventoryCallback_) {
            containerInventoryCallback_(p.syncId, p.slots);
        } else if (inventorySlotUpdateCallback_) {
            for (const auto& entry : p.slots) {
                // SLOT_COUNT..SLOT_COUNT+4 are the player container's 2x2
                // crafting pseudo-slots (Java window slots 0-4).
                if (entry.first >= 0 && entry.first < inventory::PlayerInventory::SLOT_COUNT + 5 &&
                    entry.second.count >= 0 && entry.second.count <= 64) {
                    inventorySlotUpdateCallback_(entry.first, entry.second);
                }
            }
        }
}

void ClientPlayNetworkHandler::onContainerSlotUpdate(const ::network::packet::s2c::play::ContainerSlotUpdateS2CPacket& p) {
        if (p.syncId != 0 && containerSlotUpdateCallback_ &&
            p.stack.count >= 0 && p.stack.count <= 64) {
            containerSlotUpdateCallback_(p.syncId, p.slot,
                                         p.stack);
        } else if (p.syncId == 0 &&
                   p.slot >= 0 && p.slot < inventory::PlayerInventory::SLOT_COUNT + 5 &&
                   p.stack.count >= 0 && p.stack.count <= 64 &&
                   inventorySlotUpdateCallback_) {
            inventorySlotUpdateCallback_(p.slot, p.stack);
        }
}

void ClientPlayNetworkHandler::onCloseContainer(const ::network::packet::s2c::play::CloseContainerS2CPacket& p) {
        if (containerCloseCallback_) containerCloseCallback_(p.syncId);
}

void ClientPlayNetworkHandler::onContainerPropertyUpdate(const ::network::packet::s2c::play::ContainerPropertyUpdateS2CPacket& p) {
        if (containerPropertyUpdateCallback_)
            containerPropertyUpdateCallback_(p);
}

void ClientPlayNetworkHandler::onConfirmGuiAction(const ::network::packet::s2c::play::ConfirmGuiActionS2CPacket& p) {
        // Java locks container input until the client echoes this confirm.
        auto reply = std::make_shared<::network::packet::c2s::play::ConfirmGuiActionC2SPacket>();
        reply->windowId = p.syncId;
        reply->actionId = p.actionId;
        reply->accepted = p.accepted;
        sendPacket(reply);
}

void ClientPlayNetworkHandler::onCommandTree(const ::network::packet::s2c::play::CommandTreeS2CPacket& p) {
        {
            std::lock_guard<std::mutex> lock(commandTreeMutex_);
            commandTree_ = std::shared_ptr<const ::network::packet::s2c::play::CommandTreeS2CPacket>(
                new ::network::packet::s2c::play::CommandTreeS2CPacket(p));
        }
}

void ClientPlayNetworkHandler::onHeldItemChange(const ::network::packet::s2c::play::HeldItemChangeS2CPacket& p) {
        if (p.slot >= 0 && p.slot < inventory::PlayerInventory::HOTBAR_SIZE &&
            heldItemChangeCallback_) {
            heldItemChangeCallback_(p.slot);
        }
}

void ClientPlayNetworkHandler::onCommandSuggestions(const ::network::packet::s2c::play::CommandSuggestionsS2CPacket& p) {
        CommandSuggestionsResult result;
        result.completionId = p.completionId;
        result.start = p.start;
        result.length = p.length;
        result.suggestions = p.suggestions;
        {
            std::lock_guard<std::mutex> lock(commandSuggestionsMutex_);
            commandSuggestionsResult_ = std::move(result);
        }
}

void ClientPlayNetworkHandler::onRemotePlayerSpawn(const ::network::packet::s2c::play::RemotePlayerSpawnS2CPacket& p) {
        if (remotePlayerSpawnCallback_) remotePlayerSpawnCallback_(p);
}

void ClientPlayNetworkHandler::onDimensionChange(const ::network::packet::s2c::play::DimensionChangeS2CPacket& p) {
        if (dimensionChangeCallback_) dimensionChangeCallback_(p);
}

void ClientPlayNetworkHandler::onScoreboardDisplay(const ::network::packet::s2c::play::ScoreboardDisplayS2CPacket& p) {
        if (scoreboardDisplayCallback_) scoreboardDisplayCallback_(p);
}

void ClientPlayNetworkHandler::onScoreboardObjective(const ::network::packet::s2c::play::ScoreboardObjectiveS2CPacket& p) {
        if (scoreboardObjectiveCallback_) scoreboardObjectiveCallback_(p);
}

void ClientPlayNetworkHandler::onScoreboardScore(const ::network::packet::s2c::play::ScoreboardScoreS2CPacket& p) {
        if (scoreboardScoreCallback_) scoreboardScoreCallback_(p);
}

void ClientPlayNetworkHandler::onTeams(const ::network::packet::s2c::play::TeamsS2CPacket& p) {
        if (teamsCallback_) teamsCallback_(p);
}

void ClientPlayNetworkHandler::onOpenChest(const ::network::packet::s2c::play::OpenChestS2CPacket& p) {
        if (openChestCallback_) openChestCallback_(p);
}

void ClientPlayNetworkHandler::onOpenCraftingTable(const ::network::packet::s2c::play::OpenCraftingTableS2CPacket& p) {
        if (openCraftingCallback_) openCraftingCallback_(p);
}

void ClientPlayNetworkHandler::onCraftingResult(const ::network::packet::s2c::play::CraftingResultS2CPacket& p) {
        if (craftingResultCallback_) craftingResultCallback_(p);
}

void ClientPlayNetworkHandler::onCraftingCursor(const ::network::packet::s2c::play::CraftingCursorS2CPacket& p) {
        if (craftingCursorCallback_) craftingCursorCallback_(p);
}

void ClientPlayNetworkHandler::onOpenMerchant(const ::network::packet::s2c::play::OpenMerchantS2CPacket& p) {
        if (openMerchantCallback_) openMerchantCallback_(p);
}

void ClientPlayNetworkHandler::onOpenEnchantingTable(const ::network::packet::s2c::play::OpenEnchantingTableS2CPacket& p) {
        if (openEnchantingCallback_) openEnchantingCallback_(p);
}

void ClientPlayNetworkHandler::onOpenWrittenBook(const ::network::packet::s2c::play::OpenWrittenBookS2CPacket& p) {
        if (openWrittenBookCallback_) openWrittenBookCallback_(p);
}

void ClientPlayNetworkHandler::onEntityVariant(const ::network::packet::s2c::play::EntityVariantS2CPacket& p) {
        if (entityVariantCallback_) entityVariantCallback_(p);
}

void ClientPlayNetworkHandler::onEntityBeamTarget(const ::network::packet::s2c::play::EntityBeamTargetS2CPacket& p) {
        if (entityBeamTargetCallback_) entityBeamTargetCallback_(p);
}

void ClientPlayNetworkHandler::onEntityEmote(const ::network::packet::s2c::play::EntityEmoteS2CPacket& p) {
        if (entityEmoteCallback_) entityEmoteCallback_(p);
}

void ClientPlayNetworkHandler::onSetPassengers(const ::network::packet::s2c::play::SetPassengersS2CPacket& p) {
        if (passengersCallback_) passengersCallback_(p);
}

void ClientPlayNetworkHandler::onPlayerKnockback(const ::network::packet::s2c::play::PlayerKnockbackS2CPacket& p) {
        if (playerKnockbackCallback_) playerKnockbackCallback_(p);
}

void ClientPlayNetworkHandler::onExplosion(const ::network::packet::s2c::play::ExplosionS2CPacket& p) {
        if (explosionCallback_) explosionCallback_(p);
}

void ClientPlayNetworkHandler::onUnloadChunk(const ::network::packet::s2c::play::UnloadChunkS2CPacket& p) {
        if (unloadChunkCallback_) unloadChunkCallback_(p);
}

void ClientPlayNetworkHandler::onParticle(const ::network::packet::s2c::play::ParticleS2CPacket& p) {
        if (particleCallback_) particleCallback_(p);
}

void ClientPlayNetworkHandler::onWorldEvent(const ::network::packet::s2c::play::WorldEventS2CPacket& p) {
        if (worldEventCallback_) worldEventCallback_(p);
}

void ClientPlayNetworkHandler::onPlayerList(const ::network::packet::s2c::play::PlayerListS2CPacket& p) {
        if (playerListCallback_) playerListCallback_(p);
}

void ClientPlayNetworkHandler::onEntityEquipment(const ::network::packet::s2c::play::EntityEquipmentS2CPacket& p) {
        if (equipmentCallback_) equipmentCallback_(p);
}

void ClientPlayNetworkHandler::onMapUpdate(const ::network::packet::s2c::play::MapUpdateS2CPacket& p) {
        if (mapUpdateCallback_) mapUpdateCallback_(p);
}

void ClientPlayNetworkHandler::onAdvancements(const ::network::packet::s2c::play::AdvancementsS2CPacket& p) {
        if (advancementsCallback_) advancementsCallback_(p);
}

void ClientPlayNetworkHandler::onSelectAdvancementTab(const ::network::packet::s2c::play::SelectAdvancementTabS2CPacket& p) {
        if (selectAdvancementTabCallback_) selectAdvancementTabCallback_(p.hasTab, p.tabId);
}

void ClientPlayNetworkHandler::onKeepAlive(const ::network::packet::s2c::play::KeepAliveS2CPacket& p) {
        // Java ClientPlayNetworkHandler.onKeepAlive: echo the id back.
        // (Only the join-phase handler used to answer these — once InGame
        // took over, keepalives were dropped and the server saw us stall.)
        auto response = std::make_shared<::network::packet::c2s::play::KeepAliveC2SPacket>();
        response->id = p.id;
        sendPacket(response);
}

void ClientPlayNetworkHandler::onStatusEffects(const ::network::packet::s2c::play::StatusEffectsS2CPacket& p) {
        // Private extension: replace the whole client-side effect list.
        std::vector<::client::StatusEffects::Entry> entries;
        entries.reserve(p.effects.size());
        for (const auto& e : p.effects) {
            const auto id = static_cast<effect::Id>(e.id);
            if (!effect::name(id).empty() && effect::name(id) != "unknown") {
                entries.push_back({id, static_cast<int>(e.amplifier),
                                   e.durationTicks, e.maxDurationTicks});
            }
        }
        ::client::StatusEffects::set(entries, p.absorptionHearts,
                                     p.fireTicks, p.useHand,
                                     p.useTicksLeft);
        // ::util::Logger::info("Fx", "client received " +
        //     std::to_string(entries.size()) + " effects");
}

void ClientPlayNetworkHandler::onResourcePackSend(const ::network::packet::s2c::play::ResourcePackSendS2CPacket& p) {
        // Java opens a confirmation screen; we have no pack downloader, so
        // answer DECLINED like pressing "No" — servers that enforce packs
        // will disconnect us either way.
        ::util::Logger::info("Net", "Server requested a resource pack — declining");
        if (vanillaJavaProtocol_) {
            auto reply = std::make_shared<::network::packet::c2s::play::ResourcePackStatusC2SPacket>();
            reply->status = ::network::packet::c2s::play::ResourcePackStatusC2SPacket::Status::DECLINED;
            sendPacket(reply);
        }
        (void)p;
}

void ClientPlayNetworkHandler::onDisconnected(const std::string& reason) {
    // Java ClientPlayNetworkHandler.onDisconnected ->
    // ClientPlayerEntity.onDisconnected / disconnect screen.
    ::util::Logger::warn("Net", "Server disconnected: " + reason);
}

void ClientPlayNetworkHandler::handlePacket(std::unique_ptr<::network::Packet> packet) {
    if (!packet) return;
    if (inputBuffering_) {
        // Cap the queue so a stalled handoff cannot grow without bound.
        constexpr std::size_t kMaxBuffered = 8192;
        if (inputBuffer_.size() >= kMaxBuffered) inputBuffer_.pop_front();
        inputBuffer_.push_back(std::move(packet));
        return;
    }
    handlePacket(*packet);
}

void ClientPlayNetworkHandler::flushInputBuffer() {
    inputBuffering_ = false;
    std::deque<std::unique_ptr<::network::Packet>> queued;
    queued.swap(inputBuffer_);
    for (auto& packet : queued) {
        if (packet) handlePacket(*packet);
    }
}

void ClientPlayNetworkHandler::onGameJoin(const ::network::packet::s2c::play::GameJoinS2CPacket& packet) {
    // Fresh world session — drop any effects left over from a previous
    // connection until the server pushes its own StatusEffectsS2CPacket.
    ::client::StatusEffects::clear();
    if (gameJoinCallback_) gameJoinCallback_(packet);
    // Java 1.16.1 sends the client brand on GameJoin.
    if (vanillaJavaProtocol_) {
        auto brand = std::make_shared<
            ::network::packet::c2s::play::CustomPayloadC2SPacket>();
        brand->channel = "minecraft:brand";
        const std::string name = "JavaStone";
        ::network::PacketByteBuf brandData;
        brandData.writeString(name, 32767);
        brand->data.assign(brandData.getData().begin(), brandData.getData().end());
        sendPacket(brand);
    }
}

void ClientPlayNetworkHandler::onChunkData(const ::network::packet::s2c::play::ChunkDataS2CPacket& packet) {
    // Forward chunk data to UI callback. Before the callback is registered
    // (integrated-server join gap) buffer instead of dropping — the server
    // already marked these chunks sent and will never resend them.
    if (chunkDataCallback_) {
        chunkDataCallback_(packet.chunkX, packet.chunkZ, packet.blocks, packet.biomes,
                           static_cast<int>(packet.dimension));
        return;
    }
    std::lock_guard<std::mutex> lock(pendingChunksMutex_);
    if (pendingChunks_.size() >= 2048) {
        ::util::Logger::warn("ChunkNet",
            "client chunk buffer full — dropping oldest buffered chunk");
        pendingChunks_.pop_front();
    }
    pendingChunks_.push_back({packet.chunkX, packet.chunkZ, packet.blocks,
                              packet.biomes, static_cast<int>(packet.dimension)});
}

void ClientPlayNetworkHandler::onChatMessage(const ::network::packet::s2c::play::ChatMessageS2CPacket& packet) {
    ::util::Logger::info("Chat", packet.message);
    if (chatMessageCallback_) {
        chatMessageCallback_(packet.message, packet.componentJson);
    }
}

void ClientPlayNetworkHandler::onPlayerPositionLook(
    const ::network::packet::s2c::play::PlayerPositionLookS2CPacket& packet) {
    if (playerPositionCallback_) {
        playerPositionCallback_(packet.x, packet.y, packet.z, packet.yaw, packet.pitch,
                                static_cast<int>(packet.flags));
    }
    // Java ClientPlayNetworkHandler.onPlayerPositionLook sends
    // TeleportConfirm on every protocol — the integrated server gates
    // movement packets on it, so it must not be vanilla-only.
    {
        auto confirm = std::make_shared<::network::packet::c2s::play::TeleportConfirmC2SPacket>();
        confirm->teleportId = packet.teleportId;
        sendPacket_(*confirm);
    }
    if (vanillaJavaProtocol_) {
        // Java ClientPlayNetworkHandler.onPlayerPositionLook sends a
        // PlayerMoveC2SPacket.Both (onGround=false) right after the teleport
        // confirm so the server sees the post-teleport position immediately.
        ::network::packet::c2s::play::PlayerMoveC2SPacket_Both move;
        move.x = packet.x;
        move.y = packet.y;
        move.z = packet.z;
        move.yaw = packet.yaw;
        move.pitch = packet.pitch;
        move.onGround = false;
        sendPacket_(move);
    }
}

void ClientPlayNetworkHandler::onBlockUpdate(
    const ::network::packet::s2c::play::BlockUpdateS2CPacket& packet) {
    if (blockUpdateCallback_) blockUpdateCallback_(packet);
}

void ClientPlayNetworkHandler::onGameStateChange(
    const ::network::packet::s2c::play::GameStateChangeS2CPacket& packet) {
    if (packet.reason == 3 && gameModeCallback_) {
        gameModeCallback_(static_cast<int>(packet.value));
    }
    // Java GameStateChangeS2CPacket.GAME_WON (reason 4): 1.0 = first
    // return from the End -> credits roll; 0.0 = already seen.
    if (packet.reason == 4 && gameWonCallback_) {
        gameWonCallback_(packet.value);
    }
    // Java ClientPlayNetworkHandler.onGameStateChange weather events:
    // 1=start raining, 2=stop raining, 7=rain gradient, 8=thunder gradient.
    if ((packet.reason == 1 || packet.reason == 2 || packet.reason == 7 ||
         packet.reason == 8) && weatherCallback_) {
        weatherCallback_(packet.reason, packet.value);
    }
}

void ClientPlayNetworkHandler::onEntityDamage(
    const ::network::packet::s2c::play::EntityDamageS2CPacket& packet) {
    if (entityDamageCallback_) entityDamageCallback_(packet);
}

void ClientPlayNetworkHandler::onCooldownUpdate(
    const ::network::packet::s2c::play::CooldownUpdateS2CPacket& packet) {
    int itemId = packet.itemId;
    if (vanillaJavaProtocol_ && itemId >= 0) {
        // Java CooldownUpdateS2CPacket carries the item registry id;
        // ItemCooldowns is keyed by our internal ItemRegistry id.
        if (const auto* def = inventory::ItemRegistry::byIdentifier(
                std::string(::network::java::javaItemName(
                    static_cast<std::uint32_t>(itemId))))) {
            itemId = def->id;
        }
    }
    if (cooldownUpdateCallback_) cooldownUpdateCallback_(itemId, packet.cooldown);
}

void ClientPlayNetworkHandler::onPlayerAbilities(
    const ::network::packet::s2c::play::PlayerAbilitiesS2CPacket& packet) {
    if (abilitiesCallback_) abilitiesCallback_(packet);
}

void ClientPlayNetworkHandler::onEntityPosition(
    const ::network::packet::s2c::play::EntityPositionS2CPacket& packet) {
    if (entityPositionCallback_) entityPositionCallback_(packet);
}

void ClientPlayNetworkHandler::onEntitySpawn(
    const ::network::packet::s2c::play::EntitySpawnS2CPacket& packet) {
    if (entitySpawnCallback_) entitySpawnCallback_(packet);
}

void ClientPlayNetworkHandler::onEntityDespawn(
    const ::network::packet::s2c::play::EntityDespawnS2CPacket& packet) {
    if (entityDespawnCallback_) entityDespawnCallback_(packet);
}

void ClientPlayNetworkHandler::onHealthUpdate(
    const ::network::packet::s2c::play::HealthUpdateS2CPacket& packet) {
    if (healthUpdateCallback_) {
        healthUpdateCallback_(packet.health, packet.food, packet.saturation, packet.air);
    }
}

void ClientPlayNetworkHandler::onExperienceUpdate(
    const ::network::packet::s2c::play::ExperienceBarUpdateS2CPacket& packet) {
    if (experienceUpdateCallback_) {
        experienceUpdateCallback_(packet.barProgress, packet.experienceLevel, packet.totalExperience);
    }
}

void ClientPlayNetworkHandler::onDroppedItemSpawn(
    const ::network::packet::s2c::play::DroppedItemSpawnS2CPacket& packet) {
    if (droppedItemSpawnCallback_) droppedItemSpawnCallback_(packet);
}

void ClientPlayNetworkHandler::setDroppedItemSpawnCallback(
    std::function<void(const ::network::packet::s2c::play::DroppedItemSpawnS2CPacket&)> callback) {
    droppedItemSpawnCallback_ = std::move(callback);
}

void ClientPlayNetworkHandler::onExperienceOrbSpawn(
    const ::network::packet::s2c::play::ExperienceOrbSpawnS2CPacket& packet) {
    if (experienceOrbSpawnCallback_) experienceOrbSpawnCallback_(packet);
}

void ClientPlayNetworkHandler::setExperienceOrbSpawnCallback(
    std::function<void(const ::network::packet::s2c::play::ExperienceOrbSpawnS2CPacket&)> callback) {
    experienceOrbSpawnCallback_ = std::move(callback);
}

void ClientPlayNetworkHandler::onItemFrameUpdate(
    const ::network::packet::s2c::play::ItemFrameUpdateS2CPacket& packet) {
    if (itemFrameUpdateCallback_) itemFrameUpdateCallback_(packet);
}

void ClientPlayNetworkHandler::setItemFrameUpdateCallback(
    std::function<void(const ::network::packet::s2c::play::ItemFrameUpdateS2CPacket&)> callback) {
    itemFrameUpdateCallback_ = std::move(callback);
}

void ClientPlayNetworkHandler::setRemotePlayerSpawnCallback(
    std::function<void(const ::network::packet::s2c::play::RemotePlayerSpawnS2CPacket&)> callback) {
    remotePlayerSpawnCallback_ = std::move(callback);
}

void ClientPlayNetworkHandler::onBossBar(
    const ::network::packet::s2c::play::BossBarS2CPacket& packet) {
    if (bossBarCallback_) bossBarCallback_(packet);
}

void ClientPlayNetworkHandler::onTitle(
    const ::network::packet::s2c::play::TitleS2CPacket& packet) {
    if (titleCallback_) titleCallback_(packet);
}

void ClientPlayNetworkHandler::setTitleCallback(
    std::function<void(const ::network::packet::s2c::play::TitleS2CPacket&)> callback) {
    titleCallback_ = std::move(callback);
}

void ClientPlayNetworkHandler::setBossBarCallback(
    std::function<void(const ::network::packet::s2c::play::BossBarS2CPacket&)> callback) {
    bossBarCallback_ = std::move(callback);
}

void ClientPlayNetworkHandler::setScoreboardDisplayCallback(
    std::function<void(const ::network::packet::s2c::play::ScoreboardDisplayS2CPacket&)> callback) {
    scoreboardDisplayCallback_ = std::move(callback);
}

void ClientPlayNetworkHandler::setScoreboardObjectiveCallback(
    std::function<void(const ::network::packet::s2c::play::ScoreboardObjectiveS2CPacket&)> callback) {
    scoreboardObjectiveCallback_ = std::move(callback);
}

void ClientPlayNetworkHandler::setScoreboardScoreCallback(
    std::function<void(const ::network::packet::s2c::play::ScoreboardScoreS2CPacket&)> callback) {
    scoreboardScoreCallback_ = std::move(callback);
}

void ClientPlayNetworkHandler::setTeamsCallback(
    std::function<void(const ::network::packet::s2c::play::TeamsS2CPacket&)> callback) {
    teamsCallback_ = std::move(callback);
}

void ClientPlayNetworkHandler::setOpenChestCallback(
    std::function<void(const ::network::packet::s2c::play::OpenChestS2CPacket&)> callback) {
    openChestCallback_ = std::move(callback);
}

void ClientPlayNetworkHandler::setOpenCraftingCallback(
    std::function<void(const ::network::packet::s2c::play::OpenCraftingTableS2CPacket&)> callback) {
    openCraftingCallback_ = std::move(callback);
}

void ClientPlayNetworkHandler::setCraftingResultCallback(
    std::function<void(const ::network::packet::s2c::play::CraftingResultS2CPacket&)> callback) {
    craftingResultCallback_ = std::move(callback);
}

void ClientPlayNetworkHandler::setCraftingCursorCallback(
    std::function<void(const ::network::packet::s2c::play::CraftingCursorS2CPacket&)> callback) {
    craftingCursorCallback_ = std::move(callback);
}

void ClientPlayNetworkHandler::setOpenMerchantCallback(
    std::function<void(const ::network::packet::s2c::play::OpenMerchantS2CPacket&)> callback) {
    openMerchantCallback_ = std::move(callback);
}

void ClientPlayNetworkHandler::setOpenEnchantingCallback(
    std::function<void(const ::network::packet::s2c::play::OpenEnchantingTableS2CPacket&)> callback) {
    openEnchantingCallback_ = std::move(callback);
}

void ClientPlayNetworkHandler::setOpenWrittenBookCallback(
    std::function<void(const ::network::packet::s2c::play::OpenWrittenBookS2CPacket&)> callback) {
    openWrittenBookCallback_ = std::move(callback);
}

void ClientPlayNetworkHandler::setEntityVariantCallback(
    std::function<void(const ::network::packet::s2c::play::EntityVariantS2CPacket&)> callback) {
    entityVariantCallback_ = std::move(callback);
}

void ClientPlayNetworkHandler::setEntityBeamTargetCallback(
    std::function<void(const ::network::packet::s2c::play::EntityBeamTargetS2CPacket&)> callback) {
    entityBeamTargetCallback_ = std::move(callback);
}

void ClientPlayNetworkHandler::setEntityEmoteCallback(
    std::function<void(const ::network::packet::s2c::play::EntityEmoteS2CPacket&)> callback) {
    entityEmoteCallback_ = std::move(callback);
}

void ClientPlayNetworkHandler::setPassengersCallback(
    std::function<void(const ::network::packet::s2c::play::SetPassengersS2CPacket&)> callback) {
    passengersCallback_ = std::move(callback);
}

void ClientPlayNetworkHandler::setPlayerKnockbackCallback(
    std::function<void(const ::network::packet::s2c::play::PlayerKnockbackS2CPacket&)> callback) {
    playerKnockbackCallback_ = std::move(callback);
}

void ClientPlayNetworkHandler::setChatMessageCallback(std::function<void(const std::string&, const std::string&)> callback) {
    chatMessageCallback_ = std::move(callback);
}

void ClientPlayNetworkHandler::setChunkDataCallback(std::function<void(int, int, const std::vector<std::uint16_t>&, const std::vector<std::uint8_t>&, int)> callback) {
    chunkDataCallback_ = std::move(callback);
    // Flush chunks buffered while no callback was registered (join gap).
    std::deque<PendingChunk> pending;
    {
        std::lock_guard<std::mutex> lock(pendingChunksMutex_);
        pending.swap(pendingChunks_);
    }
    for (const auto& chunk : pending) {
        chunkDataCallback_(chunk.chunkX, chunk.chunkZ, chunk.blocks,
                           chunk.biomes, chunk.dimension);
    }
}

void ClientPlayNetworkHandler::setPlayerPositionCallback(
    std::function<void(double, double, double, float, float, int)> callback) {
    playerPositionCallback_ = std::move(callback);
}

void ClientPlayNetworkHandler::setGameJoinCallback(
    std::function<void(const ::network::packet::s2c::play::GameJoinS2CPacket&)> callback) {
    gameJoinCallback_ = std::move(callback);
}

void ClientPlayNetworkHandler::setBlockUpdateCallback(
    std::function<void(const ::network::packet::s2c::play::BlockUpdateS2CPacket&)> callback) {
    blockUpdateCallback_ = std::move(callback);
}

void ClientPlayNetworkHandler::setGameModeCallback(std::function<void(int)> callback) {
    gameModeCallback_ = std::move(callback);
}

void ClientPlayNetworkHandler::setGameWonCallback(std::function<void(float)> callback) {
    gameWonCallback_ = std::move(callback);
}

void ClientPlayNetworkHandler::setEntityDamageCallback(
    std::function<void(const ::network::packet::s2c::play::EntityDamageS2CPacket&)> callback) {
    entityDamageCallback_ = std::move(callback);
}

void ClientPlayNetworkHandler::setCooldownUpdateCallback(
    std::function<void(int itemId, int cooldown)> callback) {
    cooldownUpdateCallback_ = std::move(callback);
}

void ClientPlayNetworkHandler::setAbilitiesCallback(
    std::function<void(const ::network::packet::s2c::play::PlayerAbilitiesS2CPacket&)> callback) {
    abilitiesCallback_ = std::move(callback);
}

void ClientPlayNetworkHandler::setEntityPositionCallback(
    std::function<void(const ::network::packet::s2c::play::EntityPositionS2CPacket&)> callback) {
    entityPositionCallback_ = std::move(callback);
}

void ClientPlayNetworkHandler::setEntityVelocityCallback(
    std::function<void(const ::network::packet::s2c::play::EntityVelocityS2CPacket&)> callback) {
    entityVelocityCallback_ = std::move(callback);
}

void ClientPlayNetworkHandler::setEntityHeadYawCallback(
    std::function<void(const ::network::packet::s2c::play::EntitySetHeadYawS2CPacket&)> callback) {
    entityHeadYawCallback_ = std::move(callback);
}

void ClientPlayNetworkHandler::setEntityStatusCallback(
    std::function<void(const ::network::packet::s2c::play::EntityStatusS2CPacket&)> callback) {
    entityStatusCallback_ = std::move(callback);
}

void ClientPlayNetworkHandler::setStatisticsCallback(
    std::function<void(const ::network::packet::s2c::play::StatisticsS2CPacket&)> callback) {
    statisticsCallback_ = std::move(callback);
}

void ClientPlayNetworkHandler::setWorldTimeCallback(
    std::function<void(std::int64_t, std::int64_t)> callback) {
    worldTimeCallback_ = std::move(callback);
}

void ClientPlayNetworkHandler::setWeatherCallback(
    std::function<void(int, float)> callback) {
    weatherCallback_ = std::move(callback);
}

void ClientPlayNetworkHandler::setEntitySpawnCallback(
    std::function<void(const ::network::packet::s2c::play::EntitySpawnS2CPacket&)> callback) {
    entitySpawnCallback_ = std::move(callback);
}

void ClientPlayNetworkHandler::setEntityDespawnCallback(
    std::function<void(const ::network::packet::s2c::play::EntityDespawnS2CPacket&)> callback) {
    entityDespawnCallback_ = std::move(callback);
}

void ClientPlayNetworkHandler::setInventorySlotUpdateCallback(
    std::function<void(int, const inventory::ItemStack&)> callback) {
    inventorySlotUpdateCallback_ = std::move(callback);
}

void ClientPlayNetworkHandler::setHeldItemChangeCallback(std::function<void(int)> callback) {
    heldItemChangeCallback_ = std::move(callback);
}

void ClientPlayNetworkHandler::setHealthUpdateCallback(
    std::function<void(float, int, float, int)> callback) {
    healthUpdateCallback_ = std::move(callback);
}

void ClientPlayNetworkHandler::setExperienceUpdateCallback(
    std::function<void(float, int, int)> callback) {
    experienceUpdateCallback_ = std::move(callback);
}

void ClientPlayNetworkHandler::setDimensionChangeCallback(
    std::function<void(const ::network::packet::s2c::play::DimensionChangeS2CPacket&)> callback) {
    dimensionChangeCallback_ = std::move(callback);
}

void ClientPlayNetworkHandler::setContainerInventoryCallback(
    std::function<void(int, const std::vector<std::pair<int, inventory::ItemStack>>&)> callback) {
    containerInventoryCallback_ = std::move(callback);
}

void ClientPlayNetworkHandler::setContainerSlotUpdateCallback(
    std::function<void(int, int, const inventory::ItemStack&)> callback) {
    containerSlotUpdateCallback_ = std::move(callback);
}

void ClientPlayNetworkHandler::setContainerPropertyUpdateCallback(
    std::function<void(const ::network::packet::s2c::play::ContainerPropertyUpdateS2CPacket&)> callback) {
    containerPropertyUpdateCallback_ = std::move(callback);
}

void ClientPlayNetworkHandler::setContainerCloseCallback(
    std::function<void(int)> callback) {
    containerCloseCallback_ = std::move(callback);
}

void ClientPlayNetworkHandler::setExplosionCallback(
    std::function<void(const ::network::packet::s2c::play::ExplosionS2CPacket&)> callback) {
    explosionCallback_ = std::move(callback);
}

void ClientPlayNetworkHandler::setParticleCallback(
    std::function<void(const ::network::packet::s2c::play::ParticleS2CPacket&)> callback) {
    particleCallback_ = std::move(callback);
}

void ClientPlayNetworkHandler::setWorldEventCallback(
    std::function<void(const ::network::packet::s2c::play::WorldEventS2CPacket&)> callback) {
    worldEventCallback_ = std::move(callback);
}

void ClientPlayNetworkHandler::setUnloadChunkCallback(
    std::function<void(const ::network::packet::s2c::play::UnloadChunkS2CPacket&)> callback) {
    unloadChunkCallback_ = std::move(callback);
}

void ClientPlayNetworkHandler::setPlayerListCallback(
    std::function<void(const ::network::packet::s2c::play::PlayerListS2CPacket&)> callback) {
    playerListCallback_ = std::move(callback);
}

void ClientPlayNetworkHandler::setEntityEquipmentCallback(
    std::function<void(const ::network::packet::s2c::play::EntityEquipmentS2CPacket&)> callback) {
    equipmentCallback_ = std::move(callback);
}

void ClientPlayNetworkHandler::setMapUpdateCallback(
    std::function<void(const ::network::packet::s2c::play::MapUpdateS2CPacket&)> callback) {
    mapUpdateCallback_ = std::move(callback);
}

void ClientPlayNetworkHandler::setAdvancementsCallback(
    std::function<void(const ::network::packet::s2c::play::AdvancementsS2CPacket&)> callback) {
    advancementsCallback_ = std::move(callback);
}

void ClientPlayNetworkHandler::setSelectAdvancementTabCallback(
    std::function<void(bool, const std::string&)> callback) {
    selectAdvancementTabCallback_ = std::move(callback);
}

std::vector<std::string> ClientPlayNetworkHandler::commandTreeLiteralSuggestions(
    const std::string& input) {
    std::vector<std::string> out;
    if (input.empty() || input.front() != '/') return out;

    std::shared_ptr<const ::network::packet::s2c::play::CommandTreeS2CPacket> tree;
    {
        std::lock_guard<std::mutex> lock(commandTreeMutex_);
        tree = commandTree_;
    }
    if (!tree || tree->nodes.empty() ||
        tree->rootIndex < 0 || tree->rootIndex >= static_cast<int>(tree->nodes.size())) {
        return out;
    }

    // Split the command (without the leading '/') into whitespace tokens.
    const std::string_view body = std::string_view(input).substr(1);
    std::vector<std::pair<std::size_t, std::size_t>> tokens; // offset,length
    std::size_t pos = 0;
    while (pos <= body.size()) {
        while (pos < body.size() && body[pos] == ' ') ++pos;
        const std::size_t start = pos;
        while (pos < body.size() && body[pos] != ' ') ++pos;
        if (pos > start) tokens.emplace_back(start, pos - start);
        if (pos >= body.size()) break;
    }
    if (tokens.empty()) return out;

    // Walk literal children for every completed token (all but the last).
    int nodeIndex = tree->rootIndex;
    for (std::size_t t = 0; t + 1 < tokens.size(); ++t) {
        const std::string token(body.substr(tokens[t].first, tokens[t].second));
        int next = -1;
        for (const int child : tree->nodes[static_cast<std::size_t>(nodeIndex)].children) {
            if (child < 0 || child >= static_cast<int>(tree->nodes.size())) continue;
            const auto& childNode = tree->nodes[static_cast<std::size_t>(child)];
            if (!childNode.isArgument && childNode.name == token) {
                next = child;
                break;
            }
        }
        if (next < 0) return out; // argument node or unknown literal: defer to server
        nodeIndex = next;
    }

    // Complete the final (partial) token against literal children.
    const auto& last = tokens.back();
    const std::string prefix(body.substr(last.first, last.second));
    const std::size_t inputPrefixLen = 1 + last.first; // keep the leading '/'
    for (const int child : tree->nodes[static_cast<std::size_t>(nodeIndex)].children) {
        if (child < 0 || child >= static_cast<int>(tree->nodes.size())) continue;
        const auto& childNode = tree->nodes[static_cast<std::size_t>(child)];
        if (childNode.isArgument) continue;
        if (childNode.name.rfind(prefix, 0) != 0) continue;
        out.push_back(input.substr(0, inputPrefixLen) + childNode.name);
    }
    std::sort(out.begin(), out.end());
    out.erase(std::unique(out.begin(), out.end()), out.end());
    return out;
}

} // namespace client::network
