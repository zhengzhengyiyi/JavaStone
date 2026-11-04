#include "render/PlayerEntityRenderer.h"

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
#include <vector>

namespace Render {
namespace {

using Position = std::array<float, 3>;

void appendVertex(std::vector<float>& vertices, const Position& position, float u, float v) {
    vertices.insert(vertices.end(), {position[0], position[1], position[2], u, v, 1.0f, 1.0f, 1.0f});
}

void appendFace(std::vector<float>& vertices, const std::array<Position, 4>& positions,
                float u0, float v0, float u1, float v1) {
    constexpr float textureScale = 1.0f / 64.0f;
    const float left = u0 * textureScale;
    const float right = u1 * textureScale;
    const float top = 1.0f - v0 * textureScale;
    const float bottom = 1.0f - v1 * textureScale;
    const bool horizontalFace = positions[0][1] == positions[1][1] &&
                                positions[1][1] == positions[2][1] &&
                                positions[2][1] == positions[3][1];
    const float firstV = horizontalFace ? top : bottom;
    const float secondV = horizontalFace ? bottom : top;
    appendVertex(vertices, positions[0], left, firstV);
    appendVertex(vertices, positions[1], right, firstV);
    appendVertex(vertices, positions[2], right, secondV);
    appendVertex(vertices, positions[0], left, firstV);
    appendVertex(vertices, positions[2], right, secondV);
    appendVertex(vertices, positions[3], left, secondV);
}

void appendBox(std::vector<float>& vertices, float minX, float minY, float minZ,
               float maxX, float maxY, float maxZ, int u, int v,
               int width, int height, int depth) {
    constexpr float pixel = 1.0f / 16.0f;
    const float x0 = minX * pixel;
    const float y0 = minY * pixel;
    const float z0 = minZ * pixel;
    const float x1 = maxX * pixel;
    const float y1 = maxY * pixel;
    const float z1 = maxZ * pixel;
    const float faceTop = static_cast<float>(v + depth);
    const float faceBottom = faceTop + height;

    appendFace(vertices, {{{x0,y0,z1}, {x1,y0,z1}, {x1,y1,z1}, {x0,y1,z1}}},
               u + depth, faceTop, u + depth + width, faceBottom);
    appendFace(vertices, {{{x1,y0,z0}, {x0,y0,z0}, {x0,y1,z0}, {x1,y1,z0}}},
               u + depth + width + depth, faceTop, u + depth + width + depth + width, faceBottom);
    appendFace(vertices, {{{x1,y0,z1}, {x1,y0,z0}, {x1,y1,z0}, {x1,y1,z1}}},
               u, faceTop, u + depth, faceBottom);
    appendFace(vertices, {{{x0,y0,z0}, {x0,y0,z1}, {x0,y1,z1}, {x0,y1,z0}}},
               u + depth + width, faceTop, u + depth + width + depth, faceBottom);
    appendFace(vertices, {{{x0,y1,z1}, {x1,y1,z1}, {x1,y1,z0}, {x0,y1,z0}}},
               u + depth, v, u + depth + width, v + depth);
    appendFace(vertices, {{{x0,y0,z0}, {x1,y0,z0}, {x1,y0,z1}, {x0,y0,z1}}},
               u + depth + width, v, u + depth + width + width, v + depth);
}

void rotatePart(std::vector<float>& vertices, std::size_t firstVertex, float pivotX, float pivotY,
                float pitch) {
    const float cosine = std::cos(pitch);
    const float sine = std::sin(pitch);
    for (std::size_t index = firstVertex; index < vertices.size(); index += 8) {
        const float localY = vertices[index + 1] - pivotY;
        const float localZ = vertices[index + 2];
        vertices[index + 1] = pivotY + localY * cosine - localZ * sine;
        vertices[index + 2] = localY * sine + localZ * cosine;
    }
}

void appendSwingingBox(std::vector<float>& vertices,
                       float minX, float minY, float minZ, float maxX, float maxY, float maxZ,
                       int u, int v, int width, int height, int depth,
                       float pivotX, float pivotY, float pitch) {
    const std::size_t firstVertex = vertices.size();
    appendBox(vertices, minX, minY, minZ, maxX, maxY, maxZ, u, v, width, height, depth);
    rotatePart(vertices, firstVertex, pivotX, pivotY, -pitch);
}

std::vector<float> buildAnimatedPlayerModel(float limbAngle, float limbDistance) {
    std::vector<float> vertices;
    const float phase = limbAngle * 0.6662f;
    const float rightLegPitch = std::cos(phase + 3.14159265358979323846f) * 1.4f * limbDistance;
    const float leftLegPitch = std::cos(phase) * 1.4f * limbDistance;
    const float rightArmPitch = std::cos(phase + 3.14159265358979323846f) * limbDistance;
    const float leftArmPitch = std::cos(phase) * limbDistance;

    appendBox(vertices, -4, 24, -4, 4, 32, 4, 0, 0, 8, 8, 8);
    appendBox(vertices, -4.5f, 23.5f, -4.5f, 4.5f, 32.5f, 4.5f, 32, 0, 8, 8, 8);
    appendBox(vertices, -4, 12, -2, 4, 24, 2, 16, 16, 8, 12, 4);
    appendBox(vertices, -4.25f, 11.75f, -2.25f, 4.25f, 24.25f, 2.25f, 16, 32, 8, 12, 4);

    constexpr float rightHipX = -1.9f / 16.0f;
    constexpr float leftHipX = 1.9f / 16.0f;
    constexpr float hipY = 20.0f / 16.0f;
    appendSwingingBox(vertices, -4, 0, -2, 0, 12, 2, 0, 16, 4, 12, 4,
                      rightHipX, hipY, rightLegPitch);
    appendSwingingBox(vertices, -4.25f, 0, -2.25f, 0, 12.25f, 2.25f, 0, 32, 4, 12, 4,
                      rightHipX, hipY, rightLegPitch);
    appendSwingingBox(vertices, 0, 0, -2, 4, 12, 2, 0, 16, 4, 12, 4,
                      leftHipX, hipY, leftLegPitch);
    appendSwingingBox(vertices, 0, 0, -2.25f, 4.25f, 12.25f, 2.25f, 0, 48, 4, 12, 4,
                      leftHipX, hipY, leftLegPitch);

    constexpr float rightShoulderX = -5.0f / 16.0f;
    constexpr float leftShoulderX = 5.0f / 16.0f;
    constexpr float shoulderY = 30.0f / 16.0f;
    appendSwingingBox(vertices, -8, 12, -2, -4, 24, 2, 40, 16, 4, 12, 4,
                      rightShoulderX, shoulderY, rightArmPitch);
    appendSwingingBox(vertices, -8.25f, 11.75f, -2.25f, -3.75f, 24.25f, 2.25f, 40, 32, 4, 12, 4,
                      rightShoulderX, shoulderY, rightArmPitch);
    appendSwingingBox(vertices, 4, 12, -2, 8, 24, 2, 32, 48, 4, 12, 4,
                      leftShoulderX, shoulderY, leftArmPitch);
    appendSwingingBox(vertices, 3.75f, 11.75f, -2.25f, 8.25f, 24.25f, 2.25f, 48, 48, 4, 12, 4,
                      leftShoulderX, shoulderY, leftArmPitch);
    return vertices;
}

}

PlayerEntityRenderer::PlayerEntityRenderer() = default;
PlayerEntityRenderer::~PlayerEntityRenderer() { shutdown(); }

void PlayerEntityRenderer::initialize(const std::filesystem::path& assetRoot) {
    if (program_) return;
    constexpr const char* vertexShader = R"glsl(#version 330 core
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
    constexpr const char* fragmentShader = R"glsl(#version 330 core
in vec2 uv;
in vec3 tint;
uniform sampler2D blockTexture;
out vec4 fragmentColor;
void main() {
    vec4 texel = texture(blockTexture, uv);
    if (texel.a < 0.1) discard;
    fragmentColor = vec4(texel.rgb * tint, texel.a);
}
)glsl";
    program_ = std::make_unique<ShaderProgram>(vertexShader, fragmentShader);
    textures_ = std::make_unique<TextureManager>(assetRoot);
}

void PlayerEntityRenderer::render(const Camera::Matrix4& viewProjection,
                                  double x, double y, double z, float yaw,
                                  float limbAngle, float limbDistance, bool sneaking) {
    if (!program_ || !textures_) return;
    if (vertexArray_ == 0) {
        GLuint vertexArray = 0;
        glGenVertexArrays(1, &vertexArray);
        vertexArray_ = vertexArray;
    }
    if (vertexBuffer_ == 0) {
        GLuint vertexBuffer = 0;
        glGenBuffers(1, &vertexBuffer);
        vertexBuffer_ = vertexBuffer;
    }

    std::vector<float> vertices = buildAnimatedPlayerModel(limbAngle, limbDistance);
    if (sneaking) {
        constexpr float crouchAngle = 0.5f;
        constexpr float pivotY = 1.5f;
        const float cosineCrouch = std::cos(crouchAngle);
        const float sineCrouch = std::sin(crouchAngle);
        for (std::size_t index = 576; index < vertices.size(); index += 8) {
            if (index >= 1152 && index < 2304) continue;
            const float relativeY = vertices[index + 1] - pivotY;
            const float localZ = vertices[index + 2];
            vertices[index + 1] = pivotY + relativeY * cosineCrouch - localZ * sineCrouch;
            vertices[index + 2] = relativeY * sineCrouch + localZ * cosineCrouch;
        }
        for (std::size_t index = 0; index < 576; index += 8) {
            vertices[index + 1] -= 0.04f;
            vertices[index + 2] += 0.08f;
        }
    }
    constexpr float pi = 3.14159265358979323846f;
    const float radians = yaw * pi / 180.0f;
    const float cosine = std::cos(radians);
    const float sine = std::sin(radians);
    for (std::size_t index = 0; index < vertices.size(); index += 8) {
        const float localX = vertices[index];
        const float localZ = vertices[index + 2];
        vertices[index] = static_cast<float>(x) + localX * cosine - localZ * sine;
        vertices[index + 1] += static_cast<float>(y);
        vertices[index + 2] = static_cast<float>(z) + localX * sine + localZ * cosine;
    }

    program_->use();
    program_->setUniform("blockTexture", 0);
    program_->setUniformMatrix4("viewProjection", viewProjection.data());
    constexpr const char* skin = "minecraft/textures/entity/steve.png";
    if (!textures_->getTexture(skin)) textures_->loadTexture(skin);
    textures_->bindTexture(skin);

    glBindVertexArray(static_cast<GLuint>(vertexArray_));
    glBindBuffer(GL_ARRAY_BUFFER, static_cast<GLuint>(vertexBuffer_));
    glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(vertices.size() * sizeof(float)),
                 vertices.data(), GL_STREAM_DRAW);
    constexpr GLsizei stride = static_cast<GLsizei>(8 * sizeof(float));
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, stride, nullptr);
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, stride,
                          reinterpret_cast<const void*>(3 * sizeof(float)));
    glEnableVertexAttribArray(2);
    glVertexAttribPointer(2, 3, GL_FLOAT, GL_FALSE, stride,
                          reinterpret_cast<const void*>(5 * sizeof(float)));
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glDrawArrays(GL_TRIANGLES, 0, static_cast<GLsizei>(vertices.size() / 8));
    glDisable(GL_BLEND);
    glBindVertexArray(0);
}

void PlayerEntityRenderer::shutdown() {
    const GLuint vertexBuffer = static_cast<GLuint>(vertexBuffer_);
    const GLuint vertexArray = static_cast<GLuint>(vertexArray_);
    if (vertexBuffer != 0) glDeleteBuffers(1, &vertexBuffer);
    if (vertexArray != 0) glDeleteVertexArrays(1, &vertexArray);
    vertexBuffer_ = 0;
    vertexArray_ = 0;
    textures_.reset();
    program_.reset();
}

} // namespace Render
