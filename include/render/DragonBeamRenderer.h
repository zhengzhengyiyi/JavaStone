#pragma once

#include <array>
#include <filesystem>
#include <memory>

namespace Render {

class ShaderProgram;

/**
 * DragonBeamRenderer ports Java's EnderDragonDeathFeatureRenderer: while
 * the dragon corpse animates (deathTime 0-200), it emits a growing burst
 * of additive magenta light beams from the dragon's body. The beam layout
 * is deterministic — Java re-seeds Random(432) every frame.
 */
class DragonBeamRenderer {
public:
    DragonBeamRenderer();
    ~DragonBeamRenderer();

    void initialize(const std::filesystem::path& assetRoot);
    // deathProgress: Java field_7031 / 200.0f (clamped 0..1). origin is
    // the dragon's body center in world space.
    void render(const std::array<float, 16>& viewProjection,
                double cameraX, double cameraY, double cameraZ,
                double originX, double originY, double originZ,
                float deathProgress);
    void shutdown();

private:
    std::unique_ptr<ShaderProgram> program_;
    unsigned int vertexArray_ = 0;
    unsigned int vertexBuffer_ = 0;
    bool initialized_ = false;
};

} // namespace Render
