#include "render/WorldRenderer.h"

#include "render/BlockRenderer.h"
#include "render/Camera.h"
#include "render/ShaderProgram.h"

#if defined(__APPLE__)
#define GL_SILENCE_DEPRECATION
#include <OpenGL/gl3.h>
#else
#include <GL/glew.h>
#endif

#include <utility>
#include <cmath>
#include <array>

namespace Render {
namespace {

constexpr const char* SELECTION_VERTEX_SHADER = R"glsl(#version 330 core
layout (location = 0) in vec3 position;
uniform mat4 viewProjection;
void main() {
    gl_Position = viewProjection * vec4(position, 1.0);
}
)glsl";

constexpr const char* SELECTION_FRAGMENT_SHADER = R"glsl(#version 330 core
uniform vec4 lineColor;
out vec4 fragmentColor;
void main() {
    fragmentColor = lineColor;
}
)glsl";

}

WorldRenderer::WorldRenderer() = default;
WorldRenderer::~WorldRenderer() { shutdown(); }

void WorldRenderer::initialize(const std::filesystem::path& assetRoot) {
    if (initialized_) return;
    blockRenderer_ = std::make_unique<BlockRenderer>();
    blockRenderer_->initialize(assetRoot);
    selectionProgram_ = std::make_unique<ShaderProgram>(SELECTION_VERTEX_SHADER, SELECTION_FRAGMENT_SHADER);
    glGenVertexArrays(1, &selectionVertexArray_);
    glGenBuffers(1, &selectionVertexBuffer_);
    glBindVertexArray(selectionVertexArray_);
    glBindBuffer(GL_ARRAY_BUFFER, selectionVertexBuffer_);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 3 * sizeof(float), nullptr);
    glBindVertexArray(0);
    playerRenderer_.initialize(assetRoot);
    passiveAnimalRenderer_.initialize(assetRoot);
    itemEntityRenderer_.initialize(assetRoot);
    initialized_ = true;
}

void WorldRenderer::markChunkDirty(int chunkX, int chunkZ) {
    if (blockRenderer_) blockRenderer_->markChunkDirty(chunkX, chunkZ);
}

void WorldRenderer::refreshAllChunks() {
    if (blockRenderer_) blockRenderer_->refreshAllChunks();
}

void WorldRenderer::render(std::shared_ptr<const network::WorldSnapshot> world,
                           int width, int height,
                           double cameraX, double cameraY, double cameraZ, double cameraEyeHeight,
                           float cameraYaw, float cameraPitch, float fieldOfView,
                           double playerX, double playerY, double playerZ, float playerYaw,
                           float limbAngle, float limbDistance, bool renderPlayer, bool playerSneaking,
                           bool renderHand, int mainHandItem, int offHandItem, float handSwing,
                           const std::vector<std::shared_ptr<entity::PassiveAnimalEntity>>& animals,
                           const std::vector<std::shared_ptr<entity::ItemEntity>>& droppedItems,
                           bool hasBlockTarget, int targetX, int targetY, int targetZ,
                           bool hasBreakingTarget, int breakingX, int breakingY, int breakingZ,
                           int breakingStage) {
    if (!initialized_ || width <= 0 || height <= 0) return;
    const Camera::Matrix4 viewProjection = Camera::makeViewProjection(
        static_cast<float>(width) / height,
        cameraX, cameraY + cameraEyeHeight, cameraZ, cameraYaw, cameraPitch, fieldOfView);
    blockRenderer_->setBreakingOverlay(hasBreakingTarget ? breakingX : 0,
        hasBreakingTarget ? breakingY : 0, hasBreakingTarget ? breakingZ : 0,
        hasBreakingTarget ? breakingStage : -1);
    blockRenderer_->render(world, width, height, cameraPitch, viewProjection);
    passiveAnimalRenderer_.render(viewProjection, cameraX, cameraY + cameraEyeHeight,
                                  cameraZ, animals);
    if (!droppedItems.empty()) {
        // Billboard basis from the same yaw/pitch convention as Camera.
        constexpr float pi = 3.14159265358979323846f;
        const float yaw = cameraYaw * pi / 180.0f;
        const float pitch = cameraPitch * pi / 180.0f;
        const float horizontalScale = std::cos(pitch);
        const std::array<float, 3> forward = {
            -std::sin(yaw) * horizontalScale, -std::sin(pitch),
            std::cos(yaw) * horizontalScale};
        const std::array<float, 3> right = {
            -std::cos(yaw), 0.0f, -std::sin(yaw)};
        // up = cross(right, forward)
        const std::array<float, 3> up = {
            right[1] * forward[2] - right[2] * forward[1],
            right[2] * forward[0] - right[0] * forward[2],
            right[0] * forward[1] - right[1] * forward[0]};
        itemEntityRenderer_.render(viewProjection, right, up, droppedItems);
    }
    if (renderPlayer) {
        glEnable(GL_DEPTH_TEST);
        glDepthFunc(GL_LEQUAL);
        playerRenderer_.render(viewProjection, playerX, playerY, playerZ, playerYaw,
                               limbAngle, limbDistance, playerSneaking);
        glDisable(GL_DEPTH_TEST);
    }
    if (renderHand) {
        const Camera::Matrix4 handProjection = Camera::makeProjection(
            static_cast<float>(width) / height, fieldOfView);
        // Match GameRenderer.renderHand: clear depth so the hand always draws on
        // top of the world but still self-occludes correctly (no inside-out faces).
        glClear(GL_DEPTH_BUFFER_BIT);
        glEnable(GL_DEPTH_TEST);
        glDepthFunc(GL_LEQUAL);
        playerRenderer_.renderFirstPersonHand(handProjection, mainHandItem, offHandItem, handSwing);
        glDisable(GL_DEPTH_TEST);
    }
    if (hasBlockTarget) {
        constexpr float expansion = 0.002f;
        const float minX = static_cast<float>(targetX) - expansion;
        const float minY = static_cast<float>(targetY) - expansion;
        const float minZ = static_cast<float>(targetZ) - expansion;
        const float maxX = static_cast<float>(targetX + 1) + expansion;
        const float maxY = static_cast<float>(targetY + 1) + expansion;
        const float maxZ = static_cast<float>(targetZ + 1) + expansion;
        const std::array<std::array<float, 3>, 8> corners = {{
            {{minX, minY, minZ}}, {{maxX, minY, minZ}},
            {{maxX, minY, maxZ}}, {{minX, minY, maxZ}},
            {{minX, maxY, minZ}}, {{maxX, maxY, minZ}},
            {{maxX, maxY, maxZ}}, {{minX, maxY, maxZ}}
        }};
        constexpr std::array<std::array<int, 2>, 12> edges = {{
            {{0, 1}}, {{1, 2}}, {{2, 3}}, {{3, 0}},
            {{4, 5}}, {{5, 6}}, {{6, 7}}, {{7, 4}},
            {{0, 4}}, {{1, 5}}, {{2, 6}}, {{3, 7}}
        }};
        std::array<float, 72> vertices{};
        std::size_t vertexOffset = 0;
        for (const auto& edge : edges) {
            for (int cornerIndex : edge) {
                for (float coordinate : corners[cornerIndex]) vertices[vertexOffset++] = coordinate;
            }
        }

        glEnable(GL_DEPTH_TEST);
        glDepthFunc(GL_LEQUAL);
        glDepthMask(GL_FALSE);
        glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        glLineWidth(4.0f);
        selectionProgram_->use();
        selectionProgram_->setUniformMatrix4("viewProjection", viewProjection.data());
        selectionProgram_->setUniform4("lineColor", 1.0f, 1.0f, 1.0f, 0.85f);
        glBindVertexArray(selectionVertexArray_);
        glBindBuffer(GL_ARRAY_BUFFER, selectionVertexBuffer_);
        glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(sizeof(vertices)), vertices.data(), GL_DYNAMIC_DRAW);
        glDrawArrays(GL_LINES, 0, static_cast<GLsizei>(vertices.size() / 3));
        glBindVertexArray(0);
        ShaderProgram::stopUsing();
        glDisable(GL_BLEND);
        glDepthMask(GL_TRUE);
        glDisable(GL_DEPTH_TEST);
    }
}

void WorldRenderer::shutdown() {
    passiveAnimalRenderer_.shutdown();
    itemEntityRenderer_.shutdown();
    playerRenderer_.shutdown();
    if (blockRenderer_) blockRenderer_->shutdown();
    blockRenderer_.reset();
    selectionProgram_.reset();
    if (selectionVertexBuffer_ != 0) glDeleteBuffers(1, &selectionVertexBuffer_);
    if (selectionVertexArray_ != 0) glDeleteVertexArrays(1, &selectionVertexArray_);
    selectionVertexBuffer_ = 0;
    selectionVertexArray_ = 0;
    initialized_ = false;
}

bool WorldRenderer::isMeshPending() const {
    return blockRenderer_ && blockRenderer_->isMeshPending();
}

}