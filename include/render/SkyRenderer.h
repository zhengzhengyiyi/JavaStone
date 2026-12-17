#pragma once

#include "render/Camera.h"
#include "render/EnvironmentState.h"

#include <chrono>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <string>
#include <vector>

namespace network { struct WorldSnapshot; }
namespace Render {

class ShaderProgram;
class TextureManager;

// Java WorldRenderer sky/atmosphere passes that the gradient dome does not
// cover: the dawn/dusk horizon glow, sun and moon quads, the star field,
// the dark "below horizon" dome, the End skybox, the cloud layer and the
// rain/snow streak columns. All geometry is emitted in camera-rotation
// space (no translation), matching Java's modelView convention.
class SkyRenderer {
public:
    SkyRenderer();
    ~SkyRenderer();
    SkyRenderer(const SkyRenderer&) = delete;
    SkyRenderer& operator=(const SkyRenderer&) = delete;

    void initialize(const std::filesystem::path& assetRoot);
    void shutdown();

    // Java WorldRenderer.renderSky — overworld glow/sun/moon/stars/dark
    // sky, End skybox for dimension END, nothing for the Nether
    // (SkyProperties.SkyType.NONE). Call right after the gradient dome.
    void renderSky(const Camera::Matrix4& projection,
                   const Camera::Matrix4& camRotation,
                   const EnvironmentState& env,
                   double cameraY, float aspect, float fovDegrees);

    // Java WorldRenderer.renderClouds — the scrolling cloud sheet at
    // y=128 (overworld only; nether/end have NaN cloudsHeight).
    void renderClouds(const Camera::Matrix4& projection,
                      const Camera::Matrix4& camRotation,
                      const EnvironmentState& env,
                      double cameraX, double cameraY, double cameraZ,
                      float aspect, float fovDegrees, bool fancyGraphics);

    // Java WorldRenderer.renderWeather — rain/snow streak quads on a
    // column grid around the camera, textured from rain.png/snow.png.
    void renderWeather(const std::shared_ptr<const network::WorldSnapshot>& world,
                       const Camera::Matrix4& viewProjection,
                       const EnvironmentState& env,
                       double cameraX, double cameraY, double cameraZ,
                       bool fancyGraphics);

    struct DrawGroup {
        std::uint32_t firstVertex = 0;
        std::uint32_t vertexCount = 0;
        Camera::Matrix4 mvp{};
        int texture = -1;          // GL texture name, -1 = 1x1 white
        bool additive = false;
        bool depthWrite = false;
        bool blend = true;
        float tint[4] = {1.0f, 1.0f, 1.0f, 1.0f};
    };

private:
    void addQuad(std::vector<float>& out, const float pos[4][3],
                 const float uv[4][2], const float color[4]);

    std::unique_ptr<ShaderProgram> program_;
    std::unique_ptr<TextureManager> textures_;
    std::uint32_t vertexArray_ = 0;
    std::uint32_t vertexBuffer_ = 0;
    std::uint32_t whiteTexture_ = 0;
    // Static star field (Java renderStars, Random(10842)) — POSITION-only
    // in Java; stored here in the shared pos+uv+color layout.
    std::uint32_t starArray_ = 0;
    std::uint32_t starBuffer_ = 0;
    std::uint32_t starCount_ = 0;
    // Java WorldRenderer.field_20794/20795 — 32x32 radial direction table
    // for the weather streak quads.
    float weatherDirX_[1024]{};
    float weatherDirZ_[1024]{};
    std::chrono::steady_clock::time_point startTime_;
};

} // namespace Render
