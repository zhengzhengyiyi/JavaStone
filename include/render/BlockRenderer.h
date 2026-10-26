#pragma once

#include "network/Packets.h"

#include <cstdint>
#include <filesystem>
#include <future>
#include <map>
#include <memory>
#include <vector>

namespace Render {

class ShaderProgram;
class TextureManager;

class BlockRenderer {
public:
    BlockRenderer();
    ~BlockRenderer();

    BlockRenderer(const BlockRenderer&) = delete;
    BlockRenderer& operator=(const BlockRenderer&) = delete;

    void initialize(const std::filesystem::path& assetRoot);
    void render(std::shared_ptr<const network::WorldSnapshot> world, int width, int height,
                double playerX, double playerY, double playerZ, float yaw, float pitch);
    void shutdown();

    // True while a background mesh build is in progress
    bool isMeshPending() const;
private:
    struct MeshData {
        struct Batch {
            std::uint16_t material = 0;
            int firstVertex = 0;
            int vertexCount = 0;
        };
        std::vector<float> vertices;
        std::vector<Batch> batches;
        std::int32_t originX = 0;
        std::int32_t originZ = 0;
        std::int32_t minY = 0;
        std::int32_t width = 0;
        std::int32_t depth = 0;
        std::int32_t height = 0;
        std::uint64_t revision = 0;
    };

    static MeshData buildMesh(std::shared_ptr<const network::WorldSnapshot> world);
    void uploadMesh(MeshData mesh);
    void requestMesh(std::shared_ptr<const network::WorldSnapshot> world);
    void applyCompletedMesh();

    std::unique_ptr<ShaderProgram> program_;
    std::unique_ptr<ShaderProgram> skyProgram_;
    std::unique_ptr<TextureManager> textures_;
    std::filesystem::path assetRoot_;
    unsigned int vertexArray_ = 0;
    unsigned int vertexBuffer_ = 0;
    std::vector<MeshData::Batch> batches_;
    std::future<MeshData> pendingMesh_;
    std::int32_t requestedOriginX_ = 0;
    std::int32_t requestedOriginZ_ = 0;
    std::int32_t requestedMinY_ = 0;
    std::int32_t requestedWidth_ = 0;
    std::int32_t requestedDepth_ = 0;
    std::int32_t requestedHeight_ = 0;
    std::uint64_t requestedRevision_ = 0;
    bool hasMesh_ = false;
    std::int32_t uploadedOriginX_ = 0;
    std::int32_t uploadedOriginZ_ = 0;
    std::int32_t uploadedMinY_ = 0;
    std::int32_t uploadedWidth_ = 0;
    std::int32_t uploadedDepth_ = 0;
    std::int32_t uploadedHeight_ = 0;
    std::uint64_t uploadedRevision_ = 0;
    bool initialized_ = false;
};

}