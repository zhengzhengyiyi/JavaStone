#include "render/PlayerEntityRenderer.h"

#include "block/Blocks.h"
#include "inventory/ItemStack.h"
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

using Mat4 = std::array<float, 16>;

Mat4 matMultiply(const Mat4& first, const Mat4& second) {
    Mat4 result{};
    for (int column = 0; column < 4; ++column) {
        for (int row = 0; row < 4; ++row) {
            for (int index = 0; index < 4; ++index) {
                result[column * 4 + row] += first[index * 4 + row] * second[column * 4 + index];
            }
        }
    }
    return result;
}

Mat4 matTranslate(float x, float y, float z) {
    Mat4 result{};
    result[0] = result[5] = result[10] = result[15] = 1.0f;
    result[12] = x;
    result[13] = y;
    result[14] = z;
    return result;
}

Mat4 matRotateX(float degrees) {
    constexpr float pi = 3.14159265358979323846f;
    const float angle = degrees * pi / 180.0f;
    const float c = std::cos(angle);
    const float s = std::sin(angle);
    Mat4 result{};
    result[0] = result[15] = 1.0f;
    result[5] = c;  result[6] = s;
    result[9] = -s; result[10] = c;
    return result;
}

Mat4 matRotateY(float degrees) {
    constexpr float pi = 3.14159265358979323846f;
    const float angle = degrees * pi / 180.0f;
    const float c = std::cos(angle);
    const float s = std::sin(angle);
    Mat4 result{};
    result[0] = c;  result[2] = -s;
    result[8] = s;  result[10] = c;
    result[5] = result[15] = 1.0f;
    return result;
}

Mat4 matRotateZ(float degrees) {
    constexpr float pi = 3.14159265358979323846f;
    const float angle = degrees * pi / 180.0f;
    const float c = std::cos(angle);
    const float s = std::sin(angle);
    Mat4 result{};
    result[0] = c;  result[1] = s;
    result[4] = -s; result[5] = c;
    result[10] = result[15] = 1.0f;
    return result;
}

Mat4 matScale(float x, float y, float z) {
    Mat4 result{};
    result[0] = x;
    result[5] = y;
    result[10] = z;
    result[15] = 1.0f;
    return result;
}

void transformHandVertices(std::vector<float>& vertices, std::size_t firstVertex,
                           const Mat4& matrix) {
    for (std::size_t index = firstVertex; index < vertices.size(); index += 8) {
        const float x = vertices[index];
        const float y = vertices[index + 1];
        const float z = vertices[index + 2];
        vertices[index]     = matrix[0] * x + matrix[4] * y + matrix[8]  * z + matrix[12];
        vertices[index + 1] = matrix[1] * x + matrix[5] * y + matrix[9]  * z + matrix[13];
        vertices[index + 2] = matrix[2] * x + matrix[6] * y + matrix[10] * z + matrix[14];
    }
}

// Port of HeldItemRenderer.renderArmHoldingItem (hand view space, 1 unit = 1 block,
// -Z forward). side = +1 right arm, -1 left arm.
Mat4 firstPersonArmMatrix(float side, float equipProgress, float swingProgress) {
    constexpr float pi = 3.14159265358979323846f;
    const float h = side;
    const float i = std::sqrt(swingProgress);
    const float j = -0.3f * std::sin(i * pi);
    const float k = 0.4f * std::sin(i * pi * 2.0f);
    const float l = -0.4f * std::sin(swingProgress * pi);
    Mat4 m = matTranslate(h * (j + 0.64000005f), k + -0.6f + equipProgress * -0.6f,
                          l + -0.71999997f);
    m = matMultiply(m, matRotateY(h * 45.0f));
    const float swingSquared = std::sin(swingProgress * swingProgress * pi);
    const float rootSwing = std::sin(i * pi);
    m = matMultiply(m, matRotateY(h * rootSwing * 70.0f));
    m = matMultiply(m, matRotateZ(h * swingSquared * -20.0f));
    m = matMultiply(m, matTranslate(h * -1.0f, 3.6f, 3.5f));
    m = matMultiply(m, matRotateZ(h * 120.0f));
    m = matMultiply(m, matRotateX(200.0f));
    m = matMultiply(m, matRotateY(h * -135.0f));
    m = matMultiply(m, matTranslate(h * 5.6f, 0.0f, 0.0f));
    return m;
}

void appendArmInto(std::vector<float>& vertices, bool leftHand,
                   const Mat4& total) {
    const std::size_t firstVertex = vertices.size();
    if (leftHand) {
        appendBox(vertices, -1.0f, -2.0f, -2.0f, 3.0f, 10.0f, 2.0f,
                  32, 48, 4, 12, 4);
    } else {
        appendBox(vertices, -3.0f, -2.0f, -2.0f, 1.0f, 10.0f, 2.0f,
                  40, 16, 4, 12, 4);
    }
    transformHandVertices(vertices, firstVertex, total);
}

// Cube faces in the same winding order as appendBox, UVs mapped 0-1 per face.
void appendItemFace(std::vector<float>& vertices,
                    const std::array<Position, 4>& positions) {
    appendVertex(vertices, positions[0], 0.0f, 0.0f);
    appendVertex(vertices, positions[1], 1.0f, 0.0f);
    appendVertex(vertices, positions[2], 1.0f, 1.0f);
    appendVertex(vertices, positions[0], 0.0f, 0.0f);
    appendVertex(vertices, positions[2], 1.0f, 1.0f);
    appendVertex(vertices, positions[3], 0.0f, 1.0f);
}

// Cube centered at the origin in item space.
void appendItemCube(std::vector<float>& caps, std::vector<float>& sides,
                    float half) {
    const float x0 = -half, x1 = half;
    const float y0 = -half, y1 = half;
    const float z0 = -half, z1 = half;
    // sides: front/back/left/right (same orders as appendBox)
    appendItemFace(sides, {{{x0,y0,z1},{x1,y0,z1},{x1,y1,z1},{x0,y1,z1}}});
    appendItemFace(sides, {{{x1,y0,z0},{x0,y0,z0},{x0,y1,z0},{x1,y1,z0}}});
    appendItemFace(sides, {{{x1,y0,z1},{x1,y0,z0},{x1,y1,z0},{x1,y1,z1}}});
    appendItemFace(sides, {{{x0,y0,z0},{x0,y0,z1},{x0,y1,z1},{x0,y1,z0}}});
    // caps: top/bottom
    appendItemFace(caps, {{{x0,y1,z1},{x1,y1,z1},{x1,y1,z0},{x0,y1,z0}}});
    appendItemFace(caps, {{{x0,y0,z0},{x1,y0,z0},{x1,y0,z1},{x0,y0,z1}}});
}

void transformItemVertices(std::vector<float>& vertices, std::size_t firstVertex,
                           const Mat4& matrix) {
    transformHandVertices(vertices, firstVertex, matrix);
}

struct HeldItemTextures {
    std::string top;
    std::string side;
    bool sprite = false;
};

HeldItemTextures heldItemTexturesFor(int itemId) {
    const inventory::ItemIcon icon = inventory::iconForItem(itemId);
    if (icon.blockCube) {
        return {icon.block.top, icon.block.xSide, false};
    }
    if (!icon.sprite.empty()) {
        return {icon.sprite, "", true};
    }
    return {};
}

// Flat item sprite quad in the XY plane, centered at the origin.
void appendItemQuad(std::vector<float>& vertices, float half) {
    const float x0 = -half, x1 = half;
    const float y0 = -half, y1 = half;
    const float z = 0.0f;
    appendItemFace(vertices, {{{x0,y0,z},{x1,y0,z},{x1,y1,z},{x0,y1,z}}});
    // Double-sided: also emit the back face so the sprite is visible from behind.
    appendItemFace(vertices, {{{x1,y0,z},{x0,y0,z},{x0,y1,z},{x1,y1,z}}});
}

// Java item space: baked item models span [0,1] on x/y (z=0 for sprites, [0,1]
// for block cubes) with the origin at the min corner. Display transforms are
// authored around that anchor.
void appendUnitItemQuad(std::vector<float>& vertices) {
    appendItemFace(vertices, {{{0,0,0},{1,0,0},{1,1,0},{0,1,0}}});
    appendItemFace(vertices, {{{1,0,0},{0,0,0},{0,1,0},{1,1,0}}});
}

void appendUnitItemCube(std::vector<float>& caps, std::vector<float>& sides) {
    const float x0 = 0.0f, x1 = 1.0f;
    const float y0 = 0.0f, y1 = 1.0f;
    const float z0 = 0.0f, z1 = 1.0f;
    appendItemFace(sides, {{{x0,y0,z1},{x1,y0,z1},{x1,y1,z1},{x0,y1,z1}}});
    appendItemFace(sides, {{{x1,y0,z0},{x0,y0,z0},{x0,y1,z0},{x1,y1,z0}}});
    appendItemFace(sides, {{{x1,y0,z1},{x1,y0,z0},{x1,y1,z0},{x1,y1,z1}}});
    appendItemFace(sides, {{{x0,y0,z0},{x0,y0,z1},{x0,y1,z1},{x0,y1,z0}}});
    appendItemFace(caps, {{{x0,y1,z1},{x1,y1,z1},{x1,y1,z0},{x0,y1,z0}}});
    appendItemFace(caps, {{{x0,y0,z0},{x1,y0,z0},{x1,y0,z1},{x0,y0,z1}}});
}

std::vector<float> buildFirstPersonHandModel(float equipProgress, float swingProgress,
                                             bool includeLeftArm) {
    std::vector<float> vertices;
    for (int hand = 0; hand < (includeLeftArm ? 2 : 1); ++hand) {
        const bool leftHand = hand == 1;
        const float side = leftHand ? -1.0f : 1.0f;
        const Mat4 pivot = matTranslate((leftHand ? 5.0f : -5.0f) * 0.0625f,
                                        2.0f * 0.0625f, 0.0f);
        const Mat4 total = matMultiply(firstPersonArmMatrix(side, equipProgress, swingProgress),
                                       pivot);
        appendArmInto(vertices, leftHand, total);
    }
    return vertices;
}

Mat4 firstPersonArmTotalMatrix(bool leftHand, float equipProgress, float swingProgress) {
    const float side = leftHand ? -1.0f : 1.0f;
    const Mat4 pivot = matTranslate((leftHand ? 5.0f : -5.0f) * 0.0625f,
                                    2.0f * 0.0625f, 0.0f);
    return matMultiply(firstPersonArmMatrix(side, equipProgress, swingProgress), pivot);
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

void PlayerEntityRenderer::ensureGpuResources() {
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
}

void PlayerEntityRenderer::render(const Camera::Matrix4& viewProjection,
                                  double x, double y, double z, float yaw,
                                  float limbAngle, float limbDistance, bool sneaking) {
    if (!program_ || !textures_) return;
    ensureGpuResources();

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

void PlayerEntityRenderer::renderFirstPersonHand(const Camera::Matrix4& projection,
                                                 int mainHandItem, int offHandItem,
                                                 float swingProgress) {
    if (!program_ || !textures_) return;
    ensureGpuResources();

    const bool hasOffHand = offHandItem != 0;
    const std::vector<float> vertices = buildFirstPersonHandModel(0.0f, swingProgress, hasOffHand);

    program_->use();
    program_->setUniform("blockTexture", 0);
    program_->setUniformMatrix4("viewProjection", projection.data());

    auto drawVertices = [&](const std::vector<float>& verts, const char* texture) {
        if (verts.empty()) return;
        if (!textures_->getTexture(texture)) textures_->loadTexture(texture);
        textures_->bindTexture(texture);
        glBindVertexArray(static_cast<GLuint>(vertexArray_));
        glBindBuffer(GL_ARRAY_BUFFER, static_cast<GLuint>(vertexBuffer_));
        glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(verts.size() * sizeof(float)),
                     verts.data(), GL_STREAM_DRAW);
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
        glDrawArrays(GL_TRIANGLES, 0, static_cast<GLsizei>(verts.size() / 8));
        glDisable(GL_BLEND);
        glBindVertexArray(0);
    };

    drawVertices(vertices, "minecraft/textures/entity/steve.png");

    auto drawHeldItem = [&](int itemId, bool leftHand) {
        const HeldItemTextures texturesFor = heldItemTexturesFor(itemId);
        if (texturesFor.top.empty() && texturesFor.side.empty()) return;
        // Position the item with the model JSON's display.firstperson_*
        // transform (ModelTransformation.applyGl: translate, XYZ-euler
        // rotate, scale; leftyFlip negates x translation and y/z rotation).
        const inventory::ItemDisplayTransform xf =
            inventory::firstPersonDisplayTransform(itemId, leftHand);
        Mat4 local;
        if (xf.valid) {
            float tx = xf.translation[0], ty = xf.translation[1], tz = xf.translation[2];
            float rx = xf.rotation[0], ry = xf.rotation[1], rz = xf.rotation[2];
            if (leftHand) {
                tx = -tx;
                ry = -ry;
                rz = -rz;
            }
            local = matTranslate(tx / 16.0f, ty / 16.0f, tz / 16.0f);
            const Mat4 rotation = matMultiply(
                matMultiply(matRotateX(rx), matRotateY(ry)), matRotateZ(rz));
            local = matMultiply(local, rotation);
            local = matMultiply(local,
                                matScale(xf.scale[0], xf.scale[1], xf.scale[2]));
        } else {
            // No display transform in the model chain: keep the previous
            // hand-tuned placement for centered item geometry.
            const float cx = leftHand ? 0.0625f : -0.0625f;
            local = matTranslate(cx, 0.78f, -0.10f);
            local = matMultiply(local, matRotateX(-35.0f));
        }
        const Mat4 total = matMultiply(
            firstPersonArmTotalMatrix(leftHand, 0.0f, swingProgress), local);
        if (texturesFor.sprite) {
            std::vector<float> quad;
            if (xf.valid) {
                appendUnitItemQuad(quad);
            } else {
                appendItemQuad(quad, 0.22f);
            }
            transformItemVertices(quad, 0, total);
            drawVertices(quad, texturesFor.top.c_str());
            return;
        }
        std::vector<float> caps;
        std::vector<float> sides;
        if (xf.valid) {
            appendUnitItemCube(caps, sides);
        } else {
            appendItemCube(caps, sides, 0.16f);
        }
        transformItemVertices(caps, 0, total);
        transformItemVertices(sides, 0, total);
        drawVertices(sides, texturesFor.side.c_str());
        drawVertices(caps, texturesFor.top.c_str());
    };

    if (mainHandItem != 0) drawHeldItem(mainHandItem, false);
    if (hasOffHand) drawHeldItem(offHandItem, true);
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
