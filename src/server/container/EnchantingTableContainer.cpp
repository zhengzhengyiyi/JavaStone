#include "server/IntegratedServer.h"
#include "server/IntegratedServerInternal.h"
#include "server/IntegratedServerInternal.h"
#include "entity/EntityType.h"
#include "util/text/TextPackage.h"
#include "entity/EndCrystalEntity.h"
#include "entity/FireballEntity.h"
#include "enchantment/Enchantment.h"
#include "item/Item.h"
#include "item/FoodItem.h"
#include "item/PotionBrewing.h"
#include "util/Logger.h"
#include "server/command/LocateCommand.h"
#include "server/command/BlockNames.h"
#include "block/BlockClass.h"
#include "network/PacketByteBuf.h"
#include "network/packet/ChunkDataS2CPacket.h"
#include "network/packet/BlockUpdateS2CPacket.h"
#include "network/packet/EntityDamageS2CPacket.h"
#include "network/packet/EntityDespawnS2CPacket.h"
#include "network/packet/ContainerSlotUpdateS2CPacket.h"
#include "network/packet/ContainerPropertyUpdateS2CPacket.h"
#include "network/packet/SpawnEntityS2CPacket.h"
#include "network/packet/TeleportEntityS2CPacket.h"
#include "network/packet/PlayerPositionLookS2CPacket.h"
#include "network/packet/PlayerInteractItemC2SPacket.h"
#include "network/packet/UpdateHealthS2CPacket.h"
#include "network/packet/DroppedItemSpawnS2CPacket.h"
#include "network/packet/DimensionChangeS2CPacket.h"
#include "network/packet/BossBarS2CPacket.h"
#include "network/packet/OpenChestS2CPacket.h"
#include "network/packet/OpenCraftingTableS2CPacket.h"
#include "network/packet/OpenEnchantingTableS2CPacket.h"
#include "network/packet/OpenWrittenBookS2CPacket.h"
#include "network/packet/CooldownUpdateS2CPacket.h"
#include "network/packet/CraftingResultS2CPacket.h"
#include "network/packet/OpenMerchantS2CPacket.h"
#include "network/packet/ExperienceBarUpdateS2CPacket.h"
#include "network/packet/EntityVariantS2CPacket.h"
#include "network/packet/EntityEmoteS2CPacket.h"
#include "network/packet/StatusEffectsS2CPacket.h"
#include "network/packet/EntityStatusS2CPacket.h"
#include "village/PointOfInterest.h"
#include "network/packet/CraftingCursorS2CPacket.h"
#include "network/packet/ExplosionS2CPacket.h"
#include "network/packet/WorldTimeUpdateS2CPacket.h"
#include "world/ChestLoot.h"
#include "world/LootTables.h"
#include "world/RecipeManager.h"
#include "world/structure/StructureBootstrap.h"
#include "world/structure/StructureManager.h"
#include "world/gen/BiomeRegistry.h"
#include "world/structure/VillageGenerator.h"
#include "server/command/GameRule.h"
#include "block/Blocks.h"
#include "util/Random.h"
#include "util/math/BlockPos.h"
#include "world/WorldSaveHandler.h"
#include "inventory/ItemRegistry.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <limits>
#include <random>
#include <chrono>
#include <cstdio>
#include <iostream>
#include <thread>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

using namespace ::network::packet::s2c::play;

namespace server {


// ---- Enchanting-table container ----------------------------------------


int IntegratedServer::countBookshelves(int x, int y, int z) {
    // Java EnchantingTableContainer.onContentChanged bookshelf scan: for
    // each of the 8 horizontal neighbors the two cells toward the table
    // must be air, then shelves are probed two blocks out (six probes for
    // diagonal neighbors, two for axial ones).
    world::ServerWorld* world = worldFor(enchantDimension_);
    if (!world) return 0;
    auto isAir = [&](int bx, int by, int bz) {
        return world->getBlock(bx, by, bz) ==
               static_cast<std::uint16_t>(block::BlockId::AIR);
    };
    auto isBookshelf = [&](int bx, int by, int bz) {
        return block::Blocks::fromRawId(world->getBlock(bx, by, bz)).name ==
               "minecraft:bookshelf";
    };
    int count = 0;
    for (int j = -1; j <= 1; ++j) {
        for (int k = -1; k <= 1; ++k) {
            if ((j == 0 && k == 0) || !isAir(x + k, y, z + j) ||
                !isAir(x + k, y + 1, z + j))
                continue;
            if (isBookshelf(x + k * 2, y, z + j * 2)) ++count;
            if (isBookshelf(x + k * 2, y + 1, z + j * 2)) ++count;
            if (k == 0 || j == 0) continue;
            if (isBookshelf(x + k * 2, y, z + j)) ++count;
            if (isBookshelf(x + k * 2, y + 1, z + j)) ++count;
            if (isBookshelf(x + k, y, z + j * 2)) ++count;
            if (isBookshelf(x + k, y + 1, z + j * 2)) ++count;
        }
    }
    return count;
}



void IntegratedServer::updateEnchantingOffers() {
    // Java EnchantingTableContainer.onContentChanged: recompute the three
    // offer powers from the bookshelf count, then pick the displayed
    // enchant for each. The full roll list is regenerated on click with
    // the same seed, so nothing extra needs storing.
    {
        std::lock_guard<std::mutex> lock(enchantMutex_);
        if (!enchantOpen_) return;
        const bool ok = !enchantItem_.isEmpty() &&
                        enchantment::isEnchantableStack(enchantItem_);
        if (!ok) {
            enchantBookshelves_ = 0;
            for (int j = 0; j < 3; ++j) {
                enchantPower_[j] = 0;
                enchantId_[j] = -1;
                enchantLevel_[j] = -1;
            }
        } else {
            enchantBookshelves_ =
                countBookshelves(enchantX_, enchantY_, enchantZ_);
            std::mt19937 rng(static_cast<std::uint32_t>(enchantSeed_));
            for (int j = 0; j < 3; ++j) {
                enchantPower_[j] = enchantment::calculatePower(
                    rng, j, enchantBookshelves_, enchantItem_);
                enchantId_[j] = -1;
                enchantLevel_[j] = -1;
                if (enchantPower_[j] < j + 1) enchantPower_[j] = 0;
            }
            for (int j = 0; j < 3; ++j) {
                if (enchantPower_[j] <= 0) continue;
                // Java getRandomEnchantments: rng re-seeded per slot.
                std::mt19937 slotRng(
                    static_cast<std::uint32_t>(enchantSeed_ + j));
                auto rolls = enchantment::rollEnchantments(
                    slotRng, enchantItem_, enchantPower_[j], false);
                if (isBookStack(enchantItem_) && rolls.size() > 1) {
                    rolls.erase(rolls.begin() +
                                slotRng() % rolls.size());
                }
                if (rolls.empty()) continue;
                const auto& pick = rolls[slotRng() % rolls.size()];
                enchantId_[j] = pick.enchId;
                enchantLevel_[j] = pick.level;
            }
        }
    }
    sendEnchantingUpdate();
}



void IntegratedServer::sendEnchantingUpdate() {
    if (!networkHandler_) return;
    auto packet = std::make_shared<
        ::network::packet::s2c::play::OpenEnchantingTableS2CPacket>();
    {
        std::lock_guard<std::mutex> lock(enchantMutex_);
        if (!enchantOpen_) return;
        packet->blockX = enchantX_;
        packet->blockY = enchantY_;
        packet->blockZ = enchantZ_;
        packet->item = enchantItem_;
        packet->lapis = enchantLapis_;
        for (int j = 0; j < 3; ++j) {
            packet->offers[j].power = enchantPower_[j];
            packet->offers[j].enchId = enchantId_[j];
            packet->offers[j].enchLevel = enchantLevel_[j];
        }
    }
    {
        std::lock_guard<std::mutex> lock(playerStateMutex_);
        packet->playerXpLevel = experienceLevel_;
    }
    std::lock_guard<std::mutex> sendLock(networkSendMutex_);
    networkHandler_->sendPacket(packet);
}



void IntegratedServer::openEnchanting(::world::Dimension dimension,
                                      int x, int y, int z) {
    {
        std::lock_guard<std::mutex> lock(enchantMutex_);
        enchantOpen_ = true;
        enchantDimension_ = dimension;
        enchantX_ = x;
        enchantY_ = y;
        enchantZ_ = z;
        enchantItem_ = inventory::ItemStack{};
        enchantLapis_ = inventory::ItemStack{};
        if (enchantSeed_ == 0) {
            std::mt19937 rng(std::random_device{}());
            enchantSeed_ = static_cast<int>(rng());
        }
    }
    updateEnchantingOffers();
}



void IntegratedServer::handleSetEnchantingSlot(
    int slot, const inventory::ItemStack& stack) {
    {
        std::lock_guard<std::mutex> lock(enchantMutex_);
        if (!enchantOpen_) return;
        if (slot == 0) {
            // Java Slot.getMaxStackAmount() == 1 for the item slot.
            enchantItem_ = stack;
            if (enchantItem_.count > 1) enchantItem_.count = 1;
        } else if (slot == 1) {
            // Java canInsert: lapis lazuli only.
            if (!stack.isEmpty() && !isLapisStack(stack)) return;
            enchantLapis_ = stack;
        } else {
            return;
        }
    }
    updateEnchantingOffers();
}



void IntegratedServer::handleEnchantItem(int buttonIndex) {
    inventory::ItemStack item;
    inventory::ItemStack lapis;
    int power = 0;
    int lapisNeeded = buttonIndex + 1;
    {
        std::lock_guard<std::mutex> lock(enchantMutex_);
        if (!enchantOpen_ || buttonIndex < 0 || buttonIndex > 2) return;
        power = enchantPower_[buttonIndex];
        item = enchantItem_;
        lapis = enchantLapis_;
    }
    // Java onButtonClick gates.
    if (power <= 0 || item.isEmpty()) return;
    const bool creative = networkHandler_ &&
                          networkHandler_->gameModeId() == 3;
    int xpLevel = 0;
    {
        std::lock_guard<std::mutex> lock(playerStateMutex_);
        xpLevel = experienceLevel_;
    }
    if (!creative) {
        const int lapisCount = isLapisStack(lapis) ? lapis.count : 0;
        if (lapisCount < lapisNeeded) return;
        if (!(xpLevel >= lapisNeeded && xpLevel >= power)) return;
    }

    // Regenerate the offer's full roll list exactly like
    // EnchantingTableContainer.getRandomEnchantments (seed + slot).
    std::vector<enchantment::Roll> rolls;
    {
        std::lock_guard<std::mutex> lock(enchantMutex_);
        std::mt19937 slotRng(
            static_cast<std::uint32_t>(enchantSeed_ + buttonIndex));
        rolls = enchantment::rollEnchantments(
            slotRng, item, power, false);
        if (isBookStack(item) && rolls.size() > 1) {
            rolls.erase(rolls.begin() + slotRng() % rolls.size());
        }
    }
    if (rolls.empty()) return;

    // Java: books become enchanted_book items carrying
    // StoredEnchantments; everything else gets regular Enchantments.
    inventory::ItemStack result = item;
    const bool book = isBookStack(item);
    if (book) {
        const int bookId = enchantedBookItemId();
        if (bookId <= 0) return;
        result = inventory::ItemStack(bookId, 1, 0);
        for (const auto& roll : rolls)
            enchantment::addStoredEnchantment(result, roll.enchId,
                                              roll.level);
    } else {
        for (const auto& roll : rolls)
            enchantment::addEnchantment(result, roll.enchId, roll.level);
    }

    if (!creative) {
        // Java applyEnchantmentCosts(stack, id+1): deduct button-tier
        // levels and reroll the player's enchantmentTableSeed.
        {
            std::lock_guard<std::mutex> lock(playerStateMutex_);
            experienceLevel_ -= lapisNeeded;
            if (experienceLevel_ < 0) {
                experienceLevel_ = 0;
                experienceProgress_ = 0.0f;
                totalExperience_ = 0;
            }
        }
        {
            std::lock_guard<std::mutex> lock(enchantMutex_);
            enchantLapis_.count -= lapisNeeded;
            if (enchantLapis_.count <= 0) enchantLapis_ = inventory::ItemStack{};
            std::mt19937 rng(std::random_device{}());
            enchantSeed_ = static_cast<int>(rng());
            enchantItem_ = result;
        }
        sendExperienceUpdate();
        sendInventorySync();
    } else {
        std::lock_guard<std::mutex> lock(enchantMutex_);
        enchantItem_ = result;
    }
    // Java onContentChanged after the enchant: seed already rerolled, so
    // the offers refresh for the next click.
    updateEnchantingOffers();
    // Java EnchantingScreenHandler -> ENCHANTED_ITEM.trigger(player,
    // stack, levelsSpent).
    {
        server::advancement::TriggerContext ectx = advancementContext();
        ectx.itemId = result.item;
        ectx.itemCount = result.count;
        ectx.enchantLevels = power;
        fireAdvancements("enchanted_item", ectx);
    }
}



void IntegratedServer::handleBookUpdate(const inventory::ItemStack& book,
                                        bool signedBook, int hand,
                                        const std::string& playerName) {
    // Java ServerPlayNetworkHandler.onBookUpdate.
    const auto* writableDef =
        inventory::ItemRegistry::byIdentifier("minecraft:writable_book");
    const auto* writtenDef =
        inventory::ItemRegistry::byIdentifier("minecraft:written_book");
    if (!writableDef || !writtenDef) return;

    inventory::ItemStack result;
    int slotIndex = -1;
    {
        std::lock_guard<std::mutex> lock(inventoryMutex_);
        slotIndex = hand == 0 ? playerInventory_.getSelectedSlot()
                              : inventory::PlayerInventory::OFFHAND_INDEX;
        const inventory::ItemStack held =
            playerInventory_.getSlotByIndex(slotIndex);
        // Java: the sent stack and the held stack must both be writable
        // books or the update is ignored.
        if (book.item != writableDef->id || held.item != writableDef->id)
            return;
        if (!signedBook) {
            // Unsigned: only the "pages" tag is copied onto the held book.
            inventory::ItemStack updated = held;
            updated.bookPages = book.bookPages;
            playerInventory_.setSlotByIndex(slotIndex, updated);
            result = updated;
        } else {
            // Signed: writable_book -> written_book with author, title and
            // pages converted to JSON text components.
            inventory::ItemStack written(writtenDef->id, 1);
            written.bookPages.reserve(book.bookPages.size());
            for (const auto& page : book.bookPages) {
                Texts::LiteralText literal(page);
                written.bookPages.push_back(
                    Texts::Text::Serializer::toJson(literal));
            }
            std::string title = book.bookTitle;
            while (!title.empty() &&
                   (title.back() == ' ' || title.back() == '\t'))
                title.pop_back();
            while (!title.empty() &&
                   (title.front() == ' ' || title.front() == '\t'))
                title.erase(title.begin());
            written.bookTitle = title;
            written.bookAuthor = playerName;
            written.bookGeneration = 0;
            // WrittenBookItem.getName shows the title — surface it through
            // customName so tooltips/GUI labels pick it up.
            written.customName = title;
            playerInventory_.setSlotByIndex(slotIndex, written);
            result = written;
        }
    }
    (void)result;
    sendInventorySync();
}



void IntegratedServer::dropEnchantingContents() {
    // Java EnchantingTableContainer.close -> dropInventory: both slot
    // contents drop as item entities at the player.
    inventory::ItemStack item;
    inventory::ItemStack lapis;
    {
        std::lock_guard<std::mutex> lock(enchantMutex_);
        if (!enchantOpen_) return;
        enchantOpen_ = false;
        item = enchantItem_;
        lapis = enchantLapis_;
        enchantItem_ = inventory::ItemStack{};
        enchantLapis_ = inventory::ItemStack{};
    }
    double px = playerX_, py = playerY_, pz = playerZ_;
    {
        std::lock_guard<std::mutex> lock(playerStateMutex_);
        px = playerX_; py = playerY_; pz = playerZ_;
    }
    for (const auto& stack : {item, lapis}) {
        if (stack.isEmpty()) continue;
        // Merge into the inventory first (Java drops entities only for
        // what doesn't fit — dropInventory uses addStack which merges).
        bool fullyPlaced = false;
        {
            std::lock_guard<std::mutex> lock(inventoryMutex_);
            inventory::ItemStack remaining = stack;
            for (int i = 0; i < inventory::PlayerInventory::MAIN_SIZE &&
                            !remaining.isEmpty(); ++i) {
                auto& slot = playerInventory_.main[i];
                if (!slot.isEmpty() && slot.item == remaining.item &&
                    slot.count < slot.getMaxCount()) {
                    const int moved = std::min(
                        slot.getMaxCount() - slot.count, remaining.count);
                    slot.count += moved;
                    remaining.count -= moved;
                }
            }
            for (int i = 0; i < inventory::PlayerInventory::MAIN_SIZE &&
                            !remaining.isEmpty(); ++i) {
                auto& slot = playerInventory_.main[i];
                if (!slot.isEmpty()) continue;
                const int moved =
                    std::min(remaining.count, slot.getMaxCount());
                slot = inventory::ItemStack(remaining.item, moved,
                                            remaining.damage);
                slot.customName = remaining.customName;
                slot.enchantments = remaining.enchantments;
                slot.storedEnchantments = remaining.storedEnchantments;
                remaining.count -= moved;
            }
            fullyPlaced = remaining.isEmpty();
            if (!fullyPlaced)
                dropItemStack(remaining.item, remaining.count,
                              px, py + 0.5, pz);
        }
        (void)fullyPlaced;
    }
    sendInventorySync();
}

} // namespace server
