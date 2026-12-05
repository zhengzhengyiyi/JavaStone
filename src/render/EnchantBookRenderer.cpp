#include "render/EnchantBookRenderer.h"

#if defined(__APPLE__)
#define GL_SILENCE_DEPRECATION
#include <OpenGL/gl3.h>
#else
#include <GL/glew.h>
#endif

#include "block/Blocks.h"
#include "network/Packets.h"
#include "render/ShaderProgram.h"
#include "render/TextureManager.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <random>
#include <vector>

namespace Render {
namespace {

constexpr const char* VERTEX_SHADER = R"glsl(#version 330 core
layout (location = 0) in vec3 position;
layout (location = 1) in vec2 texCoordIn;
uniform mat4 viewProjection;
out vec2 texCoord;
void main() {
    gl_Position = viewProjection * vec4(position, 1.0);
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

constexpr float kPi = 3.14159265358979323846f;

struct V3 { float x, y, z; };

V3 rotX(V3 p, float a) {
    const float c = std::cos(a), s = std::sin(a);
    return {p.x, c * p.y - s * p.z, s * p.y + c * p.z};
}
V3 rotY(V3 p, float a) {
    const float c = std::cos(a), s = std::sin(a);
    return {c * p.x + s * p.z, p.y, -s * p.x + c * p.z};
}
V3 rotZ(V3 p, float a) {
    const float c = std::cos(a), s = std::sin(a);
    return {c * p.x - s * p.y, s * p.x + c * p.y, p.z};
}

// Java BookModel part: cuboid bounds, texture offset (texels), pivot,
// yaw in radians.
struct BookPart {
    float x0, y0, z0, x1, y1, z1;
    int tu, tv;
    float pivotX, pivotY, pivotZ;
    float yaw;
};

// Java Box polygon table: corner quads + texel UV rect. Quad corner
// order maps to UV corners (u2,v1),(u1,v1),(u1,v2),(u2,v2).
struct BookFace { int c[4]; float u1, v1, u2, v2; };

// Builds the seven BookModel parts for the given animation state.
// coverSway mirrors setPageAngles' h = (sin(ticks*0.02)*0.1+1.25)*speed.
std::vector<BookPart> bookParts(float ticks, float speed, float pageL,
                                float pageR) {
    const float sway = (std::sin(ticks * 0.02f) * 0.1f + 1.25f) * speed;
    const float pivotX = std::sin(sway);
    return {
        {-6,-5,0, 0,5,0,  0,0,  0,0,-1,  kPi + sway},
        { 0,-5,0, 6,5,0, 16,0, 0,0, 1,  -sway},
        {-1,-5,0, 1,5,0, 12,0, 0,0,0,   kPi * 0.5f},
        { 0,-4,-0.99f, 5,4,0.01f, 0,10, pivotX,0,0,  sway},
        { 0,-4,-0.01f, 5,4,0.99f, 12,10, pivotX,0,0, -sway},
        { 0,-4,0, 5,4,0, 24,10, pivotX,0,0,  sway - sway * 2.0f * pageL},
        { 0,-4,0, 5,4,0, 24,10, pivotX,0,0,  sway - sway * 2.0f * pageR},
    };
}

} // namespace

EnchantBookRenderer::EnchantBookRenderer() = default;

EnchantBookRenderer::~EnchantBookRenderer() {
    shutdown();
}

void EnchantBookRenderer::initialize(const std::filesystem::path& assetRoot) {
    if (initialized_) return;
    program_ = std::make_unique<ShaderProgram>(VERTEX_SHADER, FRAGMENT_SHADER);
    textures_ = std::make_unique<TextureManager>(assetRoot);
    glGenVertexArrays(1, &vertexArray_);
    glGenBuffers(1, &vertexBuffer_);
    glBindVertexArray(vertexArray_);
    glBindBuffer(GL_ARRAY_BUFFER, vertexBuffer_);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 5 * sizeof(float), nullptr);
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, 5 * sizeof(float),
                          reinterpret_cast<void*>(3 * sizeof(float)));
    glBindVertexArray(0);
    if (const auto* entry = block::Blocks::registry().get(
            "minecraft:enchanting_table"))
        tableBlockId_ = static_cast<std::uint16_t>(entry->rawId);
    tableIdResolved_ = true;
    initialized_ = true;
}

EnchantBookRenderer::Anim& EnchantBookRenderer::animFor(std::int64_t key,
                                                      double now) {
    auto& anim = anims_[key];
    if (anim.lastUpdate < 0.0) anim.lastUpdate = now;
    return anim;
}

void EnchantBookRenderer::emitBookVerts(
    std::vector<float>& out, const Anim& anim, double bx, double by,
    double bz, double cameraX, double cameraY, double cameraZ, float partial) {

    // Page angles: Java lerps pageAngle->nextPageAngle; they are equal
    // after each tick, so nextPageAngle is the live value.
    auto pageAngle = [&](float offset) {
        float a = anim.nextPageAngle + offset;
        a = (a - std::floor(a)) * 1.6f - 0.3f;
        return std::clamp(a, 0.0f, 1.0f);
    };
    const float pageL = pageAngle(0.25f);
    const float pageR = pageAngle(0.75f);
    const float speed = std::clamp(
        anim.turnSpeed + (anim.nextTurnSpeed - anim.turnSpeed) * partial,
        0.0f, 1.0f);

    // Render yaw: lerp prev->current, wrapped to [-pi,pi] like Java.
    float k = anim.prevYaw + (anim.yaw - anim.prevYaw) * partial;
    while (k >= kPi) k -= kPi * 2.0f;
    while (k < -kPi) k += kPi * 2.0f;
    const float yawRad = -k;                    // rotatef(-k*57.29, Y)
    const float tiltRad = 80.0f * kPi / 180.0f; // rotatef(80, Z)

    const float bobY = 0.1f +
        std::sin((anim.ticks + partial) * 0.1f) * 0.01f;
    const V3 origin{static_cast<float>(bx + 0.5),
                    static_cast<float>(by + 0.75 + bobY),
                    static_cast<float>(bz + 0.5)};

    const std::vector<BookPart> parts =
        bookParts(anim.ticks + partial, speed, pageL, pageR);

    for (const BookPart& part : parts) {
        const float sx = part.x1 - part.x0, sy = part.y1 - part.y0,
                    sz = part.z1 - part.z0;
        const V3 corner[8] = {
            {part.x0, part.y0, part.z0}, {part.x1, part.y0, part.z0},
            {part.x1, part.y1, part.z0}, {part.x0, part.y1, part.z0},
            {part.x0, part.y0, part.z1}, {part.x1, part.y0, part.z1},
            {part.x1, part.y1, part.z1}, {part.x0, part.y1, part.z1},
        };
        const BookFace faces[6] = {
            {{5,1,2,6}, static_cast<float>(part.tu) + sz + sx, static_cast<float>(part.tv) + sz,
             static_cast<float>(part.tu) + sz + sx + sz, static_cast<float>(part.tv) + sz + sy},
            {{0,4,7,3}, static_cast<float>(part.tu), static_cast<float>(part.tv) + sz,
             static_cast<float>(part.tu) + sz, static_cast<float>(part.tv) + sz + sy},
            {{5,4,0,1}, static_cast<float>(part.tu) + sz, static_cast<float>(part.tv),
             static_cast<float>(part.tu) + sz + sx, static_cast<float>(part.tv) + sz},
            {{2,3,7,6}, static_cast<float>(part.tu) + sz + sx, static_cast<float>(part.tv) + sz,
             static_cast<float>(part.tu) + sz + sx + sx, static_cast<float>(part.tv)},
            {{1,0,3,2}, static_cast<float>(part.tu) + sz, static_cast<float>(part.tv) + sz,
             static_cast<float>(part.tu) + sz + sx, static_cast<float>(part.tv) + sz + sy},
            {{4,5,6,7}, static_cast<float>(part.tu) + sz + sx + sz, static_cast<float>(part.tv) + sz,
             static_cast<float>(part.tu) + sz + sx + sz + sx, static_cast<float>(part.tv) + sz + sy},
        };
        const int triOrder[6] = {0, 1, 2, 0, 2, 3};
        for (const BookFace& f : faces) {
            V3 world[4];
            float uvs[4][2];
            bool degenerate = false;
            for (int i = 0; i < 4; ++i) {
                V3 p = corner[f.c[i]];
                p.x *= 0.0625f; p.y *= 0.0625f; p.z *= 0.0625f;
                // ModelPart: T(pivot*scale) * Ry(yaw).
                const float cy = std::cos(part.yaw), sy = std::sin(part.yaw);
                V3 rp{cy * p.x + sy * p.z, p.y, -sy * p.x + cy * p.z};
                rp.x += part.pivotX * 0.0625f;
                rp.y += part.pivotY * 0.0625f;
                rp.z += part.pivotZ * 0.0625f;
                // EnchantingTableBlockEntityRenderer: T * Ry(-k) * Rz(80).
                rp = rotZ(rp, tiltRad);
                rp = rotY(rp, yawRad);
                world[i] = {origin.x + rp.x, origin.y + rp.y, origin.z + rp.z};
                // Entity textures store v bottom-up: uv v = 1 - texel/H.
                const float uvsT[4][2] = {
                    {f.u2 / 64.0f, f.v1 / 32.0f}, {f.u1 / 64.0f, f.v1 / 32.0f},
                    {f.u1 / 64.0f, f.v2 / 32.0f}, {f.u2 / 64.0f, f.v2 / 32.0f},
                };
                uvs[i][0] = uvsT[i][0];
                uvs[i][1] = 1.0f - uvsT[i][1];
            }
            // Skip collapsed faces (flat cuboids -> lines/points).
            {
                const V3& a = world[0];
                const float ux = world[1].x - a.x, uy = world[1].y - a.y,
                            uz = world[1].z - a.z;
                const float vx = world[2].x - a.x, vy = world[2].y - a.y,
                            vz = world[2].z - a.z;
                const float nx = uy * vz - uz * vy, ny = uz * vx - ux * vz,
                            nz = ux * vy - uy * vx;
                degenerate = (nx * nx + ny * ny + nz * nz) < 1e-10f;
            }
            if (degenerate) continue;
            for (const int i : triOrder) {
                out.push_back(static_cast<float>(
                    static_cast<double>(world[i].x) - cameraX));
                out.push_back(static_cast<float>(
                    static_cast<double>(world[i].y) - cameraY));
                out.push_back(static_cast<float>(
                    static_cast<double>(world[i].z) - cameraZ));
                out.push_back(uvs[i][0]);
                out.push_back(uvs[i][1]);
            }
        }
    }
}

void EnchantBookRenderer::render(
    const std::array<float, 16>& viewProjection, double cameraX,
    double cameraY, double cameraZ, const network::WorldSnapshot* world,
    double playerX, double playerY, double playerZ) {
    if (!initialized_ || !world || !world->isValid() || !tableIdResolved_ ||
        tableBlockId_ == 0)
        return;

    const double now = std::chrono::duration<double>(
        std::chrono::steady_clock::now().time_since_epoch()).count();
    static double lastNow = -1.0;
    double dt = lastNow < 0.0 ? 0.016 : now - lastNow;
    lastNow = now;
    dt = std::clamp(dt, 0.0, 0.1);
    const float dtTicks = static_cast<float>(dt * 20.0);
    // Fractional position inside the current 50ms tick (Java partialTick).
    const float partial = std::clamp(
        static_cast<float>(now * 20.0 - std::floor(now * 20.0)),
        0.0f, 1.0f);

    // Scan a camera-centered box for enchanting tables (local x/z, world y).
    constexpr int kRange = 30;
    const int cx = static_cast<int>(std::floor(cameraX));
    const int cy = static_cast<int>(std::floor(cameraY));
    const int cz = static_cast<int>(std::floor(cameraZ));
    const int minWX = std::max(world->originX, cx - kRange);
    const int maxWX = std::min(world->originX + world->width - 1, cx + kRange);
    const int minWY = std::max(world->minY, cy - kRange);
    const int maxWY = std::min(world->minY + world->height - 1, cy + kRange);
    const int minWZ = std::max(world->originZ, cz - kRange);
    const int maxWZ = std::min(world->originZ + world->depth - 1, cz + kRange);

    static std::mt19937 rng{std::random_device{}()};
    std::vector<float> verts;
    verts.reserve(4096);

    for (int wy = minWY; wy <= maxWY; ++wy) {
        for (int wz = minWZ; wz <= maxWZ; ++wz) {
            const int lz = wz - world->originZ;
            for (int wx = minWX; wx <= maxWX; ++wx) {
                const int lx = wx - world->originX;
                if (world->getBlock(lx, wy, lz) != tableBlockId_) continue;

                const std::int64_t key =
                    (static_cast<std::int64_t>(wx) << 40) ^
                    (static_cast<std::int64_t>(wy) << 20) ^
                    static_cast<std::int64_t>(wz);
                Anim& anim = animFor(key, now);

                // EnchantingTableBlockEntity.tick, scaled by dtTicks.
                anim.turnSpeed = anim.nextTurnSpeed;
                anim.prevYaw = anim.yaw;
                const double dx = playerX - (wx + 0.5);
                const double dy = playerY - (wy + 0.5);
                const double dz = playerZ - (wz + 0.5);
                const double distSq = dx * dx + dy * dy + dz * dz;
                if (distSq < 9.0) { // within 3 blocks
                    anim.targetYaw = static_cast<float>(std::atan2(dz, dx));
                    anim.nextTurnSpeed += 0.1f * dtTicks;
                    if (anim.nextTurnSpeed < 0.5f ||
                        static_cast<float>(rng() % 4000) < dtTicks * 100.0f) {
                        const float before = anim.driftTarget;
                        do {
                            anim.driftTarget += static_cast<float>(
                                static_cast<int>(rng() % 4) -
                                static_cast<int>(rng() % 4));
                        } while (anim.driftTarget == before);
                    }
                } else {
                    anim.targetYaw += 0.02f * dtTicks;
                    anim.nextTurnSpeed -= 0.1f * dtTicks;
                }
                anim.nextTurnSpeed =
                    std::clamp(anim.nextTurnSpeed, 0.0f, 1.0f);

                float g = anim.targetYaw - anim.yaw;
                while (g >= kPi) g -= kPi * 2.0f;
                while (g < -kPi) g += kPi * 2.0f;
                anim.yaw += g * 0.4f * dtTicks;
                anim.ticks += dtTicks;

                float h = (anim.driftTarget - anim.nextPageAngle) * 0.4f;
                h = std::clamp(h, -0.2f, 0.2f);
                anim.driftVel += (h - anim.driftVel) * 0.9f * dtTicks;
                anim.nextPageAngle += anim.driftVel * dtTicks;

                emitBookVerts(verts, anim, wx, wy, wz,
                              cameraX, cameraY, cameraZ, partial);
            }
        }
    }
    if (verts.empty()) return;

    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LEQUAL);
    glEnable(GL_CULL_FACE);
    glCullFace(GL_BACK);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    program_->use();
    program_->setUniformMatrix4("viewProjection", viewProjection.data());
    program_->setUniform("itemTexture", 0);
    glActiveTexture(GL_TEXTURE0);
    try {
        textures_->loadTexture(
            "minecraft/textures/entity/enchanting_table_book.png");
        textures_->bindTexture(
            "minecraft/textures/entity/enchanting_table_book.png");
    } catch (...) {
        glDisable(GL_CULL_FACE);
        return;
    }
    glBindVertexArray(vertexArray_);
    glBindBuffer(GL_ARRAY_BUFFER, vertexBuffer_);
    glBufferData(GL_ARRAY_BUFFER,
                 static_cast<GLsizeiptr>(verts.size() * sizeof(float)),
                 verts.data(), GL_DYNAMIC_DRAW);
    glDrawArrays(GL_TRIANGLES, 0,
                 static_cast<GLsizei>(verts.size() / 5));
    glBindVertexArray(0);
    glDisable(GL_CULL_FACE);
}

void EnchantBookRenderer::shutdown() {
    if (vertexArray_) {
        glDeleteVertexArrays(1, &vertexArray_);
        glDeleteBuffers(1, &vertexBuffer_);
        vertexArray_ = 0;
        vertexBuffer_ = 0;
    }
    textures_.reset();
    program_.reset();
    anims_.clear();
    initialized_ = false;
}

} // namespace Render
