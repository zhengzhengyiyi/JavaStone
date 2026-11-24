#pragma once

#include "network/Packets.h"
#include "render/PlayerEntityRenderer.h"
#include "render/PassiveAnimalRenderer.h"
#include "render/ItemEntityRenderer.h"
#include "entity/PassiveAnimalEntity.h"

#include <array>
#include <filesystem>
#include <memory>

namespace Render {

class BlockRenderer;

// Minimal remote-player view state (Java PlayerSpawn + movement packets).
// Rendered with the same player model/skin as the local player.
struct RemotePlayerView {
    double x = 0.0;
    double y = 0.0;
    double z = 0.0;
    float yaw = 0.0f;
    float pitch = 0.0f;
    bool sneaking = false;
};

class WorldRenderer {
public:
    WorldRenderer();
    ~WorldRenderer();

    void initialize(const std::filesystem::path& assetRoot);
    void markChunkDirty(int chunkX, int chunkZ);
    void refreshAllChunks();
    void render(std::shared_ptr<const network::WorldSnapshot> world, int width, int height,
                double cameraX, double cameraY, double cameraZ, double cameraEyeHeight,
                float cameraYaw, float cameraPitch, float fieldOfView,
                double playerX, double playerY, double playerZ, float playerYaw,
                float limbAngle, float limbDistance, bool renderPlayer, bool playerSneaking,
                bool renderHand, int mainHandItem, int offHandItem, float handSwing,
                const std::vector<std::shared_ptr<entity::PassiveAnimalEntity>>& animals,
                const std::vector<std::shared_ptr<entity::ItemEntity>>& droppedItems,
                const std::vector<RemotePlayerView>& remotePlayers,
                bool hasBlockTarget, int targetX, int targetY, int targetZ,
                bool hasBreakingTarget, int breakingX, int breakingY, int breakingZ,
                int breakingStage, bool showEntityHitboxes);
    void shutdown();
    bool isMeshPending() const;

private:
    std::unique_ptr<BlockRenderer> blockRenderer_;
    std::unique_ptr<class ShaderProgram> selectionProgram_;
    PlayerEntityRenderer playerRenderer_;
    PassiveAnimalRenderer passiveAnimalRenderer_;
    ItemEntityRenderer itemEntityRenderer_;
    unsigned int selectionVertexArray_ = 0;
    unsigned int selectionVertexBuffer_ = 0;
    bool initialized_ = false;
};

}