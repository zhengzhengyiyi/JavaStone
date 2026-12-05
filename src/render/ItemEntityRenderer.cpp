#include "render/ItemEntityRenderer.h"

#include "entity/ItemEntity.h"
#include "inventory/ItemRegistry.h"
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
uniform mat4 viewProjection;
uniform vec3 billboardRight;
uniform vec3 billboardUp;
uniform float itemSize;
out vec2 texCoord;
void main() {
    vec3 world = center
        + billboardRight * (corner.x * itemSize * 0.5)
        + billboardUp    * (corner.y * itemSize * 0.5);
    gl_Position = viewProjection * vec4(world, 1.0);
    texCoord = texCoordIn;
}
)glsl";

constexpr const char* FRAGMENT_SHADER = R"glsl(#version 330 core
in vec2 texCoord;
uniform sampler2D itemTexture;
out vec4 fragmentColor;
void main() {
    vec4 texel = texture(itemTexture, texCoord);
    if (texel.a < 0.1) discard;
    fragmentColor = texel;
}
)glsl";

// Resolve the billboard texture for an item like Java's ItemRenderer:
// flat sprite for item models, the top face texture for block items.
std::string textureForItem(int itemId) {
    const inventory::ItemIcon icon = inventory::iconForItem(itemId);
    if (!icon.sprite.empty()) return icon.sprite;
    if (icon.blockCube) return icon.block.top;
    return {};
}

// Sphere-vs-frustum test on a column-major viewProjection (same math as
// WorldRenderer's remote-player cull).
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

ItemEntityRenderer::ItemEntityRenderer() = default;

ItemEntityRenderer::~ItemEntityRenderer() {
    shutdown();
}

void ItemEntityRenderer::initialize(const std::filesystem::path& assetRoot) {
    if (program_) return;
    program_ = std::make_unique<ShaderProgram>(VERTEX_SHADER, FRAGMENT_SHADER);
    textures_ = std::make_unique<TextureManager>(assetRoot);
    glGenVertexArrays(1, &vertexArray_);
    glGenBuffers(1, &vertexBuffer_);
    glBindVertexArray(vertexArray_);
    glBindBuffer(GL_ARRAY_BUFFER, vertexBuffer_);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 7 * sizeof(float), nullptr);
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, 7 * sizeof(float),
                          reinterpret_cast<void*>(2 * sizeof(float)));
    glEnableVertexAttribArray(2);
    glVertexAttribPointer(2, 3, GL_FLOAT, GL_FALSE, 7 * sizeof(float),
                          reinterpret_cast<void*>(4 * sizeof(float)));
    glBindVertexArray(0);
}

void ItemEntityRenderer::render(const std::array<float, 16>& viewProjection,
                                const std::array<float, 3>& billboardRight,
                                const std::array<float, 3>& billboardUp,
                                double cameraX, double cameraY, double cameraZ,
                                const std::vector<std::shared_ptr<entity::ItemEntity>>& items) {
    if (!program_ || items.empty()) return;

    // Group items by texture so each texture binds once per frame. Drop
    // items outside the frustum or beyond 96 blocks (sub-pixel billboards).
    std::unordered_map<std::string, std::vector<const entity::ItemEntity*>> groups;
    for (const auto& item : items) {
        const double dx = item->getX() - cameraX;
        const double dy = item->getY() - cameraY;
        const double dz = item->getZ() - cameraZ;
        if (dx * dx + dy * dy + dz * dz > 96.0 * 96.0) continue;
        if (!isSphereVisible(viewProjection, item->getX() - cameraX,
                             item->getY() + 0.25 - cameraY,
                             item->getZ() - cameraZ, 0.35)) continue;
        const std::string texture = textureForItem(item->getItemId());
        if (!texture.empty()) groups[texture].push_back(item.get());
    }
    if (groups.empty()) return;

    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LEQUAL);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    program_->use();
    program_->setUniformMatrix4("viewProjection", viewProjection.data());
    program_->setUniform3("billboardRight", billboardRight[0], billboardRight[1], billboardRight[2]);
    program_->setUniform3("billboardUp", billboardUp[0], billboardUp[1], billboardUp[2]);
    program_->setUniform("itemSize", 0.5f);
    program_->setUniform("itemTexture", 0);
    glActiveTexture(GL_TEXTURE0);

    // 6 vertices per item (two triangles): corner.xy in [-1,1], uv, center.
    constexpr int cornerIndex[6] = {0, 1, 2, 0, 2, 3};
    constexpr float corners[4][2] = {{-1, -1}, {1, -1}, {1, 1}, {-1, 1}};
    constexpr float uvs[4][2] = {{0, 1}, {1, 1}, {1, 0}, {0, 0}};

    glBindVertexArray(vertexArray_);
    glBindBuffer(GL_ARRAY_BUFFER, vertexBuffer_);
    for (const auto& [texturePath, group] : groups) {
        const auto* texture = textures_->getTexture(texturePath);
        if (!texture) {
            textures_->loadTexture(texturePath);
            const auto* loaded = textures_->getTexture(texturePath);
            if (!loaded) continue;
        }
        textures_->bindTexture(texturePath);

        std::vector<float> vertices;
        vertices.reserve(group.size() * 6 * 7);
        for (const auto* item : group) {
            // Java ItemEntityRenderer: sprite hovers with a sine bob
            // (sin(age/10 + per-entity offset) * 0.1 + 0.1) above the
            // entity origin so it doesn't z-fight with the ground.
            const float bob = std::sin((item->getItemAge() + item->getId()) / 10.0f) * 0.1f + 0.1f;
            // Camera-relative (double math) so far-world coords keep
            // sub-block precision under the translation-free matrix.
            const float cx = static_cast<float>(item->getX() - cameraX);
            const float cy = static_cast<float>(item->getY() - cameraY) + 0.15f + bob;
            const float cz = static_cast<float>(item->getZ() - cameraZ);
            for (int i = 0; i < 6; ++i) {
                const int c = cornerIndex[i];
                vertices.push_back(corners[c][0]);
                vertices.push_back(corners[c][1]);
                vertices.push_back(uvs[c][0]);
                vertices.push_back(uvs[c][1]);
                vertices.push_back(cx);
                vertices.push_back(cy);
                vertices.push_back(cz);
            }
        }
        glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(vertices.size() * sizeof(float)),
                     vertices.data(), GL_DYNAMIC_DRAW);
        glDrawArrays(GL_TRIANGLES, 0, static_cast<GLsizei>(vertices.size() / 7));
    }
    glBindVertexArray(0);
    ShaderProgram::stopUsing();
    glDisable(GL_BLEND);
    glDisable(GL_DEPTH_TEST);
}

void ItemEntityRenderer::shutdown() {
    program_.reset();
    textures_.reset();
    if (vertexBuffer_ != 0) glDeleteBuffers(1, &vertexBuffer_);
    if (vertexArray_ != 0) glDeleteVertexArrays(1, &vertexArray_);
    vertexBuffer_ = 0;
    vertexArray_ = 0;
}

}
