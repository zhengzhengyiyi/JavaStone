#include "render/ExplosionRenderer.h"

#include "render/ShaderProgram.h"
#include "render/TextureManager.h"

#if defined(__APPLE__)
#define GL_SILENCE_DEPRECATION
#include <OpenGL/gl3.h>
#else
#include <GL/glew.h>
#endif

#include <cmath>
#include <unordered_map>

namespace Render {
namespace {

constexpr const char* VERTEX_SHADER = R"glsl(#version 330 core
layout (location = 0) in vec2 corner;
layout (location = 1) in vec2 texCoordIn;
layout (location = 2) in vec3 center;
layout (location = 3) in float particleSize;
layout (location = 4) in vec4 particleColor;
uniform mat4 viewProjection;
uniform vec3 billboardRight;
uniform vec3 billboardUp;
out vec2 texCoord;
out vec4 vColor;
void main() {
    vec3 world = center
        + billboardRight * (corner.x * particleSize * 0.5)
        + billboardUp    * (corner.y * particleSize * 0.5);
    gl_Position = viewProjection * vec4(world, 1.0);
    texCoord = texCoordIn;
    vColor = particleColor;
}
)glsl";

constexpr const char* FRAGMENT_SHADER = R"glsl(#version 330 core
in vec2 texCoord;
in vec4 vColor;
uniform sampler2D particleTexture;
out vec4 fragmentColor;
void main() {
    vec4 texel = texture(particleTexture, texCoord);
    if (texel.a < 0.05) discard;
    fragmentColor = vec4(texel.rgb * vColor.rgb, texel.a * vColor.a);
}
)glsl";

// Sphere-vs-frustum cull, same math as ItemEntityRenderer.
bool isSphereVisible(const std::array<float, 16>& m,
                     double cx, double cy, double cz, double radius) {
    const float px = static_cast<float>(cx), py = static_cast<float>(cy),
                pz = static_cast<float>(cz);
    const float clipX = m[0] * px + m[4] * py + m[8] * pz + m[12];
    const float clipY = m[1] * px + m[5] * py + m[9] * pz + m[13];
    const float clipZ = m[2] * px + m[6] * py + m[10] * pz + m[14];
    const float clipW = m[3] * px + m[7] * py + m[11] * pz + m[15];
    if (clipW <= 0.0f) return false;
    const float r = static_cast<float>(radius);
    const float marginX = r * std::sqrt(m[0] * m[0] + m[4] * m[4] + m[8] * m[8]);
    const float marginY = r * std::sqrt(m[1] * m[1] + m[5] * m[5] + m[9] * m[9]);
    const float marginZ = r * std::sqrt(m[2] * m[2] + m[6] * m[6] + m[10] * m[10]);
    return !(clipX < -clipW - marginX || clipX > clipW + marginX ||
             clipY < -clipW - marginY || clipY > clipW + marginY ||
             clipZ < -clipW - marginZ || clipZ > clipW + marginZ);
}

} // namespace

ExplosionRenderer::ExplosionRenderer() = default;
ExplosionRenderer::~ExplosionRenderer() { shutdown(); }

void ExplosionRenderer::initialize(const std::filesystem::path& assetRoot) {
    if (program_) return;
    program_ = std::make_unique<ShaderProgram>(VERTEX_SHADER, FRAGMENT_SHADER);
    textures_ = std::make_unique<TextureManager>(assetRoot);
    glGenVertexArrays(1, &vertexArray_);
    glGenBuffers(1, &vertexBuffer_);
    glBindVertexArray(vertexArray_);
    glBindBuffer(GL_ARRAY_BUFFER, vertexBuffer_);
    // corner(2) uv(2) center(3) size(1) color(4) = 12 floats
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 12 * sizeof(float), nullptr);
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, 12 * sizeof(float),
                          reinterpret_cast<void*>(2 * sizeof(float)));
    glEnableVertexAttribArray(2);
    glVertexAttribPointer(2, 3, GL_FLOAT, GL_FALSE, 12 * sizeof(float),
                          reinterpret_cast<void*>(4 * sizeof(float)));
    glEnableVertexAttribArray(3);
    glVertexAttribPointer(3, 1, GL_FLOAT, GL_FALSE, 12 * sizeof(float),
                          reinterpret_cast<void*>(7 * sizeof(float)));
    glEnableVertexAttribArray(4);
    glVertexAttribPointer(4, 4, GL_FLOAT, GL_FALSE, 12 * sizeof(float),
                          reinterpret_cast<void*>(8 * sizeof(float)));
    glBindVertexArray(0);
}

void ExplosionRenderer::render(const std::array<float, 16>& viewProjection,
                               const std::array<float, 3>& billboardRight,
                               const std::array<float, 3>& billboardUp,
                               double cameraX, double cameraY, double cameraZ,
                               const std::vector<ExplosionParticleView>& particles) {
    if (!program_ || particles.empty()) return;

    std::unordered_map<std::string, std::vector<const ExplosionParticleView*>> groups;
    for (const auto& p : particles) {
        if (p.a <= 0.001f || p.size <= 0.0f || p.texture.empty()) continue;
        if (!isSphereVisible(viewProjection, p.x - cameraX, p.y - cameraY,
                             p.z - cameraZ, p.size)) continue;
        groups[p.texture].push_back(&p);
    }
    if (groups.empty()) return;

    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LEQUAL);
    glDepthMask(GL_FALSE);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    program_->use();
    program_->setUniformMatrix4("viewProjection", viewProjection.data());
    program_->setUniform3("billboardRight", billboardRight[0], billboardRight[1], billboardRight[2]);
    program_->setUniform3("billboardUp", billboardUp[0], billboardUp[1], billboardUp[2]);
    program_->setUniform("particleTexture", 0);
    glActiveTexture(GL_TEXTURE0);

    constexpr int cornerIndex[6] = {0, 1, 2, 0, 2, 3};
    constexpr float corners[4][2] = {{-1, -1}, {1, -1}, {1, 1}, {-1, 1}};
    // Bottom-left/bottom-right sample v1, top corners sample v0 — the
    // same convention as the old full-texture {0,1},{1,1},{1,0},{0,0}.
    constexpr float uvCorners[4][2] = {{0, 1}, {1, 1}, {1, 0}, {0, 0}};

    glBindVertexArray(vertexArray_);
    glBindBuffer(GL_ARRAY_BUFFER, vertexBuffer_);
    for (const auto& [texturePath, group] : groups) {
        textures_->loadTexture(texturePath);
        if (!textures_->getTexture(texturePath)) continue;
        textures_->bindTexture(texturePath);

        std::vector<float> vertices;
        vertices.reserve(group.size() * 6 * 12);
        for (const auto* p : group) {
            const float cx = static_cast<float>(p->x - cameraX);
            const float cy = static_cast<float>(p->y - cameraY);
            const float cz = static_cast<float>(p->z - cameraZ);
            for (int i = 0; i < 6; ++i) {
                const int c = cornerIndex[i];
                vertices.push_back(corners[c][0]);
                vertices.push_back(corners[c][1]);
                vertices.push_back(p->u0 + (p->u1 - p->u0) * uvCorners[c][0]);
                vertices.push_back(p->v0 + (p->v1 - p->v0) * uvCorners[c][1]);
                vertices.push_back(cx);
                vertices.push_back(cy);
                vertices.push_back(cz);
                vertices.push_back(p->size);
                vertices.push_back(p->r);
                vertices.push_back(p->g);
                vertices.push_back(p->b);
                vertices.push_back(p->a);
            }
        }
        glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(vertices.size() * sizeof(float)),
                     vertices.data(), GL_DYNAMIC_DRAW);
        glDrawArrays(GL_TRIANGLES, 0, static_cast<GLsizei>(vertices.size() / 12));
    }
    glBindVertexArray(0);
    ShaderProgram::stopUsing();
    glDepthMask(GL_TRUE);
    glDisable(GL_BLEND);
    glDisable(GL_DEPTH_TEST);
}

void ExplosionRenderer::shutdown() {
    program_.reset();
    textures_.reset();
    if (vertexBuffer_ != 0) glDeleteBuffers(1, &vertexBuffer_);
    if (vertexArray_ != 0) glDeleteVertexArrays(1, &vertexArray_);
    vertexBuffer_ = 0;
    vertexArray_ = 0;
}

}
