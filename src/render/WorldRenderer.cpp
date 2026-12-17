#include "render/WorldRenderer.h"

#include "block/Blocks.h"
#include "entity/ItemEntity.h"
#include "entity/EntityType.h"
#include "render/BlockRenderer.h"
#include "render/Camera.h"
#include "render/ShaderProgram.h"
#include "render/SkyRenderer.h"
#include "util/FrameProfiler.h"

#if defined(__APPLE__)
#define GL_SILENCE_DEPRECATION
#include <OpenGL/gl3.h>
#else
#include <GL/glew.h>
#endif

#include <utility>
#include <cmath>
#include <array>
#include <mutex>
#include <vector>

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

// Sphere-vs-frustum test matching PassiveAnimalRenderer's per-entity cull:
// projects the sphere centre into clip space and inflates the box by the
// sphere radius projected onto each clip axis.
bool isSphereVisible(const Camera::Matrix4& matrix,
                     double cx, double cy, double cz, double radius) {
    const auto& m = matrix;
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

}

WorldRenderer::WorldRenderer() = default;
WorldRenderer::~WorldRenderer() { shutdown(); }

void WorldRenderer::initialize(const std::filesystem::path& assetRoot) {
    if (initialized_) return;
    blockRenderer_ = std::make_unique<BlockRenderer>();
    blockRenderer_->initialize(assetRoot);
    skyRenderer_ = std::make_unique<SkyRenderer>();
    skyRenderer_->initialize(assetRoot);
    blockRenderer_->setSkyRenderer(skyRenderer_.get());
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
    itemFrameRenderer_.initialize(assetRoot);
    enchantBookRenderer_.initialize(assetRoot);
    explosionRenderer_.initialize(assetRoot);
    fireOverlayRenderer_.initialize(assetRoot);
    dragonBeamRenderer_.initialize(assetRoot);
    initialized_ = true;
}

void WorldRenderer::markChunkDirty(int chunkX, int chunkZ) {
    if (blockRenderer_) blockRenderer_->markChunkDirty(chunkX, chunkZ);
}

void WorldRenderer::refreshAllChunks() {
    if (blockRenderer_) blockRenderer_->refreshAllChunks();
}

void WorldRenderer::setMipmaps(int levels) {
    if (blockRenderer_) blockRenderer_->setMipmaps(levels);
}

void WorldRenderer::render(std::shared_ptr<const network::WorldSnapshot> world,
                           int width, int height,
                           const Render::RenderEnvironment& renderEnv,
                           double cameraX, double cameraY, double cameraZ, double cameraEyeHeight,
                           float cameraYaw, float cameraPitch, float fieldOfView,
                           double playerX, double playerY, double playerZ, float playerYaw,
                           float limbAngle, float limbDistance, bool renderPlayer, bool playerSneaking,
                           bool renderHand, int mainHandItem, int offHandItem, float handSwing,
                           const std::vector<std::shared_ptr<entity::PassiveAnimalEntity>>& animals,
                           const std::vector<std::shared_ptr<entity::ItemEntity>>& droppedItems,
                           const std::vector<RemotePlayerView>& remotePlayers,
                           const RemotePlayerView* selfView,
                           bool hasBlockTarget, int targetX, int targetY, int targetZ,
                           bool hasBreakingTarget, int breakingX, int breakingY, int breakingZ,
                           int breakingStage, bool showEntityHitboxes) {
    if (!initialized_ || width <= 0 || height <= 0) return;
    auto& profiler = util::FrameProfiler::instance();
    const double cameraEyeY = cameraY + cameraEyeHeight;
    // Java GameRenderer.renderWorld: "camera" covers camera.update + the
    // projection setup; WorldRenderer.render's first profiler.swap pops it
    // so the world passes become siblings under "level".
    profiler.push("camera");
    const Camera::Matrix4 viewProjection = Camera::makeViewProjection(
        static_cast<float>(width) / height,
        cameraX, cameraEyeY, cameraZ, cameraYaw, cameraPitch, fieldOfView);
    // Translation-free matrix: every world-space vertex/instance is made
    // camera-relative on the CPU (or in-shader via camPosHi/Lo for the
    // baked block meshes) so float32 stays precise at ~1e6 coords.
    const CameraOffset camOffset = cameraOffset(cameraX, cameraEyeY, cameraZ);
    blockRenderer_->setBreakingOverlay(hasBreakingTarget ? breakingX : 0,
        hasBreakingTarget ? breakingY : 0, hasBreakingTarget ? breakingZ : 0,
        hasBreakingTarget ? breakingStage : -1);
    // BlockRenderer::render runs its own profiler.swap chain (updatechunks,
    // culling, sky, terrain, translucent, destroyProgress) — the first swap
    // pops "camera" exactly like Java's WorldRenderer.render.
    blockRenderer_->render(world, width, height, renderEnv, cameraPitch,
                           viewProjection, camOffset, cameraYaw, fieldOfView);
    profiler.swap("entities");
    passiveAnimalRenderer_.render(viewProjection, cameraX, cameraEyeY, cameraZ,
                                  cameraYaw, animals);
    itemFrameRenderer_.render(viewProjection, cameraX, cameraEyeY, cameraZ, animals);
    enchantBookRenderer_.render(viewProjection, cameraX, cameraEyeY, cameraZ,
                                world.get(), playerX, playerY, playerZ);
    // Billboard basis from the same yaw/pitch convention as Camera —
    // shared by dropped items and explosion particles.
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
    const double itemCamY = cameraEyeY;
    if (!droppedItems.empty()) {
        itemEntityRenderer_.render(viewProjection, right, up,
                                   cameraX, itemCamY, cameraZ, droppedItems);
    }
    // Java EnderDragonDeathFeatureRenderer runs inside the dragon's entity
    // render — additive beams anchored at the corpse, fading over the last
    // 20% of the 200-tick animation.
    if (dragonBeamsActive_) {
        dragonBeamRenderer_.render(viewProjection,
                                   cameraX, itemCamY, cameraZ,
                                   beamX_, beamY_, beamZ_, beamProgress_);
    }
    if (renderPlayer) {
        glEnable(GL_DEPTH_TEST);
        glDepthFunc(GL_LEQUAL);
        // Third-person self: skin/armor/held items/head rotation come from
        // the local inventory when the caller supplies a self view.
        playerRenderer_.render(viewProjection, playerX, playerY, playerZ, playerYaw,
                               cameraX, cameraEyeY, cameraZ,
                               limbAngle, limbDistance, playerSneaking,
                               selfView ? selfView->skinTexture : std::string{},
                               selfView ? selfView->armor
                                        : std::array<ArmorPieceView, 4>{},
                               selfView ? selfView->mainHandItem : 0,
                               selfView ? selfView->offHandItem : 0,
                               selfView ? selfView->headYaw : 0.0f,
                               selfView ? selfView->pitch : 0.0f,
                               selfView ? selfView->hurtFlash : 0.0f,
                               true,
                               selfView && selfView->fallFlying,
                               selfView && selfView->elytra,
                               selfView ? selfView->velY : 0.0f,
                               selfView ? selfView->velMag : 0.0f);
        glDisable(GL_DEPTH_TEST);
    }
    // Other players (Java PlayerSpawn + entity movement + equipment).
    if (!remotePlayers.empty()) {
        glEnable(GL_DEPTH_TEST);
        glDepthFunc(GL_LEQUAL);
        const double camY = cameraEyeY;
        for (const auto& remote : remotePlayers) {
            // Frustum cull: entity-dense servers track hundreds of players;
            // off-screen ones cost a full model rebuild + several draw
            // calls each otherwise. Sphere covers the 0.6x1.8 player box.
            if (!isSphereVisible(viewProjection, remote.x - cameraX,
                                 remote.y + 0.9 - cameraEyeY,
                                 remote.z - cameraZ, 1.0)) continue;
            // Distance LOD: past ~64 blocks (the nametag cutoff) armor and
            // held items are sub-pixel anyway — body only.
            const double ddx = remote.x - cameraX;
            const double ddy = remote.y - camY;
            const double ddz = remote.z - cameraZ;
            const bool fullDetail =
                ddx * ddx + ddy * ddy + ddz * ddz <= 64.0 * 64.0;
            playerRenderer_.render(viewProjection, remote.x, remote.y, remote.z,
                                   remote.yaw, cameraX, cameraEyeY, cameraZ,
                                   remote.limbAngle, remote.limbDistance,
                                   remote.sneaking, remote.skinTexture, remote.armor,
                                   fullDetail ? remote.mainHandItem : 0,
                                   fullDetail ? remote.offHandItem : 0,
                                   remote.headYaw, remote.pitch, remote.hurtFlash,
                                   fullDetail, remote.fallFlying,
                                   remote.elytra, remote.velY, remote.velMag);
        }
        glDisable(GL_DEPTH_TEST);
    }
    // Java WorldRenderer.render order: entities -> blockentities ->
    // destroyProgress -> outline -> translucent -> string -> particles ->
    // clouds -> weather. Block-entity and string renderers aren't ported
    // yet — emitted empty so every 1.16 field exists in the tree.
    profiler.swap("blockentities");
    profiler.swap("string");
    profiler.swap("particles");
    if (!explosionParticles_.empty()) {
        explosionRenderer_.render(viewProjection, right, up,
                                  cameraX, itemCamY, cameraZ, explosionParticles_);
        explosionParticles_.clear();
    }
    if (skyRenderer_) {
        const float aspect = static_cast<float>(width) / height;
        const Camera::Matrix4 projection =
            Camera::makeProjection(aspect, fieldOfView);
        const Camera::Matrix4 camRotation =
            Camera::makeViewRotation(cameraYaw, cameraPitch);
        profiler.swap("clouds");
        skyRenderer_->renderClouds(projection, camRotation, renderEnv.env,
                                   cameraX, cameraEyeY, cameraZ, aspect,
                                   fieldOfView, renderEnv.fancyGraphics);
        profiler.swap("weather");
        skyRenderer_->renderWeather(world, viewProjection, renderEnv.env,
                                    cameraX, cameraEyeY, cameraZ,
                                    renderEnv.fancyGraphics);
    }
    // Java GameRenderer.renderWorld swaps to "hand" after worldRenderer.render
    // returns — the hand + fire overlay are level's last children.
    profiler.swap("hand");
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
    // Java GameRenderer.renderWorld -> InGameOverlayRenderer.renderOverlays
    // runs after the hand: the two view-space flame quads sit on top of
    // everything in the world pass.
    if (fireOverlay_) {
        fireOverlayRenderer_.render(viewProjection, right, up, forward);
    }
    // F3+B hitboxes are entity debug rendering — fold them into the
    // "entities" section like Java's per-entity hitbox pass.
    profiler.swap("entities");
    if (showEntityHitboxes) {
        // Java EntityRenderDispatcher.renderHitbox (F3+B): every entity
        // gets a white bounding-box outline; the dragon additionally gets
        // green boxes per EnderDragonPart; living entities get a small red
        // box at eye height plus a blue line along the view vector. All
        // lines render untextured, unblended, with depth writes off.
        std::vector<float> whiteVertices;
        std::vector<float> greenVertices;
        std::vector<float> redVertices;
        std::vector<float> blueVertices;
        auto appendBox = [&](std::vector<float>& out, double x1, double y1, double z1,
                            double x2, double y2, double z2) {
            // Camera-relative in double: casting absolute ~1e6 coords to
            // float first would reintroduce the precision loss we're
            // removing.
            const double ox = camOffset.hi[0] + camOffset.lo[0];
            const double oy = camOffset.hi[1] + camOffset.lo[1];
            const double oz = camOffset.hi[2] + camOffset.lo[2];
            const std::array<std::array<float, 3>, 8> corners = {{
                {{static_cast<float>(x1 - ox), static_cast<float>(y1 - oy), static_cast<float>(z1 - oz)}},
                {{static_cast<float>(x2 - ox), static_cast<float>(y1 - oy), static_cast<float>(z1 - oz)}},
                {{static_cast<float>(x2 - ox), static_cast<float>(y1 - oy), static_cast<float>(z2 - oz)}},
                {{static_cast<float>(x1 - ox), static_cast<float>(y1 - oy), static_cast<float>(z2 - oz)}},
                {{static_cast<float>(x1 - ox), static_cast<float>(y2 - oy), static_cast<float>(z1 - oz)}},
                {{static_cast<float>(x2 - ox), static_cast<float>(y2 - oy), static_cast<float>(z1 - oz)}},
                {{static_cast<float>(x2 - ox), static_cast<float>(y2 - oy), static_cast<float>(z2 - oz)}},
                {{static_cast<float>(x1 - ox), static_cast<float>(y2 - oy), static_cast<float>(z2 - oz)}}
            }};
            constexpr std::array<std::array<int, 2>, 12> edges = {{
                {{0, 1}}, {{1, 2}}, {{2, 3}}, {{3, 0}},
                {{4, 5}}, {{5, 6}}, {{6, 7}}, {{7, 4}},
                {{0, 4}}, {{1, 5}}, {{2, 6}}, {{3, 7}}
            }};
            for (const auto& edge : edges) {
                for (int cornerIndex : edge) {
                    for (float coordinate : corners[cornerIndex])
                        out.push_back(coordinate);
                }
            }
        };
        // Java: red eye-height box + blue 2-block look line for LivingEntity.
        auto appendLivingMarkers = [&](double x, double y, double z, float yawDeg,
                                       float pitchDeg, double width, double eyeHeight) {
            const double half = width * 0.5;
            appendBox(redVertices, x - half, y + eyeHeight - 0.01, z - half,
                      x + half, y + eyeHeight + 0.01, z + half);
            const double yaw = static_cast<double>(yawDeg) * (M_PI / 180.0);
            const double pitch = static_cast<double>(pitchDeg) * (M_PI / 180.0);
            const double dirX = -std::sin(yaw) * std::cos(pitch);
            const double dirY = -std::sin(pitch);
            const double dirZ = std::cos(yaw) * std::cos(pitch);
            const double ex = x, ey = y + eyeHeight, ez = z;
            const double bx0 = ex - camOffset.hi[0] - camOffset.lo[0];
            const double by0 = ey - camOffset.hi[1] - camOffset.lo[1];
            const double bz0 = ez - camOffset.hi[2] - camOffset.lo[2];
            blueVertices.push_back(static_cast<float>(bx0));
            blueVertices.push_back(static_cast<float>(by0));
            blueVertices.push_back(static_cast<float>(bz0));
            blueVertices.push_back(static_cast<float>(bx0 + dirX * 2.0));
            blueVertices.push_back(static_cast<float>(by0 + dirY * 2.0));
            blueVertices.push_back(static_cast<float>(bz0 + dirZ * 2.0));
        };
        for (const auto& animal : animals) {
            if (!animal || animal->isDead()) continue;
            const auto box = animal->getBoundingBox();
            appendBox(whiteVertices, box.x1, box.y1, box.z1,
                      box.x2, box.y2, box.z2);
            if (const auto* parts =
                    passiveAnimalRenderer_.dragonPartBoxes(animal->getId())) {
                for (const auto& part : *parts)
                    appendBox(greenVertices, part.x1, part.y1, part.z1,
                              part.x2, part.y2, part.z2);
            }
            if (const auto* type = animal->getType()) {
                appendLivingMarkers(animal->getX(), animal->getY(), animal->getZ(),
                                    animal->getYaw(), animal->getPitch(),
                                    type->width, type->height * 0.85);
            }
        }
        for (const auto& item : droppedItems) {
            if (!item) continue;
            constexpr double half = 0.125;
            appendBox(whiteVertices, item->getX() - half, item->getY() - half, item->getZ() - half,
                      item->getX() + half, item->getY() + half, item->getZ() + half);
        }
        for (const auto& remote : remotePlayers) {
            // Java PlayerEntity dimensions: 0.6 wide, 1.8 tall (1.5
            // sneaking); the look line follows headYaw/pitch.
            constexpr double half = 0.3;
            const double height = remote.sneaking ? 1.5 : 1.8;
            appendBox(whiteVertices, remote.x - half, remote.y, remote.z - half,
                      remote.x + half, remote.y + height, remote.z + half);
            appendLivingMarkers(remote.x, remote.y, remote.z, remote.headYaw,
                                remote.pitch, 0.6, 1.62);
        }
        // Own hitbox only when the body is actually rendered — in first
        // person the camera sits inside it and the box just clutters the view.
        if (renderPlayer) {
            constexpr double halfWidth = 0.3;
            const double height = playerSneaking ? 1.5 : 1.8;
            appendBox(whiteVertices, playerX - halfWidth, playerY, playerZ - halfWidth,
                      playerX + halfWidth, playerY + height, playerZ + halfWidth);
            appendLivingMarkers(playerX, playerY, playerZ, playerYaw,
                                0.0f, 0.6, 1.62);
        }
        const std::array<std::pair<const std::vector<float>*, std::array<float, 4>>, 4> groups = {{
            {&whiteVertices, {1.0f, 1.0f, 1.0f, 1.0f}},    // Java white box
            {&greenVertices, {0.25f, 1.0f, 0.0f, 1.0f}},  // dragon parts
            {&redVertices, {1.0f, 0.0f, 0.0f, 1.0f}},     // eye box
            {&blueVertices, {0.0f, 0.0f, 1.0f, 1.0f}},    // look line
        }};
        glEnable(GL_DEPTH_TEST);
        glDepthFunc(GL_LEQUAL);
        glDepthMask(GL_FALSE);
        glDisable(GL_BLEND);
        glLineWidth(1.0f);
        selectionProgram_->use();
        selectionProgram_->setUniformMatrix4("viewProjection", viewProjection.data());
        glBindVertexArray(selectionVertexArray_);
        glBindBuffer(GL_ARRAY_BUFFER, selectionVertexBuffer_);
        for (const auto& [vertices, color] : groups) {
            if (vertices->empty()) continue;
            selectionProgram_->setUniform4("lineColor",
                color[0], color[1], color[2], color[3]);
            glBufferData(GL_ARRAY_BUFFER,
                static_cast<GLsizeiptr>(vertices->size() * sizeof(float)),
                vertices->data(), GL_DYNAMIC_DRAW);
            glDrawArrays(GL_LINES, 0,
                static_cast<GLsizei>(vertices->size() / 3));
        }
        glBindVertexArray(0);
        ShaderProgram::stopUsing();
        glDepthMask(GL_TRUE);
        glDisable(GL_DEPTH_TEST);
    }
    // Java WorldRenderer's "outline" section: the block-selection outline.
    profiler.swap("outline");
    if (hasBlockTarget) {
        constexpr float expansion = 0.002f;
        // Java WorldRenderer.renderBlockOutline draws the outline shape's
        // edges; collisionShapes is our closest shape table (empty for
        // non-solid decor -> fall back to the full cube).
        std::vector<std::array<float, 6>> boxes;
        std::uint16_t targetId = 0;
        if (world) {
            std::lock_guard<std::mutex> lock(*world->blocksMutex);
            targetId = world->getBlock(targetX - world->originX, targetY,
                                       targetZ - world->originZ);
        }
        const auto& targetShapes = block::Blocks::collisionShapes(targetId);
        const bool fullCube = targetShapes.size() == 1 &&
            targetShapes[0][0] == 0.0f && targetShapes[0][1] == 0.0f &&
            targetShapes[0][2] == 0.0f && targetShapes[0][3] == 1.0f &&
            targetShapes[0][4] == 1.0f && targetShapes[0][5] == 1.0f;
        if (!targetShapes.empty() && !fullCube) {
            for (const auto& s : targetShapes) {
                boxes.push_back({
                    static_cast<float>(static_cast<double>(targetX) + s[0] -
                                       camOffset.hi[0] - camOffset.lo[0]) - expansion,
                    static_cast<float>(static_cast<double>(targetY) + s[1] -
                                       camOffset.hi[1] - camOffset.lo[1]) - expansion,
                    static_cast<float>(static_cast<double>(targetZ) + s[2] -
                                       camOffset.hi[2] - camOffset.lo[2]) - expansion,
                    static_cast<float>(static_cast<double>(targetX) + s[3] -
                                       camOffset.hi[0] - camOffset.lo[0]) + expansion,
                    static_cast<float>(static_cast<double>(targetY) + s[4] -
                                       camOffset.hi[1] - camOffset.lo[1]) + expansion,
                    static_cast<float>(static_cast<double>(targetZ) + s[5] -
                                       camOffset.hi[2] - camOffset.lo[2]) + expansion});
            }
        } else {
            const float minX = static_cast<float>(
                static_cast<double>(targetX) - camOffset.hi[0] - camOffset.lo[0]) - expansion;
            const float minY = static_cast<float>(
                static_cast<double>(targetY) - camOffset.hi[1] - camOffset.lo[1]) - expansion;
            const float minZ = static_cast<float>(
                static_cast<double>(targetZ) - camOffset.hi[2] - camOffset.lo[2]) - expansion;
            boxes.push_back({minX, minY, minZ,
                             minX + 1.0f + 2.0f * expansion,
                             minY + 1.0f + 2.0f * expansion,
                             minZ + 1.0f + 2.0f * expansion});
        }
        constexpr std::array<std::array<int, 2>, 12> edges = {{
            {{0, 1}}, {{1, 2}}, {{2, 3}}, {{3, 0}},
            {{4, 5}}, {{5, 6}}, {{6, 7}}, {{7, 4}},
            {{0, 4}}, {{1, 5}}, {{2, 6}}, {{3, 7}}
        }};
        std::vector<float> vertices;
        vertices.reserve(boxes.size() * 24 * 3);
        for (const auto& box : boxes) {
            const std::array<std::array<float, 3>, 8> corners = {{
                {{box[0], box[1], box[2]}}, {{box[3], box[1], box[2]}},
                {{box[3], box[1], box[5]}}, {{box[0], box[1], box[5]}},
                {{box[0], box[4], box[2]}}, {{box[3], box[4], box[2]}},
                {{box[3], box[4], box[5]}}, {{box[0], box[4], box[5]}}
            }};
            for (const auto& edge : edges) {
                for (int cornerIndex : edge) {
                    for (float coordinate : corners[cornerIndex])
                        vertices.push_back(coordinate);
                }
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
        glBufferData(GL_ARRAY_BUFFER,
            static_cast<GLsizeiptr>(vertices.size() * sizeof(float)),
            vertices.data(), GL_DYNAMIC_DRAW);
        glDrawArrays(GL_LINES, 0, static_cast<GLsizei>(vertices.size() / 3));
        glBindVertexArray(0);
        ShaderProgram::stopUsing();
        glDisable(GL_BLEND);
        glDepthMask(GL_TRUE);
        glDisable(GL_DEPTH_TEST);
    }
    profiler.pop();  // "outline" — leaves "level" on top for renderWorld()
}

void WorldRenderer::shutdown() {
    passiveAnimalRenderer_.shutdown();
    itemEntityRenderer_.shutdown();
    itemFrameRenderer_.shutdown();
    enchantBookRenderer_.shutdown();
    explosionRenderer_.shutdown();
    fireOverlayRenderer_.shutdown();
    dragonBeamRenderer_.shutdown();
    playerRenderer_.shutdown();
    if (blockRenderer_) blockRenderer_->shutdown();
    blockRenderer_.reset();
    skyRenderer_.reset();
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