#include "render/FireOverlayRenderer.h"

#include "render/ShaderProgram.h"
#include "render/TextureManager.h"

#if defined(__APPLE__)
#define GL_SILENCE_DEPRECATION
#include <OpenGL/gl3.h>
#else
#include <GL/glew.h>
#endif

#include <chrono>
#include <cmath>

namespace Render {
namespace {

constexpr const char* VERTEX_SHADER = R"glsl(#version 330 core
layout (location = 0) in vec3 position;
layout (location = 1) in vec2 texCoord;
uniform mat4 viewProjection;
out vec2 vTexCoord;
void main() {
    gl_Position = viewProjection * vec4(position, 1.0);
    vTexCoord = texCoord;
}
)glsl";

constexpr const char* FRAGMENT_SHADER = R"glsl(#version 330 core
in vec2 vTexCoord;
uniform sampler2D fireTexture;
out vec4 fragmentColor;
void main() {
    vec4 texel = texture(fireTexture, vTexCoord);
    fragmentColor = vec4(texel.rgb, texel.a * 0.9);
}
)glsl";

} // namespace

FireOverlayRenderer::FireOverlayRenderer() = default;
FireOverlayRenderer::~FireOverlayRenderer() { shutdown(); }

void FireOverlayRenderer::initialize(const std::filesystem::path& assetRoot) {
    if (program_) return;
    program_ = std::make_unique<ShaderProgram>(VERTEX_SHADER, FRAGMENT_SHADER);
    textures_ = std::make_unique<TextureManager>(assetRoot);
    glGenVertexArrays(1, &vertexArray_);
    glGenBuffers(1, &vertexBuffer_);
    glBindVertexArray(vertexArray_);
    glBindBuffer(GL_ARRAY_BUFFER, vertexBuffer_);
    // position(3) + texCoord(2) = 5 floats per vertex
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 5 * sizeof(float), nullptr);
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, 5 * sizeof(float),
                          reinterpret_cast<void*>(3 * sizeof(float)));
    glBindVertexArray(0);
}

void FireOverlayRenderer::render(const std::array<float, 16>& viewProjection,
                                 const std::array<float, 3>& right,
                                 const std::array<float, 3>& up,
                                 const std::array<float, 3>& forward) {
    if (!program_) return;

    constexpr const char* kTexture =
        "minecraft/textures/block/fire_1.png";
    if (!textures_->getTexture(kTexture))
        textures_->loadTexture(kTexture);
    if (!textures_->getTexture(kTexture)) return;

    // Java ModelLoader.FIRE_1 sprite: fire_1.png is a 16x512 strip — 32
    // frames of 16px, animated at the mcmeta default frametime (1 tick =
    // 20 fps). Java lerps between adjacent frames via
    // getAnimationFrameDelta; we show the current frame (the same
    // approximation the entity-fire stack uses).
    const double animTicks = std::chrono::duration<double>(
        std::chrono::steady_clock::now().time_since_epoch()).count() * 20.0;
    const int frame = static_cast<int>(std::floor(animTicks)) % 32;
    const float vBot = (31 - frame) / 32.0f;
    const float vTop = (32 - frame) / 32.0f;

    // Java renderFireOverlay: for r in {0,1} —
    //   translate(-(r*2-1)*0.24, -0.3, 0); rotateY((r*2-1)*10deg);
    //   quad corners (+-0.5, +-0.5, -0.5), alpha 0.9.
    // Vertices are produced in view space then mapped to camera-relative
    // world offsets: offset = right*x + up*y - forward*z  (view -z is the
    // look direction, so z=-0.5 lands 0.5 blocks in front of the camera).
    float vertices[2 * 6 * 5];
    int vcount = 0;
    for (int r = 0; r < 2; ++r) {
        const float angle = static_cast<float>(r * 2 - 1) * 10.0f *
                            3.14159265358979323846f / 180.0f;
        const float tx = static_cast<float>(-(r * 2 - 1) * 0.24);
        const float ty = -0.3f;
        const float ca = std::cos(angle), sa = std::sin(angle);
        // Corner order: bottom-left, bottom-right, top-right,
        // top-left — emitted as two triangles (0,1,2 / 0,2,3).
        const float corners[4][3] = {
            {-0.5f, -0.5f, -0.5f}, {0.5f, -0.5f, -0.5f},
            {0.5f,  0.5f, -0.5f}, {-0.5f,  0.5f, -0.5f}};
        const float uvs[4][2] = {
            {0.0f, vBot}, {1.0f, vBot},
            {1.0f, vTop}, {0.0f, vTop}};
        const int order[6] = {0, 1, 2, 0, 2, 3};
        for (int i : order) {
            const float cx = corners[i][0], cy = corners[i][1],
                        cz = corners[i][2];
            // rotateY about the view-space Y axis (Java
            // Vector3f.POSITIVE_Y.getDegreesQuaternion).
            const float rx = cx * ca + cz * sa;
            const float rz = -cx * sa + cz * ca;
            const float vx = rx + tx;
            const float vy = cy + ty;
            const float vz = rz;
            vertices[vcount++] = right[0] * vx + up[0] * vy - forward[0] * vz;
            vertices[vcount++] = right[1] * vx + up[1] * vy - forward[1] * vz;
            vertices[vcount++] = right[2] * vx + up[2] * vy - forward[2] * vz;
            vertices[vcount++] = uvs[i][0];
            vertices[vcount++] = uvs[i][1];
        }
    }

    glDisable(GL_CULL_FACE);
    glDisable(GL_DEPTH_TEST);
    glDepthMask(GL_FALSE);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glEnable(GL_TEXTURE_2D);

    program_->use();
    program_->setUniformMatrix4("viewProjection", viewProjection.data());
    program_->setUniform("fireTexture", 0);
    glActiveTexture(GL_TEXTURE0);
    textures_->bindTexture(kTexture);
    if (const auto* bound = textures_->getTexture(kTexture)) {
        glBindTexture(GL_TEXTURE_2D, bound->getId());
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    }

    glBindVertexArray(vertexArray_);
    glBindBuffer(GL_ARRAY_BUFFER, vertexBuffer_);
    glBufferData(GL_ARRAY_BUFFER,
                 static_cast<GLsizeiptr>(sizeof(vertices)),
                 vertices, GL_STREAM_DRAW);
    glDrawArrays(GL_TRIANGLES, 0, 12);
    glBindVertexArray(0);

    ShaderProgram::stopUsing();
    glDepthMask(GL_TRUE);
    glDisable(GL_BLEND);
}

void FireOverlayRenderer::shutdown() {
    program_.reset();
    textures_.reset();
    if (vertexBuffer_ != 0) glDeleteBuffers(1, &vertexBuffer_);
    if (vertexArray_ != 0) glDeleteVertexArrays(1, &vertexArray_);
    vertexBuffer_ = 0;
    vertexArray_ = 0;
}

} // namespace Render
