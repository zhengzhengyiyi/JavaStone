#pragma once

#include <array>
#include <filesystem>
#include <memory>

namespace Render {

class ShaderProgram;
class TextureManager;

/**
 * FireOverlayRenderer — port of Java InGameOverlayRenderer.renderFireOverlay
 * (1.16.1): two crossed quads anchored just in front of the camera, each a
 * 1x1 view-space quad offset +/-0.24 horizontally, y=-0.3, z=-0.5, rotated
 * +/-10 degrees about the view Y axis, textured with the current frame of
 * the animated block/fire_1 strip at alpha 0.9, depth test effectively
 * disabled (Java uses depthFunc GL_ALWAYS + depthMask false).
 *
 * Unlike the entity-fire billboard stack this is FIXED in view space — it
 * does not billboard toward the camera; it is parented to it.
 */
class FireOverlayRenderer {
public:
    FireOverlayRenderer();
    ~FireOverlayRenderer();

    void initialize(const std::filesystem::path& assetRoot);
    // viewProjection: the world pass camera matrix. right/up/forward are
    // the same camera basis WorldRenderer already computes for billboards.
    void render(const std::array<float, 16>& viewProjection,
                const std::array<float, 3>& right,
                const std::array<float, 3>& up,
                const std::array<float, 3>& forward);
    void shutdown();

private:
    std::unique_ptr<ShaderProgram> program_;
    std::unique_ptr<TextureManager> textures_;
    unsigned int vertexArray_ = 0;
    unsigned int vertexBuffer_ = 0;
};

} // namespace Render
