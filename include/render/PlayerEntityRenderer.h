#pragma once

#include "render/Camera.h"

#include <filesystem>
#include <memory>

namespace Render {

class ShaderProgram;
class TextureManager;

/**
 * Player entity renderer
 * Mirrors net.minecraft.client.render.entity.PlayerEntityRenderer
 */
class PlayerEntityRenderer {
public:
    PlayerEntityRenderer();
    ~PlayerEntityRenderer();

    void initialize(const std::filesystem::path& assetRoot);
    void render(const Camera::Matrix4& viewProjection, double x, double y, double z, float yaw,
                float limbAngle, float limbDistance, bool sneaking);
    void renderFirstPersonHand(const Camera::Matrix4& projection,
                               int mainHandItem, int offHandItem, float swingProgress);
    void shutdown();

private:
    void ensureGpuResources();

    std::unique_ptr<ShaderProgram> program_;
    std::unique_ptr<TextureManager> textures_;
    unsigned int vertexArray_ = 0;
    unsigned int vertexBuffer_ = 0;
};

} // namespace Render
