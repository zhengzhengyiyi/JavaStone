#include "render/BlockRenderer.h"

#include "block/Blocks.h"
#include "render/ShaderProgram.h"
#include "render/TextureManager.h"

#if defined(__APPLE__)
#define GL_SILENCE_DEPRECATION
#include <OpenGL/gl3.h>
#else
#include <GL/glew.h>
#endif

#include <array>
#include <cmath>
#include <cstdint>
#include <map>
#include <string>
#include <utility>

namespace Render {
namespace {

constexpr const char* BLOCK_VERTEX_SHADER = R"glsl(#version 330 core
layout (location = 0) in vec3 position;
layout (location = 1) in vec2 textureCoordinate;
layout (location = 2) in vec3 blockTint;
uniform mat4 viewProjection;
out vec2 uv;
out vec3 tint;
void main() {
    gl_Position = viewProjection * vec4(position, 1.0);
    uv = textureCoordinate;
    tint = blockTint;
}
)glsl";

constexpr const char* BLOCK_FRAGMENT_SHADER = R"glsl(#version 330 core
in vec2 uv;
in vec3 tint;
uniform sampler2D blockTexture;
out vec4 fragmentColor;
void main() {
    vec4 texel = texture(blockTexture, uv);
    fragmentColor = vec4(texel.rgb * tint, texel.a);
}
)glsl";

constexpr const char* SKY_VERTEX_SHADER = R"glsl(#version 330 core
out vec2 screenUv;
void main() {
    vec2 position = gl_VertexID == 0 ? vec2(-1.0, -1.0) :
                    gl_VertexID == 1 ? vec2( 3.0, -1.0) : vec2(-1.0, 3.0);
    screenUv = position * 0.5 + 0.5;
    gl_Position = vec4(position, 1.0, 1.0);
}
)glsl";

constexpr const char* SKY_FRAGMENT_SHADER = R"glsl(#version 330 core
in vec2 screenUv;
uniform float cameraPitch;
out vec4 fragmentColor;
void main() {
    float elevation = (screenUv.y - 0.5) * 1.32 - cameraPitch;
    float horizon = smoothstep(-0.045, 0.055, elevation);
    vec3 zenith = vec3(0.16, 0.43, 0.72);
    vec3 upperSky = vec3(0.31, 0.63, 0.88);
    vec3 horizonColor = vec3(0.72, 0.84, 0.91);
    vec3 groundHaze = vec3(0.40, 0.54, 0.62);
    float heightBlend = smoothstep(0.0, 0.8, elevation);
    vec3 skyColor = mix(upperSky, zenith, heightBlend);
    skyColor = mix(groundHaze, skyColor, horizon);
    float horizonGlow = exp(-abs(elevation) * 18.0);
    skyColor = mix(skyColor, horizonColor, horizonGlow * 0.42);
    fragmentColor = vec4(skyColor, 1.0);
}
)glsl";

using Vec3 = std::array<float, 3>;
using Matrix4 = std::array<float, 16>;

Vec3 subtract(const Vec3& first, const Vec3& second) {
    return {first[0] - second[0], first[1] - second[1], first[2] - second[2]};
}

float dot(const Vec3& first, const Vec3& second) {
    return first[0] * second[0] + first[1] * second[1] + first[2] * second[2];
}

Vec3 cross(const Vec3& first, const Vec3& second) {
    return {first[1] * second[2] - first[2] * second[1],
            first[2] * second[0] - first[0] * second[2],
            first[0] * second[1] - first[1] * second[0]};
}

Vec3 normalize(const Vec3& value) {
    const float magnitude = std::sqrt(dot(value, value));
    if (magnitude == 0.0f) return {0.0f, 0.0f, 0.0f};
    return {value[0] / magnitude, value[1] / magnitude, value[2] / magnitude};
}

Matrix4 multiply(const Matrix4& first, const Matrix4& second) {
    Matrix4 result{};
    for (int column = 0; column < 4; ++column) {
        for (int row = 0; row < 4; ++row) {
            for (int index = 0; index < 4; ++index) {
                result[column * 4 + row] += first[index * 4 + row] * second[column * 4 + index];
            }
        }
    }
    return result;
}

Matrix4 makeViewProjection(float aspect, const Vec3& eye, float yawDegrees, float pitchDegrees) {
    constexpr float pi = 3.14159265358979323846f;
    const float yaw = yawDegrees * pi / 180.0f;
    const float pitch = pitchDegrees * pi / 180.0f;
    const float horizontalScale = std::cos(pitch);
    const Vec3 forward = normalize({-std::sin(yaw) * horizontalScale,
                                    -std::sin(pitch),
                                    std::cos(yaw) * horizontalScale});
    const Vec3 side = normalize(cross(forward, {0.0f, 1.0f, 0.0f}));
    const Vec3 up = cross(side, forward);
    const Matrix4 view = {
        side[0], up[0], -forward[0], 0.0f,
        side[1], up[1], -forward[1], 0.0f,
        side[2], up[2], -forward[2], 0.0f,
        -dot(side, eye), -dot(up, eye), dot(forward, eye), 1.0f
    };
    constexpr float nearPlane = 0.1f;
    constexpr float farPlane = 300.0f;
    const float focalLength = 1.0f / std::tan(70.0f * pi / 360.0f);
    const Matrix4 projection = {
        focalLength / aspect, 0.0f, 0.0f, 0.0f,
        0.0f, focalLength, 0.0f, 0.0f,
        0.0f, 0.0f, (farPlane + nearPlane) / (nearPlane - farPlane), -1.0f,
        0.0f, 0.0f, (2.0f * farPlane * nearPlane) / (nearPlane - farPlane), 0.0f
    };
    return multiply(projection, view);
}

constexpr std::uint16_t GRASS_TOP_MATERIAL = 0xfff0;
constexpr std::uint16_t GRASS_SIDE_MATERIAL = 0xfff1;

std::uint16_t materialFor(std::uint16_t block, int face) {
    switch (block) {
    case static_cast<std::uint16_t>(block::BlockId::GRASS_BLOCK):
        return face == 0 ? GRASS_TOP_MATERIAL : face == 1 ? static_cast<std::uint16_t>(block::BlockId::DIRT)
                                                         : GRASS_SIDE_MATERIAL;
    default:
        return block;
    }
}

std::string textureForMaterial(std::uint16_t material) {
    if (material == GRASS_TOP_MATERIAL) return "minecraft/textures/block/grass_block_top.png";
    if (material == GRASS_SIDE_MATERIAL) return "minecraft/textures/block/grass_block_side.png";
    if (material == static_cast<std::uint16_t>(block::BlockId::WATER)) {
        return "minecraft/textures/block/water_still.png";
    }
    if (material == static_cast<std::uint16_t>(block::BlockId::SNOW_BLOCK)) {
        return "minecraft/textures/block/snow.png";
    }
    if (material == static_cast<std::uint16_t>(block::BlockId::MYCELIUM)) {
        return "minecraft/textures/block/mycelium_top.png";
    }
    const std::string resourceName = block::Blocks::get(static_cast<block::BlockId>(material)).name;
    const std::size_t separator = resourceName.find(':');
    const std::string name = separator == std::string::npos ? resourceName : resourceName.substr(separator + 1);
    return "minecraft/textures/block/" + name + ".png";
}

void appendVertex(std::vector<float>& vertices, const Vec3& position, float u, float v, const Vec3& tint) {
    vertices.insert(vertices.end(), {position[0], position[1], position[2], u, v, tint[0], tint[1], tint[2]});
}

void appendQuad(std::vector<float>& vertices, const std::array<Vec3, 4>& corners, const Vec3& tint) {
    appendVertex(vertices, corners[0], 0.0f, 0.0f, tint);
    appendVertex(vertices, corners[1], 1.0f, 0.0f, tint);
    appendVertex(vertices, corners[2], 1.0f, 1.0f, tint);
    appendVertex(vertices, corners[0], 0.0f, 0.0f, tint);
    appendVertex(vertices, corners[2], 1.0f, 1.0f, tint);
    appendVertex(vertices, corners[3], 0.0f, 1.0f, tint);
}

}

BlockRenderer::BlockRenderer() = default;
BlockRenderer::~BlockRenderer() { shutdown(); }

void BlockRenderer::initialize(const std::filesystem::path& assetRoot) {
    if (initialized_) return;
    assetRoot_ = assetRoot;
    textures_ = std::make_unique<TextureManager>(assetRoot);
    program_ = std::make_unique<ShaderProgram>(BLOCK_VERTEX_SHADER, BLOCK_FRAGMENT_SHADER);
    skyProgram_ = std::make_unique<ShaderProgram>(SKY_VERTEX_SHADER, SKY_FRAGMENT_SHADER);
    glGenVertexArrays(1, &vertexArray_);
    glGenBuffers(1, &vertexBuffer_);
    glBindVertexArray(vertexArray_);
    glBindBuffer(GL_ARRAY_BUFFER, vertexBuffer_);
    constexpr GLsizei stride = static_cast<GLsizei>(8 * sizeof(float));
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, stride, nullptr);
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, stride,
                          reinterpret_cast<const void*>(3 * sizeof(float)));
    glEnableVertexAttribArray(2);
    glVertexAttribPointer(2, 3, GL_FLOAT, GL_FALSE, stride,
                          reinterpret_cast<const void*>(5 * sizeof(float)));
    glBindVertexArray(0);
    for (const std::string& path : {
             "minecraft/textures/block/stone.png",
             "minecraft/textures/block/dirt.png",
             "minecraft/textures/block/grass_block_top.png",
             "minecraft/textures/block/grass_block_side.png",
             "minecraft/textures/block/bedrock.png",
             "minecraft/textures/block/water_still.png",
             "minecraft/textures/block/gravel.png",
             "minecraft/textures/block/sand.png",
             "minecraft/textures/block/clay.png"}) {
        textures_->loadTexture(path);
    }
    initialized_ = true;
}

BlockRenderer::MeshData BlockRenderer::buildMesh(std::shared_ptr<const network::WorldSnapshot> worldSnapshot) {
    const network::WorldSnapshot& world = *worldSnapshot;
    MeshData mesh;
    std::map<std::uint16_t, std::vector<float>> materialVertices;
    const float centerX = static_cast<float>(world.originX) + world.width * 0.5f;
    const float centerZ = static_cast<float>(world.originZ) + world.depth * 0.5f;
    auto pos = [&](int x, int y, int z) -> Vec3 {
        return {static_cast<float>(world.originX + x) - centerX,
                static_cast<float>(world.minY + y),
                static_cast<float>(world.originZ + z) - centerZ};
    };

    for (int y = 0; y < world.height; ++y) {
        for (int z = 0; z < world.depth; ++z) {
            for (int x = 0; x < world.width; ++x) {
                const std::uint16_t block = world.getBlock(x, world.minY + y, z);
                if (block == 0) continue;
                if (block != static_cast<std::uint16_t>(block::BlockId::WATER) &&
                    !block::Blocks::get(static_cast<block::BlockId>(block)).solid) continue;
                const std::array<std::uint16_t, 6> neighbors = {
                    world.getBlock(x, world.minY + y + 1, z), world.getBlock(x, world.minY + y - 1, z),
                    world.getBlock(x - 1, world.minY + y, z), world.getBlock(x + 1, world.minY + y, z),
                    world.getBlock(x, world.minY + y, z - 1), world.getBlock(x, world.minY + y, z + 1)
                };
                const std::array<std::array<Vec3, 4>, 6> faces = {{
                    {{pos(x,y+1,z), pos(x,y+1,z+1), pos(x+1,y+1,z+1), pos(x+1,y+1,z)}},
                    {{pos(x,y,z+1), pos(x,y,z), pos(x+1,y,z), pos(x+1,y,z+1)}},
                    {{pos(x,y,z), pos(x,y,z+1), pos(x,y+1,z+1), pos(x,y+1,z)}},
                    {{pos(x+1,y,z+1), pos(x+1,y,z), pos(x+1,y+1,z), pos(x+1,y+1,z+1)}},
                    {{pos(x+1,y,z), pos(x,y,z), pos(x,y+1,z), pos(x+1,y+1,z)}},
                    {{pos(x,y,z+1), pos(x+1,y,z+1), pos(x+1,y+1,z+1), pos(x,y+1,z+1)}}
                }};
                const std::array<Vec3, 6> shade = {{{1.0f,1.0f,1.0f}, {0.55f,0.55f,0.55f},
                                                     {0.78f,0.78f,0.78f}, {0.72f,0.72f,0.72f},
                                                     {0.86f,0.86f,0.86f}, {0.82f,0.82f,0.82f}}};
                for (int face = 0; face < 6; ++face) {
                    if (neighbors[face] != 0) continue;
                    Vec3 tint = shade[face];
                    if (block == 4 && face == 0) tint = {0.60f, 0.82f, 0.48f};
                    if (block == 5) tint = {0.66f, 0.82f, 1.0f};
                    appendQuad(materialVertices[materialFor(block, face)], faces[face], tint);
                }
            }
        }
    }

    std::vector<float> combined;
    std::size_t totalFloats = 0;
    for (const auto& entry : materialVertices) totalFloats += entry.second.size();
    mesh.vertices.reserve(totalFloats);
    int firstVertex = 0;
    for (const auto& [material, vertices] : materialVertices) {
        mesh.batches.push_back({material, firstVertex, static_cast<int>(vertices.size() / 8)});
        firstVertex += mesh.batches.back().vertexCount;
        mesh.vertices.insert(mesh.vertices.end(), vertices.begin(), vertices.end());
    }

    mesh.originX = world.originX;
    mesh.originZ = world.originZ;
    mesh.minY = world.minY;
    mesh.width = world.width;
    mesh.depth = world.depth;
    mesh.height = world.height;
    mesh.revision = world.revision;
    return mesh;
}

void BlockRenderer::uploadMesh(MeshData mesh) {
    glBindBuffer(GL_ARRAY_BUFFER, vertexBuffer_);
    glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(mesh.vertices.size() * sizeof(float)),
                 mesh.vertices.data(), GL_STATIC_DRAW);
    batches_ = std::move(mesh.batches);
    uploadedOriginX_ = mesh.originX;
    uploadedOriginZ_ = mesh.originZ;
    uploadedMinY_ = mesh.minY;
    uploadedWidth_ = mesh.width;
    uploadedDepth_ = mesh.depth;
    uploadedHeight_ = mesh.height;
    uploadedRevision_ = mesh.revision;
    hasMesh_ = true;
}

void BlockRenderer::requestMesh(std::shared_ptr<const network::WorldSnapshot> world) {
    const network::WorldSnapshot& snapshot = *world;
    requestedOriginX_ = snapshot.originX;
    requestedOriginZ_ = snapshot.originZ;
    requestedMinY_ = snapshot.minY;
    requestedWidth_ = snapshot.width;
    requestedDepth_ = snapshot.depth;
    requestedHeight_ = snapshot.height;
    requestedRevision_ = snapshot.revision;
    pendingMesh_ = std::async(std::launch::async, &BlockRenderer::buildMesh, std::move(world));
}

void BlockRenderer::applyCompletedMesh() {
    if (!pendingMesh_.valid() ||
        pendingMesh_.wait_for(std::chrono::seconds(0)) != std::future_status::ready) return;
    uploadMesh(pendingMesh_.get());
}

void BlockRenderer::render(std::shared_ptr<const network::WorldSnapshot> worldSnapshot, int width, int height,
                           double playerX, double playerY, double playerZ, float yaw, float pitch) {
    if (!initialized_ || !worldSnapshot || !worldSnapshot->isValid() || width <= 0 || height <= 0) return;
    const network::WorldSnapshot& world = *worldSnapshot;
    applyCompletedMesh();
    const bool changed = requestedOriginX_ != world.originX || requestedOriginZ_ != world.originZ ||
                         requestedMinY_ != world.minY || requestedWidth_ != world.width ||
                         requestedDepth_ != world.depth || requestedHeight_ != world.height ||
                         requestedRevision_ != world.revision;
    // Always re-request when the snapshot changes, even if a build is already
    // in flight.  Dropping the stale future is safe — the thread keeps running
    // but its result is discarded and we start fresh with the current snapshot.
    if (changed) requestMesh(std::move(worldSnapshot));

    glViewport(0, 0, width, height);
    glDisable(GL_DEPTH_TEST);
    skyProgram_->use();
    constexpr float pi = 3.14159265358979323846f;
    skyProgram_->setUniform("cameraPitch", pitch * pi / 180.0f);
    glBindVertexArray(vertexArray_);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    glBindVertexArray(0);
    ShaderProgram::stopUsing();

    if (!hasMesh_) return;

    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LEQUAL);
    program_->use();
    const float cameraX = static_cast<float>(playerX - uploadedOriginX_) - uploadedWidth_ * 0.5f;
    const float cameraZ = static_cast<float>(playerZ - uploadedOriginZ_) - uploadedDepth_ * 0.5f;
    const Vec3 eye = {cameraX, static_cast<float>(playerY + 1.62), cameraZ};
    const Matrix4 viewProjection = makeViewProjection(static_cast<float>(width) / height, eye, yaw, pitch);
    program_->setUniformMatrix4("viewProjection", viewProjection.data());
    program_->setUniform("blockTexture", 0);
    glBindVertexArray(vertexArray_);
    glActiveTexture(GL_TEXTURE0);
    for (const MeshData::Batch& batch : batches_) {
        if (batch.vertexCount == 0) continue;
        const bool isWater = batch.material == static_cast<std::uint16_t>(block::BlockId::WATER);
        std::string texturePath = textureForMaterial(batch.material);
        if (!std::filesystem::exists(assetRoot_ / texturePath)) {
            texturePath = "minecraft/textures/block/stone.png";
        } else if (!textures_->getTexture(texturePath)) {
            textures_->loadTexture(texturePath);
        }
        if (isWater) {
            glEnable(GL_BLEND);
            glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        }
        textures_->bindTexture(texturePath);
        glDrawArrays(GL_TRIANGLES, batch.firstVertex, batch.vertexCount);
        if (isWater) {
            glDisable(GL_BLEND);
        }
    }
    glBindVertexArray(0);
    ShaderProgram::stopUsing();
    glDisable(GL_DEPTH_TEST);
}

bool BlockRenderer::isMeshPending() const {
    return pendingMesh_.valid() &&
           pendingMesh_.wait_for(std::chrono::seconds(0)) != std::future_status::ready;
}

void BlockRenderer::shutdown() {    if (vertexBuffer_ != 0) glDeleteBuffers(1, &vertexBuffer_);
    if (vertexArray_ != 0) glDeleteVertexArrays(1, &vertexArray_);
    vertexBuffer_ = 0;
    vertexArray_ = 0;
    textures_.reset();
    program_.reset();
    skyProgram_.reset();
    batches_.clear();
    requestedOriginX_ = 0;
    requestedOriginZ_ = 0;
    requestedMinY_ = 0;
    requestedWidth_ = 0;
    requestedDepth_ = 0;
    requestedHeight_ = 0;
    requestedRevision_ = 0;
    uploadedOriginX_ = 0;
    uploadedOriginZ_ = 0;
    uploadedMinY_ = 0;
    uploadedWidth_ = 0;
    uploadedDepth_ = 0;
    uploadedHeight_ = 0;
    uploadedRevision_ = 0;
    hasMesh_ = false;
    initialized_ = false;
}

}