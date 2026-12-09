#pragma once

#include <array>
#include <filesystem>
#include <memory>
#include <string>
#include <vector>

namespace Render {

class ShaderProgram;
class TextureManager;

// Per-frame view of one explosion particle, produced by InGameScreen's
// client-side particle sim and consumed by ExplosionRenderer.
struct ExplosionParticleView {
    double x = 0.0;
    double y = 0.0;
    double z = 0.0;
    float size = 1.0f;    // billboard quad edge length in blocks
    float r = 1.0f, g = 1.0f, b = 1.0f, a = 1.0f;
    std::string texture; // e.g. "minecraft/textures/particle/explosion_3.png"
    // Optional UV sub-rect (top-left u0/v0, bottom-right u1/v1) for
    // sprite-sheet particles like the experience orb. Defaults to the
    // full texture.
    float u0 = 0.0f, v0 = 0.0f, u1 = 1.0f, v1 = 1.0f;
};

/**
 * ExplosionRenderer draws transient billboard quads for server explosions
 * (Java's ExplosionParticleManager: fireball frames + rising smoke).
 */
class ExplosionRenderer {
public:
    ExplosionRenderer();
    ~ExplosionRenderer();

    void initialize(const std::filesystem::path& assetRoot);
    void render(const std::array<float, 16>& viewProjection,
                const std::array<float, 3>& billboardRight,
                const std::array<float, 3>& billboardUp,
                double cameraX, double cameraY, double cameraZ,
                const std::vector<ExplosionParticleView>& particles);
    void shutdown();

private:
    std::unique_ptr<ShaderProgram> program_;
    std::unique_ptr<TextureManager> textures_;
    unsigned int vertexArray_ = 0;
    unsigned int vertexBuffer_ = 0;
};

}
