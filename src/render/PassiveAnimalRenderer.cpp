#include "render/PassiveAnimalRenderer.h"

#include "entity/EntityType.h"
#include "entity/PassiveAnimalEntity.h"
#include "render/EntityModel.h"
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
// legPhase < 0 marks rigid geometry; otherwise it is the limb's phase
// offset and legPivot is the pivot the limb swings around.
void appendQuad(std::vector<float>& vertices,
                const std::array<std::array<float, 3>, 4>& points,
                float u0, float v0, float u1, float v1,
                float texScaleX, float texScaleY,
                float legPhase, float pivotX, float pivotY, float pivotZ) {
    constexpr int indices[] = {0, 1, 2, 0, 2, 3};
    const float left = u0 * texScaleX;
    const float right = u1 * texScaleX;
    const float top = 1.0f - v0 * texScaleY;
    const float bottom = 1.0f - v1 * texScaleY;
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

// Emits the six faces of one model box. UV args are pixel coords into the
// texture, same convention as the old procedural animal models.
void appendPart(std::vector<float>& vertices, const EntityModelPart& p,
                float texScaleX, float texScaleY) {
    const float minX = p.minX, minY = p.minY, minZ = p.minZ;
    const float maxX = p.maxX, maxY = p.maxY, maxZ = p.maxZ;
    const float u = static_cast<float>(p.u), v = static_cast<float>(p.v);
    const float w = static_cast<float>(p.w), h = static_cast<float>(p.h);
    const float d = static_cast<float>(p.d);
    const float faceTop = v + d;
    const float faceBottom = faceTop + h;
    const float lp = p.legPhase, px = p.pivotX, py = p.pivotY, pz = p.pivotZ;
    appendQuad(vertices, {{{minX,minY,maxZ},{maxX,minY,maxZ},{maxX,maxY,maxZ},{minX,maxY,maxZ}}},
               u + d, faceTop, u + d + w, faceBottom, texScaleX, texScaleY, lp, px, py, pz);
    appendQuad(vertices, {{{maxX,minY,minZ},{minX,minY,minZ},{minX,maxY,minZ},{maxX,maxY,minZ}}},
               u + d + w + d, faceTop, u + d + w + d + w, faceBottom, texScaleX, texScaleY, lp, px, py, pz);
    appendQuad(vertices, {{{maxX,minY,maxZ},{maxX,minY,minZ},{maxX,maxY,minZ},{maxX,maxY,maxZ}}},
               u, faceTop, u + d, faceBottom, texScaleX, texScaleY, lp, px, py, pz);
    appendQuad(vertices, {{{minX,minY,minZ},{minX,minY,maxZ},{minX,maxY,maxZ},{minX,maxY,minZ}}},
               u + d + w, faceTop, u + d + w + d, faceBottom, texScaleX, texScaleY, lp, px, py, pz);
    appendQuad(vertices, {{{minX,maxY,maxZ},{maxX,maxY,maxZ},{maxX,maxY,minZ},{minX,maxY,minZ}}},
               u + d, v, u + d + w, v + d, texScaleX, texScaleY, lp, px, py, pz);
    appendQuad(vertices, {{{minX,minY,minZ},{maxX,minY,minZ},{maxX,minY,maxZ},{minX,minY,maxZ}}},
               u + d + w, v, u + d + w + w, v + d, texScaleX, texScaleY, lp, px, py, pz);
}

void setVertexAttribs() {
    // Vertex layout: position(3) + uv(2) + legPhase(1) + legPivot(3) = 9 floats.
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
}

void setInstanceAttribs() {
    // Instance layout: position(3) + hurtFlash(1) + yaw(1) + walkPhase(1)
    // + walkSwing(1) = 7 floats.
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
}

} // namespace

PassiveAnimalRenderer::PassiveAnimalRenderer() = default;

PassiveAnimalRenderer::~PassiveAnimalRenderer() {
    shutdown();
}

void PassiveAnimalRenderer::initialize(const std::filesystem::path& assetRoot) {
    if (program_) return;
    EntityModels::initialize(assetRoot);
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
    glGenVertexArrays(1, &vertexArray_);
    glGenBuffers(1, &instanceBuffer_);
    glBindVertexArray(vertexArray_);
    glBindBuffer(GL_ARRAY_BUFFER, instanceBuffer_);
    setInstanceAttribs();
    glBindVertexArray(0);
}

PassiveAnimalRenderer::ModelBatch& PassiveAnimalRenderer::batchFor(const EntityModel& model) {
    auto [it, inserted] = batches_.try_emplace(&model);
    ModelBatch& batch = it->second;
    if (inserted) {
        batch.model = &model;
        batch.meshes.resize(model.textures.size());
        const float texScaleX = 1.0f / static_cast<float>(model.textureWidth);
        const float texScaleY = 1.0f / static_cast<float>(model.textureHeight);
        for (std::size_t t = 0; t < model.textures.size(); ++t) {
            TextureMesh& mesh = batch.meshes[t];
            mesh.texture = model.textures[t];
            if (t < model.partsByTexture.size()) {
                for (const auto& part : model.partsByTexture[t]) {
                    appendPart(mesh.vertices, part, texScaleX, texScaleY);
                }
            }
            if (mesh.vertices.empty()) continue;
            // bindTexture() throws for unloaded ids — load once here like
            // the other renderers do.
            if (!textures_->getTexture(mesh.texture)) {
                textures_->loadTexture(mesh.texture);
            }
            glGenBuffers(1, &mesh.vertexBuffer);
            glBindBuffer(GL_ARRAY_BUFFER, mesh.vertexBuffer);
            glBufferData(GL_ARRAY_BUFFER,
                static_cast<GLsizeiptr>(mesh.vertices.size() * sizeof(float)),
                mesh.vertices.data(), GL_STATIC_DRAW);
        }
        batch.instances.reserve(64);
    }
    return batch;
}

void PassiveAnimalRenderer::render(const std::array<float, 16>& viewProjection,
                                   double cameraX, double cameraY, double cameraZ,
                                   const std::vector<std::shared_ptr<entity::PassiveAnimalEntity>>& animals) {
    if (!program_ || !textures_ || animals.empty()) return;
    for (auto& [model, batch] : batches_) (void)model, batch.instances.clear();
    // 160 covers the Ender Dragon's orbit (~126 blocks from the End
    // arrival point at (100,0)); ordinary mobs are unaffected since they
    // despawn well inside this range anyway.
    constexpr double maxRenderDistanceSquared = 160.0 * 160.0;
    for (const auto& animal : animals) {
        if (!animal || animal->isDead()) continue;
        const auto* type = animal->getType();
        if (!type) continue;
        const std::string_view modelId = type->model.empty()
            ? std::string_view(type->identifier) : std::string_view(type->model);
        const EntityModel* model = EntityModels::forModelId(modelId);
        if (!model) continue;

        const double radius = model->boundsRadius > 0.0f ? model->boundsRadius : 1.0f;
        const double centerX = animal->getX();
        const double centerY = animal->getY() + radius * 0.75;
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
        const float frustumRadius = static_cast<float>(radius);
        const float marginX = frustumRadius * std::sqrt(matrix[0] * matrix[0] + matrix[4] * matrix[4] + matrix[8] * matrix[8]);
        const float marginY = frustumRadius * std::sqrt(matrix[1] * matrix[1] + matrix[5] * matrix[5] + matrix[9] * matrix[9]);
        const float marginZ = frustumRadius * std::sqrt(matrix[2] * matrix[2] + matrix[6] * matrix[6] + matrix[10] * matrix[10]);
        if (clipX < -clipW - marginX || clipX > clipW + marginX ||
            clipY < -clipW - marginY || clipY > clipW + marginY ||
            clipZ < -clipW - marginZ || clipZ > clipW + marginZ) continue;

        ModelBatch& batch = batchFor(*model);
        const float hurtFlash = animal->isHurt() ? 1.0f : 0.0f;
        const float yawRadians = animal->getYaw() * static_cast<float>(M_PI / 180.0);
        const float walkPhase = animal->getWalkPhase();
        const float walkSwing = animal->getWalkSwing();
        auto& instances = batch.instances;
        instances.push_back(static_cast<float>(centerX));
        instances.push_back(static_cast<float>(animal->getY()));
        instances.push_back(static_cast<float>(centerZ));
        instances.push_back(hurtFlash);
        instances.push_back(yawRadians);
        instances.push_back(walkPhase);
        instances.push_back(walkSwing);
    }
    bool hasVertices = false;
    for (const auto& [model, batch] : batches_) {
        (void)model;
        hasVertices = hasVertices || !batch.instances.empty();
    }
    if (!hasVertices) return;
    program_->use();
    program_->setUniformMatrix4("viewProjection", viewProjection.data());
    program_->setUniform("animalTexture", 0);
    glBindVertexArray(vertexArray_);
    glActiveTexture(GL_TEXTURE0);
    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LEQUAL);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    for (auto& [model, batch] : batches_) {
        (void)model;
        if (batch.instances.empty()) continue;
        glBindBuffer(GL_ARRAY_BUFFER, instanceBuffer_);
        glBufferData(GL_ARRAY_BUFFER,
            static_cast<GLsizeiptr>(batch.instances.size() * sizeof(float)),
            batch.instances.data(), GL_STREAM_DRAW);
        setInstanceAttribs();
        for (const auto& mesh : batch.meshes) {
            if (mesh.vertexBuffer == 0) continue;
            textures_->bindTexture(mesh.texture);
            glBindBuffer(GL_ARRAY_BUFFER, mesh.vertexBuffer);
            setVertexAttribs();
            glDrawArraysInstanced(GL_TRIANGLES, 0,
                static_cast<GLsizei>(mesh.vertices.size() / 9),
                static_cast<GLsizei>(batch.instances.size() / 7));
        }
    }
    glDisable(GL_BLEND);
    glBindVertexArray(0);
    ShaderProgram::stopUsing();
}

void PassiveAnimalRenderer::shutdown() {
    for (auto& [model, batch] : batches_) {
        (void)model;
        for (auto& mesh : batch.meshes) {
            if (mesh.vertexBuffer != 0) glDeleteBuffers(1, &mesh.vertexBuffer);
        }
    }
    batches_.clear();
    if (instanceBuffer_ != 0) {
        glDeleteBuffers(1, &instanceBuffer_);
        instanceBuffer_ = 0;
    }
    if (vertexArray_ != 0) {
        glDeleteVertexArrays(1, &vertexArray_);
        vertexArray_ = 0;
    }
    textures_.reset();
    program_.reset();
}

} // namespace Render
