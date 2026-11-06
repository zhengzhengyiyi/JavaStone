#include "render/PassiveAnimalRenderer.h"

#include "entity/PassiveAnimalEntity.h"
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
#include <string>
#include <vector>

namespace Render {
namespace {

// Vertex layout: position(3) + uv(2) + legPhase(1) + legPivot(3) = 9 floats.
// legPhase < 0 marks rigid geometry (body/head); otherwise it is the limb's
// phase offset and legPivot is the hip point the leg swings around.
void appendQuad(std::vector<float>& vertices,
                const std::array<std::array<float, 3>, 4>& points,
                float u0, float v0, float u1, float v1,
                float legPhase = -1.0f, float pivotX = 0.0f,
                float pivotY = 0.0f, float pivotZ = 0.0f) {
    constexpr int indices[] = {0, 1, 2, 0, 2, 3};
    constexpr float textureScaleX = 1.0f / 64.0f;
    constexpr float textureScaleY = 1.0f / 32.0f;
    const float left = u0 * textureScaleX;
    const float right = u1 * textureScaleX;
    const float top = 1.0f - v0 * textureScaleY;
    const float bottom = 1.0f - v1 * textureScaleY;
    for (int index : indices) {
        const auto& point = points[index];
        const bool rightVertex = index == 1 || index == 2;
        const bool topVertex = index == 2 || index == 3;
        vertices.push_back(point[0]);
        vertices.push_back(point[1]);
        vertices.push_back(point[2]);
        vertices.push_back(rightVertex ? right : left);
        vertices.push_back(topVertex ? top : bottom);
        vertices.push_back(legPhase);
        vertices.push_back(pivotX);
        vertices.push_back(pivotY);
        vertices.push_back(pivotZ);
    }
}

void appendBox(std::vector<float>& vertices, double x0, double y0, double z0,
               double x1, double y1, double z1, int u, int v,
               int width, int height, int depth,
               float legPhase = -1.0f, float pivotX = 0.0f,
               float pivotY = 0.0f, float pivotZ = 0.0f) {
    const float minX = static_cast<float>(x0), minY = static_cast<float>(y0), minZ = static_cast<float>(z0);
    const float maxX = static_cast<float>(x1), maxY = static_cast<float>(y1), maxZ = static_cast<float>(z1);
    const int faceTop = v + depth;
    const int faceBottom = faceTop + height;
    appendQuad(vertices, {{{minX,minY,maxZ},{maxX,minY,maxZ},{maxX,maxY,maxZ},{minX,maxY,maxZ}}},
               u + depth, faceTop, u + depth + width, faceBottom,
               legPhase, pivotX, pivotY, pivotZ);
    appendQuad(vertices, {{{maxX,minY,minZ},{minX,minY,minZ},{minX,maxY,minZ},{maxX,maxY,minZ}}},
               u + depth + width + depth, faceTop, u + depth + width + depth + width, faceBottom,
               legPhase, pivotX, pivotY, pivotZ);
    appendQuad(vertices, {{{maxX,minY,maxZ},{maxX,minY,minZ},{maxX,maxY,minZ},{maxX,maxY,maxZ}}},
               u, faceTop, u + depth, faceBottom,
               legPhase, pivotX, pivotY, pivotZ);
    appendQuad(vertices, {{{minX,minY,minZ},{minX,minY,maxZ},{minX,maxY,maxZ},{minX,maxY,minZ}}},
               u + depth + width, faceTop, u + depth + width + depth, faceBottom,
               legPhase, pivotX, pivotY, pivotZ);
    appendQuad(vertices, {{{minX,maxY,maxZ},{maxX,maxY,maxZ},{maxX,maxY,minZ},{minX,maxY,minZ}}},
               u + depth, v, u + depth + width, v + depth,
               legPhase, pivotX, pivotY, pivotZ);
    appendQuad(vertices, {{{minX,minY,minZ},{maxX,minY,minZ},{maxX,minY,maxZ},{minX,minY,maxZ}}},
               u + depth + width, v, u + depth + width + width, v + depth,
               legPhase, pivotX, pivotY, pivotZ);
}

void appendAnimal(std::array<std::vector<float>, 4>& batches, entity::PassiveAnimalKind kind) {
    using Kind = entity::PassiveAnimalKind;
    constexpr double x = 0.0, y = 0.0, z = 0.0;
    const auto add = [&](std::size_t texture, double minX, double minY, double minZ,
                         double maxX, double maxY, double maxZ, int u, int v,
                         int width, int height, int depth,
                         float legPhase = -1.0f, float pivotX = 0.0f,
                         float pivotY = 0.0f, float pivotZ = 0.0f) {
        appendBox(batches[texture], minX, minY, minZ, maxX, maxY, maxZ,
                  u, v, width, height, depth, legPhase, pivotX, pivotY, pivotZ);
    };
    // Diagonal leg pairs swing together (trot gait): front-left with
    // back-right, front-right with back-left.
    const auto legPhaseFor = [](double lx, double lz) {
        return ((lx > 0.0) == (lz > 0.0)) ? 0.0f : static_cast<float>(M_PI);
    };
    double bodyWidth = 0.0, bodyHeight = 0.0, bodyLength = 0.0, legHeight = 0.0;
    const std::size_t baseTexture = kind == Kind::COW ? 0 : kind == Kind::SHEEP ? 1 : 3;
    if (kind == Kind::COW) {
        bodyWidth = 0.75; bodyHeight = 0.625; bodyLength = 1.125; legHeight = 0.48;
        add(baseTexture, x - bodyWidth/2, y + legHeight, z - bodyLength/2,
            x + bodyWidth/2, y + legHeight + bodyHeight, z + bodyLength/2, 18, 4, 12, 18, 10);
        add(baseTexture, x - .25, y + .86, z + .34, x + .25, y + 1.36, z + .72, 0, 0, 8, 8, 6);
        add(baseTexture, x - .32, y + 1.20, z + .43, x - .26, y + 1.39, z + .49, 22, 0, 1, 3, 1);
        add(baseTexture, x + .26, y + 1.20, z + .43, x + .32, y + 1.39, z + .49, 22, 0, 1, 3, 1);
        add(baseTexture, x - .125, y + .40, z - .02, x + .125, y + .78, z + .045, 52, 0, 4, 6, 1);
        for (double lx : {-.25, .25}) for (double lz : {-.38, .38})
            add(baseTexture, x + lx - .125, y, z + lz - .125, x + lx + .125, y + legHeight, z + lz + .125,
                0, 16, 4, 12, 4, legPhaseFor(lx, lz), x + lx, y + legHeight, z + lz);
    } else if (kind == Kind::SHEEP) {
        bodyWidth = .50; bodyHeight = .375; bodyLength = 1.0; legHeight = .75;
        add(baseTexture, x - bodyWidth/2, y + .56, z - bodyLength/2,
            x + bodyWidth/2, y + .56 + bodyHeight, z + bodyLength/2, 28, 8, 8, 16, 6);
        add(2, x - .36, y + .45, z - .61,
            x + .36, y + 1.045, z + .61, 28, 8, 8, 16, 6);
        add(baseTexture, x - .1875, y + .84, z + .34, x + .1875, y + 1.215, z + .84, 0, 0, 6, 6, 8);
        add(2, x - .225, y + .81, z + .32,
            x + .225, y + 1.26, z + .80, 0, 0, 6, 6, 6);
        for (double lx : {-.1875, .1875}) for (double lz : {-.375, .375})
            add(baseTexture, x + lx - .125, y, z + lz - .125, x + lx + .125, y + legHeight, z + lz + .125,
                0, 16, 4, 12, 4, legPhaseFor(lx, lz), x + lx, y + legHeight, z + lz);
        for (double lx : {-.1875, .1875}) for (double lz : {-.375, .375})
            add(2, x + lx - .156, y + .375, z + lz - .156,
                x + lx + .156, y + .75, z + lz + .156, 0, 16, 4, 6, 4,
                legPhaseFor(lx, lz), x + lx, y + legHeight, z + lz);
    } else {
        bodyWidth = .625; bodyHeight = .5; bodyLength = 1.0; legHeight = .375;
        add(baseTexture, x - bodyWidth/2, y + legHeight, z - bodyLength/2,
            x + bodyWidth/2, y + legHeight + bodyHeight, z + bodyLength/2, 28, 8, 10, 16, 8);
        add(baseTexture, x - .25, y + .65, z + .35, x + .25, y + 1.15, z + .85, 0, 0, 8, 8, 8);
        add(baseTexture, x - .125, y + .72, z + .84, x + .125, y + .91, z + .91,
            16, 16, 4, 3, 1);
        for (double lx : {-.1875, .1875}) for (double lz : {-.375, .375})
            add(baseTexture, x + lx - .125, y, z + lz - .125, x + lx + .125, y + legHeight, z + lz + .125,
                0, 16, 4, 6, 4, legPhaseFor(lx, lz), x + lx, y + legHeight, z + lz);
    }
}

} // namespace

PassiveAnimalRenderer::PassiveAnimalRenderer() = default;

PassiveAnimalRenderer::~PassiveAnimalRenderer() {
    shutdown();
}

void PassiveAnimalRenderer::initialize(const std::filesystem::path& assetRoot) {
    if (program_) return;
    constexpr const char* vertexShader = R"glsl(#version 330 core
layout (location = 0) in vec3 position;
layout (location = 1) in vec2 textureCoordinate;
layout (location = 5) in float legPhase;
layout (location = 6) in vec3 legPivot;
layout (location = 2) in vec3 instancePosition;
layout (location = 3) in float instanceHurt;
layout (location = 4) in float instanceYaw;
layout (location = 7) in float instanceWalkPhase;
layout (location = 8) in float instanceWalkSwing;
uniform mat4 viewProjection;
out vec2 uv;
out float hurtFlash;
void main() {
    vec3 p = position;
    if (legPhase >= 0.0) {
        float swing = sin(instanceWalkPhase + legPhase) * 0.7 * instanceWalkSwing;
        vec3 rel = p - legPivot;
        float c = cos(swing);
        float s = sin(swing);
        p = legPivot + vec3(rel.x, rel.y * c - rel.z * s, rel.y * s + rel.z * c);
    }
    float cy = cos(instanceYaw);
    float sy = sin(instanceYaw);
    vec3 rotated = vec3(p.x * cy - p.z * sy,
                        p.y,
                        p.x * sy + p.z * cy);
    gl_Position = viewProjection * vec4(rotated + instancePosition, 1.0);
    uv = textureCoordinate;
    hurtFlash = instanceHurt;
}
)glsl";
    constexpr const char* fragmentShader = R"glsl(#version 330 core
in vec2 uv;
in float hurtFlash;
uniform sampler2D animalTexture;
out vec4 fragmentColor;
void main() {
    vec4 texel = texture(animalTexture, uv);
    if (texel.a < 0.1) discard;
    texel.rgb = mix(texel.rgb, vec3(1.0, 0.0, 0.0), 0.3 * hurtFlash);
    fragmentColor = texel;
}
)glsl";
    program_ = std::make_unique<ShaderProgram>(vertexShader, fragmentShader);
    textures_ = std::make_unique<TextureManager>(assetRoot);
    for (const std::string& texture : {"minecraft/textures/entity/cow/cow.png",
                                       "minecraft/textures/entity/sheep/sheep.png",
                                       "minecraft/textures/entity/sheep/sheep_fur.png",
                                       "minecraft/textures/entity/pig/pig.png"}) {
        textures_->loadTexture(texture);
    }
    appendAnimal(modelBatches_, entity::PassiveAnimalKind::COW);
    appendAnimal(modelBatches_, entity::PassiveAnimalKind::SHEEP);
    appendAnimal(modelBatches_, entity::PassiveAnimalKind::PIG);
    for (std::size_t index = 0; index < modelBatches_.size(); ++index) {
        instanceBatches_[index].reserve(1024);
    }
    glGenVertexArrays(1, &vertexArray_);
    glGenBuffers(static_cast<GLsizei>(vertexBuffers_.size()), vertexBuffers_.data());
    glGenBuffers(1, &instanceBuffer_);
    glBindVertexArray(vertexArray_);
    constexpr GLsizei vertexStride = 9 * sizeof(float);
    for (std::size_t index = 0; index < vertexBuffers_.size(); ++index) {
        glBindBuffer(GL_ARRAY_BUFFER, vertexBuffers_[index]);
        glBufferData(GL_ARRAY_BUFFER,
            static_cast<GLsizeiptr>(modelBatches_[index].size() * sizeof(float)),
            modelBatches_[index].data(), GL_STATIC_DRAW);
        glEnableVertexAttribArray(0);
        glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, vertexStride, nullptr);
        glEnableVertexAttribArray(1);
        glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, vertexStride,
                              reinterpret_cast<const void*>(3 * sizeof(float)));
        glEnableVertexAttribArray(5);
        glVertexAttribPointer(5, 1, GL_FLOAT, GL_FALSE, vertexStride,
                              reinterpret_cast<const void*>(5 * sizeof(float)));
        glEnableVertexAttribArray(6);
        glVertexAttribPointer(6, 3, GL_FLOAT, GL_FALSE, vertexStride,
                              reinterpret_cast<const void*>(6 * sizeof(float)));
    }
    glBindBuffer(GL_ARRAY_BUFFER, instanceBuffer_);
    constexpr GLsizei instanceStride = 7 * sizeof(float);
    glEnableVertexAttribArray(2);
    glVertexAttribPointer(2, 3, GL_FLOAT, GL_FALSE, instanceStride, nullptr);
    glVertexAttribDivisor(2, 1);
    glEnableVertexAttribArray(3);
    glVertexAttribPointer(3, 1, GL_FLOAT, GL_FALSE, instanceStride,
                          reinterpret_cast<const void*>(3 * sizeof(float)));
    glVertexAttribDivisor(3, 1);
    glEnableVertexAttribArray(4);
    glVertexAttribPointer(4, 1, GL_FLOAT, GL_FALSE, instanceStride,
                          reinterpret_cast<const void*>(4 * sizeof(float)));
    glVertexAttribDivisor(4, 1);
    glEnableVertexAttribArray(7);
    glVertexAttribPointer(7, 1, GL_FLOAT, GL_FALSE, instanceStride,
                          reinterpret_cast<const void*>(5 * sizeof(float)));
    glVertexAttribDivisor(7, 1);
    glEnableVertexAttribArray(8);
    glVertexAttribPointer(8, 1, GL_FLOAT, GL_FALSE, instanceStride,
                          reinterpret_cast<const void*>(6 * sizeof(float)));
    glVertexAttribDivisor(8, 1);
    glBindVertexArray(0);
}

void PassiveAnimalRenderer::render(const std::array<float, 16>& viewProjection,
                                   double cameraX, double cameraY, double cameraZ,
                                   const std::vector<std::shared_ptr<entity::PassiveAnimalEntity>>& animals) {
    if (!program_ || !textures_ || animals.empty()) return;
    for (auto& batch : instanceBatches_) batch.clear();
    constexpr double maxRenderDistanceSquared = 96.0 * 96.0;
    for (const auto& animal : animals) {
        if (!animal || animal->isDead()) continue;
        const double centerX = animal->getX();
        const double centerY = animal->getY() + 0.7;
        const double centerZ = animal->getZ();
        const double dx = centerX - cameraX;
        const double dy = centerY - cameraY;
        const double dz = centerZ - cameraZ;
        if (dx * dx + dy * dy + dz * dz > maxRenderDistanceSquared) continue;

        const auto& matrix = viewProjection;
        const float clipX = matrix[0] * static_cast<float>(centerX) + matrix[4] * static_cast<float>(centerY) +
                            matrix[8] * static_cast<float>(centerZ) + matrix[12];
        const float clipY = matrix[1] * static_cast<float>(centerX) + matrix[5] * static_cast<float>(centerY) +
                            matrix[9] * static_cast<float>(centerZ) + matrix[13];
        const float clipZ = matrix[2] * static_cast<float>(centerX) + matrix[6] * static_cast<float>(centerY) +
                            matrix[10] * static_cast<float>(centerZ) + matrix[14];
        const float clipW = matrix[3] * static_cast<float>(centerX) + matrix[7] * static_cast<float>(centerY) +
                            matrix[11] * static_cast<float>(centerZ) + matrix[15];
        if (clipW <= 0.0f) continue;
        const float radius = 0.9f;
        const float marginX = radius * std::sqrt(matrix[0] * matrix[0] + matrix[4] * matrix[4] + matrix[8] * matrix[8]);
        const float marginY = radius * std::sqrt(matrix[1] * matrix[1] + matrix[5] * matrix[5] + matrix[9] * matrix[9]);
        const float marginZ = radius * std::sqrt(matrix[2] * matrix[2] + matrix[6] * matrix[6] + matrix[10] * matrix[10]);
        if (clipX < -clipW - marginX || clipX > clipW + marginX ||
            clipY < -clipW - marginY || clipY > clipW + marginY ||
            clipZ < -clipW - marginZ || clipZ > clipW + marginZ) continue;
        const std::size_t speciesIndex = animal->getKind() == entity::PassiveAnimalKind::COW ? 0 :
            animal->getKind() == entity::PassiveAnimalKind::SHEEP ? 1 : 3;
        const float hurtFlash = animal->isHurt() ? 1.0f : 0.0f;
        const float yawRadians = animal->getYaw() * static_cast<float>(M_PI / 180.0);
        const float walkPhase = animal->getWalkPhase();
        const float walkSwing = animal->getWalkSwing();
        auto& instances = instanceBatches_[speciesIndex];
        instances.push_back(static_cast<float>(centerX));
        instances.push_back(static_cast<float>(animal->getY()));
        instances.push_back(static_cast<float>(centerZ));
        instances.push_back(hurtFlash);
        instances.push_back(yawRadians);
        instances.push_back(walkPhase);
        instances.push_back(walkSwing);
        if (animal->getKind() == entity::PassiveAnimalKind::SHEEP) {
            auto& woolInstances = instanceBatches_[2];
            woolInstances.push_back(static_cast<float>(centerX));
            woolInstances.push_back(static_cast<float>(animal->getY()));
            woolInstances.push_back(static_cast<float>(centerZ));
            woolInstances.push_back(hurtFlash);
            woolInstances.push_back(yawRadians);
            woolInstances.push_back(walkPhase);
            woolInstances.push_back(walkSwing);
        }
    }
    bool hasVertices = false;
    for (const auto& batch : instanceBatches_) hasVertices = hasVertices || !batch.empty();
    if (!hasVertices) return;
    program_->use();
    program_->setUniformMatrix4("viewProjection", viewProjection.data());
    program_->setUniform("animalTexture", 0);
    glBindVertexArray(vertexArray_);
    glActiveTexture(GL_TEXTURE0);
    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LEQUAL);
    static constexpr std::array<const char*, 4> textureIds = {
        "minecraft/textures/entity/cow/cow.png",
        "minecraft/textures/entity/sheep/sheep.png",
        "minecraft/textures/entity/sheep/sheep_fur.png",
        "minecraft/textures/entity/pig/pig.png"
    };
    for (std::size_t index = 0; index < modelBatches_.size(); ++index) {
        const auto& instances = instanceBatches_[index];
        const auto& vertices = modelBatches_[index];
        if (instances.empty() || vertices.empty()) continue;
        textures_->bindTexture(textureIds[index]);
        glBindBuffer(GL_ARRAY_BUFFER, vertexBuffers_[index]);
        constexpr GLsizei vertexStride = 9 * sizeof(float);
        glEnableVertexAttribArray(0);
        glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, vertexStride, nullptr);
        glEnableVertexAttribArray(1);
        glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, vertexStride,
                              reinterpret_cast<const void*>(3 * sizeof(float)));
        glEnableVertexAttribArray(5);
        glVertexAttribPointer(5, 1, GL_FLOAT, GL_FALSE, vertexStride,
                              reinterpret_cast<const void*>(5 * sizeof(float)));
        glEnableVertexAttribArray(6);
        glVertexAttribPointer(6, 3, GL_FLOAT, GL_FALSE, vertexStride,
                              reinterpret_cast<const void*>(6 * sizeof(float)));
        glBindBuffer(GL_ARRAY_BUFFER, instanceBuffer_);
        glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(instances.size() * sizeof(float)),
                 instances.data(), GL_STREAM_DRAW);
        // Instance layout: position(3) + hurtFlash(1) + yaw(1) + walkPhase(1)
        // + walkSwing(1) = 7 floats.
        glEnableVertexAttribArray(2);
        glVertexAttribPointer(2, 3, GL_FLOAT, GL_FALSE, 7 * sizeof(float), nullptr);
        glVertexAttribDivisor(2, 1);
        glEnableVertexAttribArray(3);
        glVertexAttribPointer(3, 1, GL_FLOAT, GL_FALSE, 7 * sizeof(float),
                              reinterpret_cast<const void*>(3 * sizeof(float)));
        glVertexAttribDivisor(3, 1);
        glEnableVertexAttribArray(4);
        glVertexAttribPointer(4, 1, GL_FLOAT, GL_FALSE, 7 * sizeof(float),
                              reinterpret_cast<const void*>(4 * sizeof(float)));
        glVertexAttribDivisor(4, 1);
        glEnableVertexAttribArray(7);
        glVertexAttribPointer(7, 1, GL_FLOAT, GL_FALSE, 7 * sizeof(float),
                              reinterpret_cast<const void*>(5 * sizeof(float)));
        glVertexAttribDivisor(7, 1);
        glEnableVertexAttribArray(8);
        glVertexAttribPointer(8, 1, GL_FLOAT, GL_FALSE, 7 * sizeof(float),
                              reinterpret_cast<const void*>(6 * sizeof(float)));
        glVertexAttribDivisor(8, 1);
        glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        glDrawArraysInstanced(GL_TRIANGLES, 0, static_cast<GLsizei>(vertices.size() / 9),
                      static_cast<GLsizei>(instances.size() / 7));
        glDisable(GL_BLEND);
    }
    glBindVertexArray(0);
    ShaderProgram::stopUsing();
    glDisable(GL_DEPTH_TEST);
}

void PassiveAnimalRenderer::shutdown() {
    if (instanceBuffer_) glDeleteBuffers(1, &instanceBuffer_);
    if (vertexBuffers_[0] != 0) glDeleteBuffers(static_cast<GLsizei>(vertexBuffers_.size()), vertexBuffers_.data());
    if (vertexArray_) glDeleteVertexArrays(1, &vertexArray_);
    instanceBuffer_ = 0;
    vertexBuffers_.fill(0);
    vertexArray_ = 0;
    textures_.reset();
    program_.reset();
    for (auto& batch : modelBatches_) {
        batch.clear();
        batch.shrink_to_fit();
    }
    for (auto& batch : instanceBatches_) {
        batch.clear();
        batch.shrink_to_fit();
    }
}

} // namespace Render