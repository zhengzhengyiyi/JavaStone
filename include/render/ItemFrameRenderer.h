#pragma once

#include <array>
#include <filesystem>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

namespace entity { class PassiveAnimalEntity; }

namespace Render {

class ShaderProgram;
class TextureManager;

/**
 * ItemFrameRenderer mirrors Java's ItemFrameEntityRenderer: each item frame
 * draws the wooden frame model (block/item_frame or block/item_frame_map
 * when it holds a filled map) flat against its supporting block, plus the
 * held item lying on the frame — a flat sprite rotated by the tracked
 * rotation, or the live map texture for filled maps.
 *
 * Frame geometry follows Java's transform chain: the baked block model is
 * rotated about the attachment cell centre by (pitch about X, then
 * 180-yaw about Y) and translated to the attachment position; the item sits
 * 0.4375 toward the viewer inside that rotated space.
 */
class ItemFrameRenderer {
public:
    ItemFrameRenderer();
    ~ItemFrameRenderer();

    void initialize(const std::filesystem::path& assetRoot);
    void render(const std::array<float, 16>& viewProjection,
                double cameraX, double cameraY, double cameraZ,
                const std::vector<std::shared_ptr<entity::PassiveAnimalEntity>>& animals);
    void shutdown();

private:
    struct BakedVariant {
        // texture path -> cell-space verts (pos xyz 0..1 + uv), unrotated.
        std::unordered_map<std::string, std::vector<float>> byTexture;
    };
    void bakeVariant(const std::string& stateKey, BakedVariant& out);

    std::unique_ptr<ShaderProgram> program_;
    std::unique_ptr<TextureManager> textures_;
    unsigned int vertexArray_ = 0;
    unsigned int vertexBuffer_ = 0;
    BakedVariant normalFrame_;
    BakedVariant mapFrame_;
    bool baked_ = false;
};

} // namespace Render
