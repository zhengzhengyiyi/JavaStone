#pragma once

#include "render/Camera.h"
#include "render/EnvironmentState.h"
#include "network/Packets.h"

#include <array>
#include <cstdint>
#include <filesystem>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <unordered_map>
#include <vector>
#include <future>

namespace Render {

class ShaderProgram;
class SkyRenderer;
class TextureManager;

class BlockRenderer {
public:
    BlockRenderer();
    ~BlockRenderer();

    BlockRenderer(const BlockRenderer&) = delete;
    BlockRenderer& operator=(const BlockRenderer&) = delete;

    void initialize(const std::filesystem::path& assetRoot);
    void markChunkDirty(int chunkX, int chunkZ);
    // Drops every baked chunk mesh so the next frames rebuild them all from
    // the current snapshot — client-side only, no world data is touched.
    void refreshAllChunks();
    // Java SpriteAtlasTexture.setMipLevel/setFilter: 0 disables mipmaps,
    // 1-4 enables mipmapped minification for the packed block atlas.
    void setMipmaps(int levels);
    void setBreakingOverlay(int x, int y, int z, int stage);
    // Non-owning: WorldRenderer owns the SkyRenderer and installs it here
    // so the celestial pass can run between the sky dome and the terrain.
    void setSkyRenderer(SkyRenderer* skyRenderer) { skyRenderer_ = skyRenderer; }
    void render(std::shared_ptr<const network::WorldSnapshot> world, int width, int height,
                const RenderEnvironment& renderEnv, float cameraPitch,
                const Camera::Matrix4& viewProjection,
                const CameraOffset& camOffset = {},
                float cameraYaw = 0.0f, float fieldOfView = 70.0f);
    void shutdown();

    // True while a background mesh build is in progress
    bool isMeshPending() const;

    struct ChunkMeshData {
        struct Batch {
            std::uint16_t material = 0;
            int firstVertex = 0;
            int vertexCount = 0;
            // Resolved at mesh-build time so the render loop never has to
            // re-derive the render layer per batch per frame.
            bool translucent = false;
        };
        std::vector<float> vertices;
        std::vector<Batch> batches;
        int chunkX = 0;
        int chunkZ = 0;
        // Snapshot the mesh was built from. prepareSnapshot() replaces the
        // client snapshot on view recenters while builds are in flight; a
        // result built against a stale snapshot reads the wrong origin and
        // produces empty/garbage meshes, so mismatched results are dropped.
        std::shared_ptr<const network::WorldSnapshot> snapshot;
    };

    struct ChunkGpuMesh {
        unsigned int vertexBuffer = 0;
        // Per-chunk VAO capturing the vertex layout once at upload; the render
        // loop binds it per chunk instead of re-issuing three
        // glVertexAttribPointer calls per chunk per pass.
        unsigned int vertexArray = 0;
        std::vector<ChunkMeshData::Batch> batches;
    };

    static ChunkMeshData buildChunkMesh(int chunkX, int chunkZ,
                                        std::vector<std::uint16_t> blocks,
                                        std::vector<std::uint8_t> biomes,
                                        std::array<std::uint32_t, 256> foliageColors,
                                        std::array<std::uint32_t, 256> grassColors);
    void requestNextChunkMesh(std::shared_ptr<const network::WorldSnapshot> world);
    void uploadCompletedChunkMesh(
        const std::shared_ptr<const network::WorldSnapshot>& worldSnapshot);
    void renderBreakingOverlay(const Camera::Matrix4& viewProjection,
                               const CameraOffset& camOffset = {});
    // Java EndPortalBlockEntityRenderer: the end portal is not a block
    // model — it draws layered animated portal quads at 3/4 height.
    void renderEndPortals(const std::shared_ptr<const network::WorldSnapshot>& world,
                          const Camera::Matrix4& viewProjection,
                          const CameraOffset& camOffset);
    bool isChunkLoaded(const network::WorldSnapshot& world, int chunkX, int chunkZ) const;

private:
    std::unique_ptr<ShaderProgram> program_;
    std::unique_ptr<ShaderProgram> skyProgram_;
    SkyRenderer* skyRenderer_ = nullptr;
    std::unique_ptr<TextureManager> textures_;
    std::filesystem::path assetRoot_;
    unsigned int vertexArray_ = 0;
    unsigned int breakingVertexArray_ = 0;
    unsigned int breakingVertexBuffer_ = 0;
    int breakingX_ = 0;
    int breakingY_ = 0;
    int breakingZ_ = 0;
    int breakingStage_ = -1;
    std::map<std::pair<int, int>, ChunkGpuMesh> chunkMeshes_;
    std::set<std::pair<int, int>> requestedChunkMeshes_;
    std::set<std::pair<int, int>> dirtyChunks_;
    // Chunks dirtied by block edits; rebuilt ahead of initial-load meshes
    // so player edits appear immediately instead of queueing for seconds.
    std::set<std::pair<int, int>> priorityChunkMeshes_;
    std::unordered_map<std::uint16_t, std::string> materialTextures_;
    std::array<std::uint32_t, 256> foliageColors_{};
    std::array<std::uint32_t, 256> grassColors_{};
    // In-flight chunk mesh builds; a small pool keeps several workers
    // meshing at once instead of one chunk at a time.
    // In-flight async chunk-mesh builds. Block edits queue as priority
    // rebuilds but still wait for a free slot, so a small pool made every
    // placed/broken block wait behind streaming terrain builds; 8 keeps
    // edit latency near one build time on modern cores.
    static constexpr std::size_t kMaxPendingChunkMeshes = 8;
    std::vector<std::future<ChunkMeshData>> pendingChunkMeshes_;
    bool initialized_ = false;
    int mipmapLevels_ = 0;
    // Light-bake mode captured into each async mesh build: 0 = dynamic
    // lighting off (fullbright), 1 = per-face flat, 2 = per-vertex smooth.
    // render() refreshes all chunks when the requested mode changes.
    int lightBakeMode_ = -1;
    // End-portal block positions cached from the world snapshot; rescanned
    // (throttled) when the snapshot revision changes.
    std::vector<std::array<int, 3>> endPortalPositions_;
    std::uint64_t endPortalScanRevision_ = 0;
    double endPortalScanTime_ = -1.0;
    // 1x1 opaque-black texture for the portal's base quad — the animated
    // layers blend additively, so without it the portal shows whatever is
    // behind it instead of Java's black interior.
    unsigned int endPortalBlackTexture_ = 0;
};

}