#pragma once

#include "client/gui/Screen.h"
#include "client/gui/ChatScreen.h"
#include "client/gui/ChatText.h"
#include "client/ClientPlayerEntity.h"
#include "client/ClientFx.h"
#include "client/ClientWorld.h"
#include "client/network/ClientPlayerInteractionManager.h"
#include "entity/PassiveAnimalEntity.h"
#include "entity/ItemEntity.h"
#include "client/GameOptions.h"
#include "network/Packets.h"
#include "world/Dimension.h"
#include "network/packet/PlayerActionC2SPacket.h"
#include "network/packet/StatisticsS2CPacket.h"
#include "network/packet/OpenEnchantingTableS2CPacket.h"
#include "network/packet/s2c/play/ParticleS2CPacket.h"
#include "network/packet/s2c/play/WorldEventS2CPacket.h"
#include "render/GameRenderer.h"
#include "render/WorldRenderer.h"
#include "inventory/PlayerInventory.h"
#include "village/VillagerData.h"
#include "client/gui/hud/InGameHud.h"
#include "client/gui/AdvancementStore.h"
#include "client/gui/screen/ingame/InventoryScreen.h"
#include "util/FrameProfiler.h"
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
#include <random>
#include <set>
#include <string>
#include <unordered_map>
#include <unordered_set>

namespace Render { class Window; }
namespace world { class WorldSaveHandler; struct SavedPlayerPosition; }
namespace util { namespace math { class BlockPos; } }

namespace client { class IntegratedClient; class ClientChunkManager; }
namespace client::input { class KeyboardInput; }
namespace Client::Gui {

namespace Screens::InGame { class CraftingScreen; class ChestScreen; class FurnaceScreen; class AnvilScreen; class BrewingStandScreen; class HopperScreen; class MerchantScreen; class EnchantScreen; class AbstractInventoryScreen; }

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
                 bool hardcore = false,
                 std::filesystem::path assetsRoot = {});
    ~InGameScreen() override;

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
    // Hides MinecraftClient's always-on FPS/MEM box while the F3 debug HUD
    // is up — the overlay carries the same info plus much more.
    bool showsPerformanceOverlay() const override { return !debugOverlay_; }
    void setClientViewDistance(int distance);
    // Server-assigned entity id for the local player (GameJoin.entityId);
    // needed to recognise EntityVelocityUpdate packets aimed at ourselves.
    void setOwnEntityId(std::int32_t id) { ownEntityId_ = id; player_.setId(id); }

    // Called by MinecraftClient::render() so terrain stays visible behind the pause menu.
    void renderWorld();
    // Java MinecraftClient.drawProfilerResults + FPS graph: drawn by
    // MinecraftClient::run inside the "fpsPie" profiler section, after the
    // screen render so it sits at the profiler root like vanilla.
    void renderProfilerCharts(const DrawContext& context);
    bool profilerChartsVisible() const {
        return showProfilerPie_ || showFpsGraph_;
    }
    // Port of Java GameRenderer.updateWorldIcon: once terrain is rendered and
    // no icon.png exists yet, capture the framebuffer as the world's icon.
    void updateWorldIcon();

private:
    struct ChunkLoadQueue {
        std::mutex mutex;
        struct PlayerPositionUpdate {
            double x = 0.0;
            double y = 0.0;
            double z = 0.0;
            float yaw = 0.0f;
            float pitch = 0.0f;
            int flags = 0;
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
            int fireTicks = 0;
        };
        struct EntityPositionUpdate {
            int entityId = 0;
            double x = 0.0;
            double y = 0.0;
            double z = 0.0;
            float yaw = 0.0f;
            float pitch = 0.0f;
            bool onGround = false;
            // Creeper fuse progress for the swell animation (0 = calm).
            float swell = 0.0f;
        };
        struct EntityVelocityUpdate {
            int entityId = 0;
            double x = 0.0;
            double y = 0.0;
            double z = 0.0;
            // Java LivingEntity.addVelocity (riptide) vs setVelocityClient.
            bool additive = false;
        };
        struct EntityHeadYawUpdate {
            int entityId = 0;
            float headYaw = 0.0f;
        };
        struct EntityStatusUpdate {
            int entityId = 0;
            int status = 0;
        };
        struct EntitySpawnUpdate {
            int entityId = 0;
            int kind = 0;
            double x = 0.0;
            double y = 0.0;
            double z = 0.0;
            int dimension = 0;
            bool showBottom = true;
            // Raw Java spawn yaw/pitch bytes — item frames recover their
            // facing direction from these (all other types ignore them).
            int yaw = 0;
            int pitch = 0;
        };
        struct EntityVariantUpdate {
            int entityId = 0;
            std::string variant;
        };
        struct EntityBeamTargetUpdate {
            int entityId = 0;
            bool has = false;
            int x = 0, y = 0, z = 0;
        };
        struct EntityEmoteUpdate {
            int entityId = 0;
            std::string emote;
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
        struct ExperienceOrbSpawnUpdate {
            int entityId = 0;
            double x = 0.0;
            double y = 0.0;
            double z = 0.0;
            int xpValue = 0;
        };
        struct ItemFrameUpdate {
            int entityId = 0;
            // -1 = field absent from this tracker update (keep previous).
            int itemId = -1;
            int count = 0;
            int mapId = -1;
            int rotation = -1;
        };
        struct VitalsUpdate {
            float health = 20.0f;
            int food = 20;
            float saturation = 5.0f;
            int air = 300;
        };
        // Java PlayerAbilitiesS2CPacket fields, queued from the network
        // thread and applied on the client tick.
        struct AbilitiesUpdate {
            bool invulnerable = false;
            bool flying = false;
            bool allowFlying = false;
            bool creativeMode = false;
            float flySpeed = 0.05f;
            float walkSpeed = 0.1f;
        };
        struct ExperienceUpdate {
            float progress = 0.0f;
            int level = 0;
            int total = 0;
        };
        struct BossBarUpdate {
            std::int64_t uuid = 0;
            std::uint8_t action = 0;
            std::string title;
            float health = 1.0f;
            std::uint8_t color = 0;
            std::uint8_t style = 0;
            std::uint8_t flags = 0;
        };
        // Java TitleS2CPacket: action ordinals 0=title 1=subtitle
        // 2=actionbar 3=times 4=clear 5=reset.
        struct TitleUpdate {
            std::int32_t action = 0;
            std::string title;      // §-formatted
            std::int32_t fadeIn = -1;
            std::int32_t stay = -1;
            std::int32_t fadeOut = -1;
        };
        struct PlayerKnockbackUpdate {
            double xMovement = 0.0;
            double zMovement = 0.0;
            float speed = 0.4f;
        };
        struct ScoreboardDisplayUpdate {
            std::int32_t position = 0;
            std::string objectiveName;
        };
        struct ScoreboardObjectiveUpdate {
            std::string name;
            std::int32_t action = 0;
            std::string displayTextJson;
            std::int32_t type = 0;
        };
        struct ScoreboardScoreUpdate {
            std::string entityName;
            std::int32_t action = 0;
            std::string objectiveName;
            std::int32_t value = 0;
            bool hasValue = false;
        };
        struct TeamsUpdate {
            std::string teamName;
            std::int32_t action = 0;
            std::string displayNameJson;
            std::string prefixJson;
            std::string suffixJson;
            std::int32_t flags = 0;
            std::int32_t nameTagVisibility = 0;
            std::int32_t color = 16;
            std::vector<std::string> players;
        };
        struct OpenChestUpdate {
            int x = 0;
            int y = 0;
            int z = 0;
            int syncId = 0;
            int containerSlots = 27;
            int containerType = -1;
            std::string title;
            std::vector<inventory::ItemStack> items;
        };
        struct ContainerInventoryUpdate {
            int syncId = 0;
            std::vector<std::pair<int, inventory::ItemStack>> slots;
        };
        struct ContainerSlotUpdate {
            int syncId = 0;
            int windowSlot = 0;
            inventory::ItemStack stack;
        };
        struct ContainerPropertyUpdate {
            int syncId = 0;
            int propertyId = 0;
            int value = 0;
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
        struct MerchantUpdate {
            int entityId = 0;
            std::string title;
            int level = 1;
            int experience = 0;
            std::vector<village::TradeOffer> offers;
        };
        struct EnchantUpdate {
            network::packet::s2c::play::OpenEnchantingTableS2CPacket packet;
        };
        // OpenWrittenBookS2CPacket: open BookScreen for the written_book
        // in this hand.
        struct OpenBookUpdate {
            int hand = 0;
        };
        struct RemotePlayerSpawnUpdate {
            int entityId = 0;
            std::string uuidHex;
            double x = 0.0;
            double y = 0.0;
            double z = 0.0;
            float yaw = 0.0f;
            float pitch = 0.0f;
            int dimension = 0;
        };
        struct PlayerListUpdate {
            int action = 0; // same ordinals as PlayerListS2CPacket
            std::string uuidHex;
            std::string name;
            std::string skinUrl;
            int gameMode = -1;
            int latency = 0;
        };
        struct EquipmentUpdate {
            int entityId = 0;
            int slot = 0;      // Java EquipmentSlot ordinal
            int itemId = 0;    // internal item id, 0 = empty hand/air
            int tintColor = -1; // leather dye RGB, -1 = untinted
        };
        struct ExplosionUpdate {
            double x = 0.0;
            double y = 0.0;
            double z = 0.0;
            float radius = 0.0f;
            float velX = 0.0f;
            float velY = 0.0f;
            float velZ = 0.0f;
        };
        std::deque<EntityDamageUpdate> entityDamageUpdates;
        std::deque<EntityPositionUpdate> entityPositionUpdates;
        std::deque<EntityVelocityUpdate> entityVelocityUpdates;
        std::deque<EntityHeadYawUpdate> entityHeadYawUpdates;
        std::deque<EntityStatusUpdate> entityStatusUpdates;
        // Server-pushed stats (StatisticsS2CPacket) awaiting merge into
        // stat::handler() on the UI thread.
        std::deque<network::packet::s2c::play::StatisticsS2CPacket::Entry> statUpdates;
        std::deque<ExplosionUpdate> explosionUpdates;
        // Java ParticleS2CPacket / WorldEventS2CPacket awaiting ClientFx.
        std::deque<network::packet::s2c::play::ParticleS2CPacket> particleUpdates;
        std::deque<network::packet::s2c::play::WorldEventS2CPacket> worldEventUpdates;
        std::deque<EntitySpawnUpdate> entitySpawnUpdates;
        // Spawns received for a dimension the client hasn't switched to
        // yet (same race as heldChunks): promoted once dimension_ matches.
        std::deque<EntitySpawnUpdate> heldEntitySpawns;
        std::deque<DroppedItemSpawnUpdate> heldDroppedItemSpawns;
        std::deque<int> entityDespawnIds;
        std::deque<EntityVariantUpdate> entityVariantUpdates;
        std::deque<EntityBeamTargetUpdate> entityBeamTargetUpdates;
        std::deque<EntityEmoteUpdate> entityEmoteUpdates;
        std::deque<InventorySlotUpdate> inventorySlotUpdates;
        std::deque<DroppedItemSpawnUpdate> droppedItemSpawns;
        std::deque<ExperienceOrbSpawnUpdate> experienceOrbSpawns;
        std::deque<ItemFrameUpdate> itemFrameUpdates;
        std::deque<BossBarUpdate> bossBarUpdates;
        std::deque<TitleUpdate> titleUpdates;
        std::deque<PlayerKnockbackUpdate> playerKnockbackUpdates;
        std::deque<ScoreboardDisplayUpdate> scoreboardDisplayUpdates;
        std::deque<ScoreboardObjectiveUpdate> scoreboardObjectiveUpdates;
        std::deque<ScoreboardScoreUpdate> scoreboardScoreUpdates;
        std::deque<TeamsUpdate> teamsUpdates;
        // Advancement registry packets applied wholesale on the main thread.
        std::deque<network::packet::s2c::play::AdvancementsS2CPacket> advancementPackets;
        struct AdvancementTabSelect {
            bool hasTab = false;
            std::string tabId;
        };
        std::deque<AdvancementTabSelect> advancementTabSelects;
        std::deque<OpenChestUpdate> openChestUpdates;
        std::deque<ContainerInventoryUpdate> containerInventoryUpdates;
        std::deque<ContainerSlotUpdate> containerSlotUpdates;
        std::deque<ContainerPropertyUpdate> containerPropertyUpdates;
        std::deque<int> containerCloseSyncIds;
        std::deque<OpenCraftingUpdate> openCraftingUpdates;
        std::deque<CraftingResultUpdate> craftingResultUpdates;
        std::deque<CraftingCursorUpdate> craftingCursorUpdates;
        std::deque<MerchantUpdate> merchantUpdates;
        std::deque<EnchantUpdate> enchantUpdates;
        std::deque<OpenBookUpdate> openBookUpdates;
        std::deque<RemotePlayerSpawnUpdate> remotePlayerSpawns;
        std::deque<PlayerListUpdate> playerListUpdates;
        std::deque<EquipmentUpdate> equipmentUpdates;
        std::optional<VitalsUpdate> vitals;
        std::optional<ExperienceUpdate> experience;
        std::optional<PlayerPositionUpdate> playerPosition;
        std::optional<int> gameModeId;
        std::optional<AbilitiesUpdate> abilities;
        std::optional<int> heldItemSlot;
        // WorldTimeUpdateS2CPacket (latest wins) and GameStateChange weather
        // reasons, queued from the network thread and applied on tick.
        std::optional<double> worldTimeOfDay;
        std::deque<std::pair<int, float>> weatherUpdates;
        // GameStateChangeS2CPacket GAME_WON values (End->Overworld exit);
        // 1.0 opens the credits roll on the UI thread.
        std::deque<float> gameWonValues;
    };

    struct ChatMessageQueue {
        std::mutex mutex;
        std::deque<ChatMessage> messages;
    };

    void openPauseMenu();
    // Java keyAdvancements (default L) + the pause-menu button share this.
    // backHandler runs when the screen closes (ESC or L).
    void openAdvancementsScreen(std::function<void()> backHandler);
    void openInventoryScreen();
    void openChestScreen(const ChunkLoadQueue::OpenChestUpdate& update);
    void openCraftingScreen(const ChunkLoadQueue::OpenCraftingUpdate& update);
    void openMerchantScreen(const ChunkLoadQueue::MerchantUpdate& update);
    void openEnchantScreen(const ChunkLoadQueue::EnchantUpdate& update);
    void applyEnchantUpdates();
    // Writable book (Java ClientPlayerEntity.openEditBookScreen): opens
    // the BookEditScreen for a writable_book stack in the given hand.
    void openBookEditScreen(const inventory::ItemStack& book, int hand);
    // Written book (Java ClientPlayNetworkHandler.onOpenWrittenBook):
    // opens the read-only BookScreen for the written_book in this hand.
    void openWrittenBookScreen(int hand);
    void applyOpenBookUpdates();
    void openDeathScreen();
    void applyChatMessages();
    void applyPlayerPositionUpdate();
    void applyGameModeUpdate();
    void applyAbilitiesUpdate();
    // Java ClientPlayNetworkHandler GAME_WON: opens CreditsScreen on the
    // first End->Overworld crossing (value 1.0).
    void applyGameWonUpdates();
    void applyVitalsUpdate();
    void applyExperienceUpdate();
    void spawnPassiveAnimals();
    void spawnPassiveAnimalsForChunk(int chunkX, int chunkZ, const std::vector<std::uint16_t>& blocks);
    void applyEntityDamageUpdates();
    void applyEntityPositionUpdates();
    void applyEntityVelocityUpdates();
    void applyEntityHeadYawUpdates();
    void applyEntityStatusUpdates();
    void applyStatUpdates();
    void applyExplosionUpdates();
    void applyParticleUpdates();
    void applyWorldEventUpdates();
    void applyEntitySpawnUpdates();
    void applyEntityDespawnUpdates();
    void applyEntityVariantUpdates();
    void applyEntityBeamTargetUpdates();
    void applyEntityEmoteUpdates();
    void applyInventorySlotUpdates();
    void applyHeldItemUpdate();
    void applyDroppedItemSpawnUpdates();
    void applyExperienceOrbSpawnUpdates();
    void applyItemFrameUpdates();
    void applyWorldTimeUpdate();
    void applyWeatherUpdates();
    void applyBossBarUpdates();
    void applyTitleUpdates();
    void applyPlayerKnockbackUpdates();
    void applyScoreboardUpdates();
    // Applies queued ClientboundUpdateAdvancementsPacket payloads to
    // advancementStore_ and queues HUD toasts for newly-completed
    // advancements; also applies server tab selections.
    void applyAdvancementUpdates();
    // Rebuilds the HUD sidebar snapshot (title + sorted entries) and pushes
    // it to InGameHud after any scoreboard/team change.
    void refreshScoreboardHud();
    // Team-aware nametag text: "prefix<name>suffix" in the team color as a
    // §-formatted string. Returns remote.name unchanged when unteamed.
    std::string teamFormattedName(const std::string& playerName) const;
    void applyOpenChestUpdates();
    void applyContainerInventoryUpdates();
    void applyContainerSlotUpdates();
    void applyContainerPropertyUpdates();
    void applyContainerCloseUpdates();
    void applyOpenCraftingUpdates();
    void applyCraftingResultUpdates();
    void applyCraftingCursorUpdates();
    void applyMerchantUpdates();
    // Drains the screen-facing network queues (inventory slots, container
    // slots/properties/close, crafting result/cursor) once per rendered
    // frame instead of once per 20 TPS tick, so GUIs react immediately.
    // Safe to call from both tick() and renderWorld() — each apply swaps
    // its deque, so the second call is a no-op.
    void drainScreenSync();
    void applyRemotePlayerSpawns();
    void applyPlayerListUpdates();
    void applyEquipmentUpdates();
    // Java PlayerListHud: hold-Tab overlay listing every player in columns.
    void renderPlayerList(const DrawContext& context);
    // Java DebugHud (F3): two-column debug text over the world.
    void renderDebugOverlay(const DrawContext& context);
    void renderProfilerPie(const DrawContext& context);
    void renderFpsGraph(const DrawContext& context);
    // Advances each remote player's limbAngle/limbDistance from its per-tick
    // movement delta (Java LivingEntity.updateLimbs).
    void updateRemotePlayerLimbs();
    // Returns the absolute path of a cached skin PNG for the given Mojang
    // skin URL, downloading it in the background on first request. Empty
    // string while the download is in flight or after failure.
    std::string requestSkinTexture(const std::string& url, const std::string& uuidHex);
    // Dimension travel (Java ClientPlayerEntity: on dimension change the
    // client drops its world and respawns the chunk stream).
    void applyDimensionChange();
    bool isPlayerDead() const;
    void unloadChunksOutsideViewDistance();
    void openChatScreen(bool commandMode);
    void markBlockAndAdjacentChunksDirty(int worldX, int worldZ);
    void markChunkAndAdjacentChunksDirty(int chunkX, int chunkZ);
    // Java GameRenderer.updateTargetedEntity's entity half: nearest
    // attackable entity within reach (animals + remote players), resolved
    // to its network id for the interaction manager.
    std::optional<client::network::ClientPlayerInteractionManager::EntityHitResult>
        pickEntityTarget(double reach) const;
    // Entities only exist visually once their chunk's blocks have arrived —
    // spawn packets can beat the chunk data, which used to leave animals
    // floating over ungenerated terrain (and made them un-hittable ghosts).
    bool isEntityChunkReady(double x, double z) const;

    Render::Window& window_;
    std::shared_ptr<Render::GameRenderer> gameRenderer_;
    std::shared_ptr<client::IntegratedClient> integratedClient_;
    // Chunk pipeline lives in ClientChunkManager; snapshot_ is a const
    // reference to the manager's shared_ptr so all ~50 read sites keep
    // working while every write (rechunk, block updates, dimension
    // change) stays inside the manager where revision/dirty bookkeeping
    // belongs.
    std::shared_ptr<client::ClientChunkManager> chunkManager_;
    const std::shared_ptr<network::WorldSnapshot>& snapshot_;
    std::unique_ptr<client::ClientWorld> clientWorld_;
    client::ClientPlayerEntity player_;
    std::string playerUuid_;
    std::string gameMode_;
    std::string levelName_;
    int spawnX_ = 0;
    int spawnY_ = 64;
    int spawnZ_ = 0;
    int worldSpawnX_ = 0;
    int worldSpawnY_ = 64;
    int worldSpawnZ_ = 0;
    std::shared_ptr<world::WorldSaveHandler> saveHandler_;
    int    cameraPerspective_ = 0; // 0=first, 1=third-back, 2=third-front (following Java)
    bool   showEntityHitboxes_ = false; // F3+B debug hitboxes
    bool   debugOverlay_ = false;       // F3 debug HUD toggle
    // Java Keyboard.switchF3State: F3 toggles the debug HUD on release, and
    // only when no F3+key combo fired during the hold. Combo keys are added
    // to f3SwallowedKeys_ so the movement poll treats them as unpressed
    // until they are physically released (Java consumes the press event).
    bool f3WasDown_ = false;
    bool f3ComboUsed_ = false;
    std::unordered_set<int> f3SwallowedKeys_;
    // Local FPS sampler for the debug overlay (the client's own counter is
    // private to MinecraftClient).
    double debugFps_ = 0.0;
    std::uint64_t debugFrames_ = 0;
    std::chrono::steady_clock::time_point debugFpsSampleTime_{};
    // F3+1: reduced debug info (Java's debugReducedInfo).
    bool debugReducedInfo_ = false;
    // F3+2: profiler pie chart overlay (Java's debugProfilerEnabled —
    // Shift+F3 in 1.16; F3+2 kept as a convenience alias).
    bool showProfilerPie_ = false;
    // F3+3: rolling FPS history graph (Java's debugTpsEnabled — Alt+F3).
    bool showFpsGraph_ = false;
    // F3+0-9 while the pie is up: drills into profiler sections like
    // Java's openProfilerSection — debugPiePath_ is the '\x1e'-joined path
    // of section names from the root ("" = root, "0" pops one level).
    std::string debugPiePath_;
    // Per-frame instant FPS samples for the F3+3 graph.
    std::deque<double> debugInstantFpsHistory_;
    std::chrono::steady_clock::time_point debugLastFrameTime_{};
    // Profiler pie: util::FrameProfiler accumulates Java-style named
    // sections across the frame; once per second tick() snapshots the
    // tree into debugPieTree_ and resets. The pie renders that tree with
    // Java's two percentage columns and F3+digit drill-down.
    util::FrameProfiler::Node debugPieTree_;
    std::chrono::steady_clock::time_point debugPieWindowStart_{};
    double mouseSensitivity_ = 0.5;
    bool invertYMouse_ = false;

    std::int64_t worldSeed_ = 0;
    // world::Dimension ordinal the client snapshot currently represents.
    int dimension_ = 0;
    // World clock + weather for sky/lighting (Java WorldInfo). timeOfDay
    // advances locally each tick (20 TPS) and is re-synced by
    // WorldTimeUpdateS2CPacket on real servers.
    double worldTimeTicks_ = 6000.0;
    // Raw (unbounded) timeOfDay from WorldTimeUpdateS2CPacket — moon phase
    // divides this by 24000 like Java DimensionType.method_28531.
    double worldTimeTotal_ = 6000.0;
    // Sleep overlay: set when a WorldTimeUpdate jumps the clock forward by
    // thousands of ticks (bed sleep skips the night). Counts up in tick();
    // -1 = hidden.
    double sleepOverlayTicks_ = -1.0;
    bool worldTimeSeen_ = false;
    float rainLevel_ = 0.0f, rainTarget_ = 0.0f;
    float thunderLevel_ = 0.0f, thunderTarget_ = 0.0f;
    std::int32_t ownEntityId_ = -1;
    std::filesystem::path worldIconPath_;
    // Asset root for texts/*.txt resources (credits roll).
    std::filesystem::path assetsRoot_;
    bool worldIconPresent_ = false;
    int clientViewDistance_ = 12;
    // Fractional scroll-wheel accumulator for hotbar cycling (Java keeps the
    // same sub-notch remainder between events).
    double hotbarScrollAccum_ = 0.0;
    std::vector<ChatMessage> chatMessages_;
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
        // Walk-anim helpers: displacement of the authoritative target
        // itself (immune to client easing jitter), low-pass filtered.
        double lx = 0.0, ly = 0.0, lz = 0.0;
        bool primed = false;
        double smoothSpeed = 0.0;
    };
    std::unordered_map<int, AnimalNetTarget> animalNetTargets_;
    // Latest server-reported dropped-item position; items ease toward it
    // each tick so falls/throws look smooth instead of stepping.
    struct ItemNetTarget {
        double x = 0.0;
        double y = 0.0;
        double z = 0.0;
    };
    std::unordered_map<int, ItemNetTarget> itemNetTargets_;
    // Last frame time the per-frame net-target ease ran — renderWorld()
    // eases server-driven animals toward their latest transform every
    // rendered frame (tick() only runs at 20 Hz, which makes fast movers
    // like the ender dragon visibly step between ticks).
    std::chrono::steady_clock::time_point lastNetEaseTime_{};
    bool receivedEntityPositions_ = false;
    bool receivedEntitySpawns_ = false;
    std::unordered_set<int> serverSpawnedAnimalIds_;
    // Variants that arrived before their entity's spawn packet (ordering
    // edge): applied when the animal is created.
    std::unordered_map<int, std::string> pendingEntityVariants_;
    // Beam-target updates that arrived before their crystal's spawn
    // packet — applied when the entity is created (dragon respawn race).
    std::unordered_map<int, std::array<int, 4>> pendingBeamTargets_;
    // Velocity updates can arrive before their entity-spawn update is
    // applied in the same client tick; retain them until the entity exists.
    std::unordered_map<int, std::array<double, 3>> pendingEntityVelocities_;
    // Vehicle riding (Java ClientPlayerEntity.hasVehicle): the entity id
    // of the boat the local player sits in (-1 = on foot), set by
    // SetPassengersS2CPacket. While riding, movement packets go out as
    // VehicleMoveC2SPacket and the player position tracks the seat.
    int ridingVehicleId_ = -1;
    // Last BoatPaddleStateC2SPacket payload — sent only on change.
    bool lastBoatPaddleLeft_ = false;
    bool lastBoatPaddleRight_ = false;
    // Java ClientPlayerInteractionManager: owns item use, block breaking and
    // entity attacks. The screen only forwards raw mouse input to it.
    std::unique_ptr<client::network::ClientPlayerInteractionManager> interactionManager_;
    bool lastSneakCommand_ = false;
    bool lastSprintCommand_ = false;
    // Java ClientPlayerEntity.nextNauseaStrength: portal overlay strength,
    // +0.0125/tick inside a nether portal, -0.05/tick outside.
    float portalNausea_ = 0.0f;
    // Java status-effect client visuals: BLINDNESS darkens the screen
    // (ramped overlay alpha), NIGHT_VISION boosts the sky ambient toward
    // full brightness. Both ease toward their target each tick.
    float blindnessAlpha_ = 0.0f;
    float nightVisionStrength_ = 0.0f;

    // Stat recording (stat::StatHandler): stats are loaded from
    // minecraft/stats/<player>.json on world entry and saved on leave +
    // every ~5 minutes. recentAttacks_ timestamps the local player's entity
    // attacks so kills/damage dealt can be attributed like Java's server
    // stat handler does.
    std::filesystem::path statsFilePath_;
    std::unordered_map<int, std::chrono::steady_clock::time_point> recentAttacks_;
    double statPrevX_ = 0.0;
    double statPrevY_ = 0.0;
    double statPrevZ_ = 0.0;
    bool statPrevPosInit_ = false;
    bool statPrevJump_ = false;
    int statTicks_ = 0;

    GameOptions& gameOptions_;
    // Java ClientPlayerEntity.input: KeyboardInput polls the GameOptions key
    // bindings each tick (WASD/jump/sneak by default, rebindable).
    std::unique_ptr<client::input::KeyboardInput> input_;
    int appliedMipmaps_ = -1;

    ReturnToTitleCallback returnToTitle_;
    OpenScreenCallback    openScreen_;

    // Re-chunk: fire establish() on a background thread when the player walks
    // far enough from the current snapshot centre.
    std::shared_ptr<ChunkLoadQueue> chunkLoadQueue_ = std::make_shared<ChunkLoadQueue>();
    std::shared_ptr<ChatMessageQueue> chatMessageQueue_ = std::make_shared<ChatMessageQueue>();

    // Dropped item entities (loot) synced from the server.
    std::vector<std::shared_ptr<entity::ItemEntity>> droppedItems_;
    // Client-side FX (explosion/totem/firework particles, experience orbs,
    // dragon death state) — see client/ClientFx.h.
    Client::ClientFx fx_;
    // Item-frame tracker updates whose entity hasn't spawned yet — retried
    // each tick in applyItemFrameUpdates (bounded).
    std::deque<ChunkLoadQueue::ItemFrameUpdate> pendingItemFrameUpdates_;
    // Per-frame render subsets: only entities in loaded chunks (see
    // isEntityChunkReady). Rebuilt each frame before gameRenderer_->render.
    std::vector<std::shared_ptr<entity::PassiveAnimalEntity>> renderableAnimals_;
    std::vector<std::shared_ptr<entity::ItemEntity>> renderableItems_;
    // Other players synced from the server (Java PlayerSpawn + moves).
    struct RemoteEquipment {
        int itemId = 0;      // internal item id, 0 = empty
        int tintColor = -1;  // leather dye RGB, -1 = untinted
    };
    struct RemotePlayer {
        int entityId = 0;
        std::string uuidHex;
        std::string name;         // from PlayerList; empty until it arrives
        std::string skinTexture;  // absolute path to downloaded skin PNG
        double x = 0.0;
        double y = 0.0;
        double z = 0.0;
        float yaw = 0.0f;
        float pitch = 0.0f;
        int dimension = 0;
        // Java LivingEntity.updateTrackedPositionAndAngles: server targets
        // eased over lerpSteps ticks (x += (target - x) / steps each tick).
        double lerpX = 0.0;
        double lerpY = 0.0;
        double lerpZ = 0.0;
        float lerpYaw = 0.0f;
        float lerpPitch = 0.0f;
        int lerpSteps = 0;
        // Java LivingEntity.headYaw: look direction tracked independently of
        // the body via EntitySetHeadYawS2CPacket (lerped over headYawSteps).
        float headYaw = 0.0f;
        float lerpHeadYaw = 0.0f;
        int headYawSteps = 0;
        // Java EquipmentSlot ordinals -> worn item; armor[] mirrors it for
        // rendering (index = slot - 2).
        std::array<RemoteEquipment, 6> equipment{};
        std::array<Render::ArmorPieceView, 4> armor{};
        // Walk-cycle state, updated once per tick like LivingEntity.updateLimbs.
        double limbPrevX = 0.0;
        double limbPrevZ = 0.0;
        float limbAngle = 0.0f;
        float limbDistance = 0.0f;
        // Java LivingEntity.hurtTime: red damage flash while > 0
        // (EntityStatusS2CPacket statuses 2/33/36/37/44).
        int hurtTime = 0;
    };
    struct PlayerListEntry {
        std::string name;
        std::string skinUrl;
        int gameMode = -1;  // Java GameMode ordinal, -1 unknown
        int latency = 0;    // ms, from UPDATE_LATENCY
    };
    std::unordered_map<std::string, PlayerListEntry> playerList_;
    std::unordered_map<int, RemotePlayer> remotePlayers_;
    // Equipment that arrived before the entity's spawn packet — applied when
    // the player is created, like Java's entity tracker buffering.
    std::unordered_map<int, std::array<RemoteEquipment, 6>> pendingEquipment_;
    // Skin download bookkeeping: uuidHex -> in-flight marker so each skin
    // is fetched at most once per session.
    std::mutex skinMutex_;
    std::unordered_set<std::string> skinDownloadsInFlight_;
    std::unordered_set<std::string> skinFailed_;
    std::vector<Render::RemotePlayerView> renderableRemotePlayers_;

    // Scoreboard state (Java ServerScoreboard/ScoreboardObjective): display
    // slots hold objective names ("" = none); objectives map name -> display
    // text (already §-formatted) + hearts flag; scores nest objective ->
    // entityName -> value. Teams map teamName -> TeamInfo; playerTeams maps
    // player name -> team name.
    std::string scoreboardDisplay_[3];
    struct ScoreboardObjective {
        std::string displayText; // §-formatted
        bool hearts = false;
    };
    std::unordered_map<std::string, ScoreboardObjective> scoreboardObjectives_;
    std::unordered_map<std::string,
                       std::unordered_map<std::string, std::int32_t>> scoreboardScores_;
    struct TeamInfo {
        std::string displayName; // §-formatted
        std::string prefix;      // §-formatted
        std::string suffix;      // §-formatted
        std::int32_t color = 16; // 0-15, 16 = reset
    };
    std::unordered_map<std::string, TeamInfo> scoreboardTeams_;
    std::unordered_map<std::string, std::string> playerTeams_;
    // Advancement registry + progress (Java ClientAdvancements), shared with
    // the AdvancementsScreen. Written only on the main thread.
    std::shared_ptr<AdvancementStore> advancementStore_ =
        std::make_shared<AdvancementStore>();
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
    std::weak_ptr<Client::Gui::Screens::InGame::FurnaceScreen> furnaceScreen_;
    // Live anvil screen (private protocol) — receives container property
    // 0 (level cost) updates like furnaceScreen_.
    std::weak_ptr<Client::Gui::Screens::InGame::AnvilScreen> anvilScreen_;
    // Live brewing-stand screen (private protocol, containerType 10) —
    // receives container property 0/1 (brewTime/fuel) updates.
    std::weak_ptr<Client::Gui::Screens::InGame::BrewingStandScreen> brewingScreen_;
    // Live hopper screen (containerType 15) — receives live slot updates
    // pushed by the redstone engine while items transfer.
    std::weak_ptr<Client::Gui::Screens::InGame::HopperScreen> hopperScreen_;
    // Any open Java-protocol container screen (chest/furnace/crafting) —
    // slot/inventory/property syncs route here by syncId.
    std::weak_ptr<Client::Gui::Screens::InGame::AbstractInventoryScreen> containerScreen_;
    // Live villager trading screen — server offer refreshes (level-ups,
    // used offers) update it in place via setOffers().
    std::weak_ptr<Client::Gui::Screens::InGame::MerchantScreen> merchantScreen_;
    std::weak_ptr<Client::Gui::Screens::InGame::EnchantScreen> enchantScreen_;
    int containerSyncId_ = -1;
    std::int16_t containerTransactionId_ = 0;
    // Player container's 2x2 crafting grid (Java protocol, syncId 0 slots
    // 0-4). Owned here so contents survive inventory-screen close/reopen,
    // like Java's PlayerContainer.craftingInventory.
    Client::Gui::Screens::InGame::InventoryScreen::CraftState playerCraftState_;
    // Last flying state reported via UpdatePlayerAbilitiesC2SPacket.
    bool lastReportedFlying_ = false;
    bool abilitiesReported_ = false;

};

} // namespace Client::Gui
