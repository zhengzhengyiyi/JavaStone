#pragma once

#include <array>
#include <filesystem>
#include <memory>
#include <memory>
#include <string>
#include <vector>

namespace entity { class ItemEntity; }

namespace Render {

class ShaderProgram;
class TextureManager;

/**
 * ItemEntityRenderer mirrors Java's ItemEntityRenderer: each dropped item is
 * drawn as a camera-facing billboard quad textured with the item's icon.
 */
class ItemEntityRenderer {
public:
    ItemEntityRenderer();
    ~ItemEntityRenderer();

    void initialize(const std::filesystem::path& assetRoot);
    void render(const std::array<float, 16>& viewProjection,
                const std::array<float, 3>& billboardRight,
                const std::array<float, 3>& billboardUp,
                double cameraX, double cameraY, double cameraZ,
                const std::vector<std::shared_ptr<entity::ItemEntity>>& items);
    void shutdown();

private:
    std::unique_ptr<ShaderProgram> program_;
    std::unique_ptr<TextureManager> textures_;
    unsigned int vertexArray_ = 0;
    unsigned int vertexBuffer_ = 0;
};

}
