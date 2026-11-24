#pragma once

#include "client/gui/Screen.h"
#include "client/gui/ChatScreen.h"
#include "client/ClientPlayerEntity.h"
#include "client/ClientWorld.h"
#include "entity/PassiveAnimalEntity.h"
#include "entity/ItemEntity.h"
#include "client/GameOptions.h"
#include "network/Packets.h"
#include "world/Dimension.h"
#include "network/packet/PlayerActionC2SPacket.h"
#include "render/GameRenderer.h"
#include "render/WorldRenderer.h"
#include "inventory/PlayerInventory.h"
#include "client/gui/hud/InGameHud.h"
#include "util/math/BlockPos.h"

#include <array>
#include <atomic>
#include <chrono>
#include <deque>
#include <filesystem>
#include <functional>
#include <future>
#include <memory>
#include <mutex>
#include <optional>
#include <set>
#include <string>
#include <unordered_map>
#include <unordered_set>

namespace Render { class Window; }
namespace world { class WorldSaveHandler; struct SavedPlayerPosition; }
namespace util { namespace math { class BlockPos; } }

namespace client { class IntegratedClient; }
namespace Client::Gui {

namespace Screens::InGame { class CraftingScreen; class ChestScreen; }

/**
 * The main in-game screen. Owns the GameRenderer and world snapshot, handles
 * player movement (WASD + mouse look), opens the pause menu on Escape, and
 * re-fetches terrain chunks as the player moves.
 */
class InGameScreen final : public Screen {
public:
    using ReturnToTitleCallback = std::function<void()>;
    using OpenScreenCallback    = std::function<void(std::shared_ptr<Screen>)>;

    InGameScreen(Render::Window& window,
                 std::shared_ptr<Render::GameRenderer> gameRenderer,
                 std::shared_ptr<client::IntegratedClient> integratedClient,
                 std::shared_ptr<network::WorldSnapshot> snapshot,
                 std::shared_ptr<world::WorldSaveHandler> saveHandler,
                 GameOptions& gameOptions,
                 int clientViewDistance,
                 double spawnX, double spawnY, double spawnZ,
                 float spawnYaw, float spawnPitch, std::string playerUuid,
                 std::string gameMode, std::string levelName,
                 std::int64_t worldSeed,
                 int worldSpawnX, int worldSpawnY, int worldSpawnZ,
                 double mouseSensitivity, bool invertYMouse,
                 ReturnToTitleCallback returnToTitle,
                 OpenScreenCallback openScreen,
                 const ::world::SavedPlayerPosition* savedPlayer = nullptr,
                 std::filesystem::path worldIconPath = {},
                 bool hardcore = false);

    void init(int width, int height) override;
    void removed() override;
    void tick() override;
    void render(const DrawContext& context, double mouseX, double mouseY) override;
    bool keyPressed(int key) override;
    bool charTyped(char character) override;
    bool mouseClicked(double mouseX, double mouseY, int button) override;
    bool mouseScrolled(double amount) override;
    bool mouseReleased(double mouseX, double mouseY, int button) override;
    bool shouldCloseOnEscape() const override { return false; }
    void setClientViewDistance(int distance);

    // Called by MinecraftClient::render() so terrain stays visible behind the pause menu.
    void renderWorld();
    // Port of Java GameRenderer.updateWorldIcon: once terrain is rendered and
    // no icon.png exists yet, capture the framebuffer as the world's icon.
    void updateWorldIcon();

private:
    struct LoadedChunk {
        int chunkX = 0;
        int chunkZ = 0;
        int dimension = 0;
        std::vector<std::uint16_t> blocks;
        std::vector<std::uint8_t> biomes;
    };

    struct ChunkLoadQueue {
        std::mutex mutex;
        std::deque<LoadedChunk> chunks;
        // Chunks that arrived outside the current snapshot bounds. They are
        // held here (not cycled through `chunks`) and re-checked every tick —
        // unbounded requeue used to spin hundreds of stale entries forever.
        std::deque<LoadedChunk> heldChunks;
        struct BlockUpdate {
            int x = 0;
            int y = 0;
            int z = 0;
            std::uint16_t state = 0;
            int dimension = 0;
        };
        struct PlayerPositionUpdate {
            double x = 0.0;
            double y = 0.0;
            double z = 0.0;
            float yaw = 0.0f;
            float pitch = 0.0f;
        };
        struct EntityDamageUpdate {
            int entityId = 0;
            float health = 0.0f;
            bool dead = false;
            double x = 0.0;
            double y = 0.0;
            double z = 0.0;
            double velocityX = 0.0;
            double velocityY = 0.0;
            double velocityZ = 0.0;
            bool critical = false;
            bool strong = false;
            bool sprintKnockback = false;
        };
        struct EntityPositionUpdate {
            int entityId = 0;
            double x = 0.0;
            double y = 0.0;
            double z = 0.0;
            float yaw = 0.0f;
            float pitch = 0.0f;
            bool onGround = false;
        };
        struct EntityVelocityUpdate {
            int entityId = 0;
            double x = 0.0;
            double y = 0.0;
            double z = 0.0;
        };
        struct EntitySpawnUpdate {
            int entityId = 0;
            int kind = 0;
            double x = 0.0;
            double y = 0.0;
            double z = 0.0;
            int dimension = 0;
            bool showBottom = true;
        };
        struct InventorySlotUpdate {
            int slot = 0;
            inventory::ItemStack stack;
        };
        struct DroppedItemSpawnUpdate {
            int entityId = 0;
            int itemId = 0;
            int count = 1;
            double x = 0.0;
            double y = 0.0;
            double z = 0.0;
            int dimension = 0;
        };
        struct VitalsUpdate {
            float health = 20.0f;
            int food = 20;
            float saturation = 5.0f;
            int air = 300;
        };
        struct BossBarUpdate {
            std::int64_t uuid = 0;
            std::uint8_t action = 0;
            std::string title;
            float health = 1.0f;
            std::uint8_t color = 0;
            std::uint8_t style = 0;
        };
        struct OpenChestUpdate {
            int x = 0;
            int y = 0;
            int z = 0;
            int syncId = 0;
            int containerSlots = 27;
            std::string title;
            std::vector<inventory::ItemStack> items;
        };
        struct ContainerInventoryUpdate {
            int syncId = 0;
            std::vector<std::pair<int, inventory::ItemStack>> slots;
        };
        struct ContainerSlotUpdate {
            int windowSlot = 0;
            inventory::ItemStack stack;
        };
        struct OpenCraftingUpdate {
            int x = 0;
            int y = 0;
            int z = 0;
            std::array<inventory::ItemStack, 9> grid{};
            inventory::ItemStack result;
        };
        struct CraftingResultUpdate {
            inventory::ItemStack result;
        };
        struct CraftingCursorUpdate {
            inventory::ItemStack carried;
        };
        struct RemotePlayerSpawnUpdate {
            int entityId = 0;
            double x = 0.0;
            double y = 0.0;
            double z = 0.0;
            float yaw = 0.0f;
            float pitch = 0.0f;
            int dimension = 0;
        };
        std::deque<BlockUpdate> blockUpdates;
        std::deque<EntityDamageUpdate> entityDamageUpdates;
        std::deque<EntityPositionUpdate> entityPositionUpdates;
        std::deque<EntityVelocityUpdate> entityVelocityUpdates;
        std::deque<EntitySpawnUpdate> entitySpawnUpdates;
        // Spawns received for a dimension the client hasn't switched to
        // yet (same race as heldChunks): promoted once dimension_ matches.
        std::deque<EntitySpawnUpdate> heldEntitySpawns;
        std::deque<DroppedItemSpawnUpdate> heldDroppedItemSpawns;
        std::deque<int> entityDespawnIds;
        std::deque<InventorySlotUpdate> inventorySlotUpdates;
        std::deque<DroppedItemSpawnUpdate> droppedItemSpawns;
        std::deque<BossBarUpdate> bossBarUpdates;
        std::deque<OpenChestUpdate> openChestUpdates;
        std::deque<ContainerInventoryUpdate> containerInventoryUpdates;
        std::deque<ContainerSlotUpdate> containerSlotUpdates;
        std::deque<int> containerCloseSyncIds;
        std::deque<OpenCraftingUpdate> openCraftingUpdates;
        std::deque<CraftingResultUpdate> craftingResultUpdates;
        std::deque<CraftingCursorUpdate> craftingCursorUpdates;
        std::deque<RemotePlayerSpawnUpdate> remotePlayerSpawns;
        std::optional<VitalsUpdate> vitals;
        std::optional<PlayerPositionUpdate> playerPosition;
        std::optional<int> gameModeId;
        std::optional<int> heldItemSlot;
        // world::Dimension ordinal reported by DimensionChangeS2CPacket.
        std::optional<int> pendingDimension;
    };

    struct ChatMessageQueue {
        std::mutex mutex;
        std::deque<std::string> messages;
    };

    void openPauseMenu();
    void openInventoryScreen();
    void openChestScreen(const ChunkLoadQueue::OpenChestUpdate& update);
    void openCraftingScreen(const ChunkLoadQueue::OpenCraftingUpdate& update);
    void openDeathScreen();
    void maybeRechunk();
    void prepareSnapshot(int centerChunkX, int centerChunkZ, int radius);
    void startChunkLoad(int centerChunkX, int centerChunkZ, int radius);
    void applyLoadedChunks();
    void applyBlockUpdates();
    // Client-side prediction: apply a block change to the local snapshot
    // immediately (like Java's client world) instead of waiting for the
    // server's BlockUpdateS2CPacket round trip.
    void predictBlock(int x, int y, int z, std::uint16_t state);
    void applyChatMessages();
    void applyPlayerPositionUpdate();
    void applyGameModeUpdate();
    void applyVitalsUpdate();
    void spawnPassiveAnimals();
    void spawnPassiveAnimalsForChunk(int chunkX, int chunkZ, const std::vector<std::uint16_t>& blocks);
    void applyEntityDamageUpdates();
    void applyEntityPositionUpdates();
    void applyEntityVelocityUpdates();
    void applyEntitySpawnUpdates();
    void applyEntityDespawnUpdates();
    void applyInventorySlotUpdates();
    void applyHeldItemUpdate();
    void applyDroppedItemSpawnUpdates();
    void applyBossBarUpdates();
    void applyOpenChestUpdates();
    void applyContainerInventoryUpdates();
    void applyContainerSlotUpdates();
    void applyContainerCloseUpdates();
    void applyOpenCraftingUpdates();
    void applyCraftingResultUpdates();
    void applyCraftingCursorUpdates();
    void applyRemotePlayerSpawns();
    // Dimension travel (Java ClientPlayerEntity: on dimension change the
    // client drops its world and respawns the chunk stream).
    void applyDimensionChange();
    bool isPlayerDead() const;
    void unloadChunksOutsideViewDistance();
    void openChatScreen(bool commandMode);
    void markBlockAndAdjacentChunksDirty(int worldX, int worldZ);
    void markChunkAndAdjacentChunksDirty(int chunkX, int chunkZ);
    void sendBlockAction(network::packet::c2s::play::PlayerActionC2SPacket::Action action,
                         const Math::BlockPos& pos, Math::Direction side);
    struct BlockRaycastHit {
        Math::BlockPos pos;
        Math::Direction side;
        float hitX = 0.5f;
        float hitY = 0.5f;
        float hitZ = 0.5f;
    };
    std::optional<BlockRaycastHit> raycastBlock(double maxDistance) const;
    struct AnimalRaycastHit {
        std::shared_ptr<entity::PassiveAnimalEntity> animal;
        double distance = 0.0;
    };
    std::optional<AnimalRaycastHit> raycastAnimal(double maxDistance) const;
    // Entities only exist visually once their chunk's blocks have arrived —
    // spawn packets can beat the chunk data, which used to leave animals
    // floating over ungenerated terrain (and made them un-hittable ghosts).
    bool isEntityChunkReady(double x, double z) const;
    bool tryAttackAnimal();
    bool tryAttackRemotePlayer();

    Render::Window& window_;
    std::shared_ptr<Render::GameRenderer> gameRenderer_;
    std::shared_ptr<client::IntegratedClient> integratedClient_;
    std::shared_ptr<network::WorldSnapshot> snapshot_;
    std::unique_ptr<client::ClientWorld> clientWorld_;
    client::ClientPlayerEntity player_;
    std::string playerUuid_;
    std::string gameMode_;
    std::string levelName_;
    Math::Vec3d blockRayOffset_{0.0, 0.0, 0.0};
    int spawnX_ = 0;
    int spawnY_ = 64;
    int spawnZ_ = 0;
    int worldSpawnX_ = 0;
    int worldSpawnY_ = 64;
    int worldSpawnZ_ = 0;
    std::shared_ptr<world::WorldSaveHandler> saveHandler_;
    int    cameraPerspective_ = 0; // 0=first, 1=third-back, 2=third-front (following Java)
    bool   showEntityHitboxes_ = false; // F3+B debug hitboxes
    double mouseSensitivity_ = 0.5;
    bool invertYMouse_ = false;

    std::int64_t worldSeed_ = 0;
    // world::Dimension ordinal the client snapshot currently represents.
    int dimension_ = 0;
    std::filesystem::path worldIconPath_;
    bool worldIconPresent_ = false;
    std::chrono::steady_clock::time_point lastWorldIconUpdate_{};
    int clientViewDistance_ = 12;
    bool viewDistanceChanged_ = false;
    int pendingSnapshotViewDistance_ = 0;
    bool initialMeshSubmitted_ = false;
    bool expandedSnapshotPrepared_ = false;
    std::vector<std::string> chatMessages_;
    std::vector<std::shared_ptr<entity::PassiveAnimalEntity>> passiveAnimals_;
    std::set<std::pair<int, int>> spawnedAnimalChunks_;
    // Latest server-reported animal transform; animals ease toward it instead
    // of snapping, which removes the teleport/shake from prediction drift.
    struct AnimalNetTarget {
        double x = 0.0;
        double y = 0.0;
        double z = 0.0;
        float yaw = 0.0f;
        float pitch = 0.0f;
        std::chrono::steady_clock::time_point lastUpdate{};
    };
    std::unordered_map<int, AnimalNetTarget> animalNetTargets_;
    bool receivedEntityPositions_ = false;
    bool receivedEntitySpawns_ = false;
    std::unordered_set<int> serverSpawnedAnimalIds_;
    bool miningHeld_ = false;
    bool lastSneakCommand_ = false;
    bool lastSprintCommand_ = false;
    std::optional<Math::BlockPos> miningPosition_;
    Math::Direction miningSide_ = Math::Direction::DOWN;
    double miningProgress_ = 0.0;
    int swingTicks_ = 0;
    double attackRepeatProgress_ = 0.0;
    // Java ClientPlayerEntity.nextNauseaStrength: portal overlay strength,
    // +0.0125/tick inside a nether portal, -0.05/tick outside.
    float portalNausea_ = 0.0f;

    GameOptions& gameOptions_;

    ReturnToTitleCallback returnToTitle_;
    OpenScreenCallback    openScreen_;

    // Re-chunk: fire establish() on a background thread when the player walks
    // far enough from the current snapshot centre.
    std::shared_ptr<ChunkLoadQueue> chunkLoadQueue_ = std::make_shared<ChunkLoadQueue>();
    std::shared_ptr<ChatMessageQueue> chatMessageQueue_ = std::make_shared<ChatMessageQueue>();
    std::future<bool> pendingSnapshot_;
    int pendingCenterChunkX_ = 0;
    int pendingCenterChunkZ_ = 0;
    // Snapshot centre tracked to decide when to re-request
    int snapshotCentreX_ = 0;
    int snapshotCentreZ_ = 0;
    // Monotonically increasing revision so BlockRenderer always detects a new snapshot
    std::uint64_t nextRevision_ = 1;

    // Dropped item entities (loot) synced from the server.
    std::vector<std::shared_ptr<entity::ItemEntity>> droppedItems_;
    // Per-frame render subsets: only entities in loaded chunks (see
    // isEntityChunkReady). Rebuilt each frame before gameRenderer_->render.
    std::vector<std::shared_ptr<entity::PassiveAnimalEntity>> renderableAnimals_;
    std::vector<std::shared_ptr<entity::ItemEntity>> renderableItems_;
    // Other players synced from the server (Java PlayerSpawn + moves).
    struct RemotePlayer {
        int entityId = 0;
        double x = 0.0;
        double y = 0.0;
        double z = 0.0;
        float yaw = 0.0f;
        float pitch = 0.0f;
        int dimension = 0;
    };
    std::unordered_map<int, RemotePlayer> remotePlayers_;
    std::vector<Render::RemotePlayerView> renderableRemotePlayers_;
    // Server-authoritative health; <=0 shows the Java-style death screen.
    float playerHealth_ = 20.0f;
    bool deathScreenWasOpen_ = false;
    bool deathScreenOpened_ = false;
    bool hardcore_ = false;

    // Inventory and HUD
    std::shared_ptr<inventory::PlayerInventory> playerInventory_;
    std::unique_ptr<Client::Gui::Hud::InGameHud> inGameHud_;
    // Live crafting screen (if open) so server result/cursor updates can
    // reach it; expires when the screen closes.
    std::weak_ptr<Client::Gui::Screens::InGame::CraftingScreen> craftingScreen_;
    // Live container (chest GUI) screen and its Java window sync id, used to
    // route ContainerSlotUpdate/Inventory packets and ClickWindow replies.
    std::weak_ptr<Client::Gui::Screens::InGame::ChestScreen> chestScreen_;
    int containerSyncId_ = -1;
    std::int16_t containerTransactionId_ = 0;

};

} // namespace Client::Gui
