#include "render/PlayerEntityRenderer.h"

#include "block/Blocks.h"
#include "client/StatusEffects.h"
#include "inventory/ItemRegistry.h"
#include "inventory/ItemStack.h"
#include "item/Item.h"
#include "render/BlockModelResolver.h"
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
#include <cstring>
#include <string_view>
#include <unordered_set>
#include <vector>

namespace Render {

ArmorPieceView resolveArmorPiece(int itemId, int javaSlot, int tintColor) {
    ArmorPieceView piece;
    if (itemId <= 0 || javaSlot < 2 || javaSlot > 5) return piece;
    const auto* def = inventory::ItemRegistry::byId(itemId);
    if (!def) return piece;
    std::string id = def->identifier;
    constexpr std::string_view prefix = "minecraft:";
    if (id.rfind(prefix.data(), 0) == 0) id.erase(0, prefix.size());
    // javaSlot: 2=feet->_boots, 3=legs->_leggings, 4=chest->_chestplate, 5=head->_helmet
    static const char* const suffixes[] = {"_boots", "_leggings", "_chestplate", "_helmet"};
    const char* suffix = suffixes[javaSlot - 2];
    const std::size_t suffixLen = std::strlen(suffix);
    if (id.size() <= suffixLen ||
        id.compare(id.size() - suffixLen, suffixLen, suffix) != 0) {
        return piece;
    }
    std::string material = id.substr(0, id.size() - suffixLen);
    if (material == "golden") material = "gold"; // texture is gold_layer_*
    static const std::unordered_set<std::string> materials = {
        "leather", "chainmail", "iron", "gold", "diamond", "turtle"};
    if (!materials.count(material)) return piece;
    piece.slot = javaSlot;
    piece.texture = "minecraft/textures/models/armor/" + material + "_layer_" +
                    (javaSlot == 3 ? "2" : "1") + ".png";
    if (material == "leather" && tintColor >= 0) {
        piece.r = static_cast<float>((tintColor >> 16) & 0xFF) / 255.0f;
        piece.g = static_cast<float>((tintColor >> 8) & 0xFF) / 255.0f;
        piece.b = static_cast<float>(tintColor & 0xFF) / 255.0f;
    }
    return piece;
}

namespace {

using Position = std::array<float, 3>;

void appendVertex(std::vector<float>& vertices, const Position& position, float u, float v,
                  float tr = 1.0f, float tg = 1.0f, float tb = 1.0f) {
    vertices.insert(vertices.end(),
                    {position[0], position[1], position[2], u, v, tr, tg, tb});
}

void appendFace(std::vector<float>& vertices, const std::array<Position, 4>& positions,
                float u0, float v0, float u1, float v1,
                float tr = 1.0f, float tg = 1.0f, float tb = 1.0f,
                float vDivisor = 64.0f) {
    // u always spans the 64px width; vDivisor is the texture height —
    // skin textures are 64x64 but armor layers are 64x32.
    const float uScale = 1.0f / 64.0f;
    const float vScale = 1.0f / vDivisor;
    const float left = u0 * uScale;
    const float right = u1 * uScale;
    const float top = 1.0f - v0 * vScale;
    const float bottom = 1.0f - v1 * vScale;
    const bool horizontalFace = positions[0][1] == positions[1][1] &&
                                positions[1][1] == positions[2][1] &&
                                positions[2][1] == positions[3][1];
    const float firstV = horizontalFace ? top : bottom;
    const float secondV = horizontalFace ? bottom : top;
    appendVertex(vertices, positions[0], left, firstV, tr, tg, tb);
    appendVertex(vertices, positions[1], right, firstV, tr, tg, tb);
    appendVertex(vertices, positions[2], right, secondV, tr, tg, tb);
    appendVertex(vertices, positions[0], left, firstV, tr, tg, tb);
    appendVertex(vertices, positions[2], right, secondV, tr, tg, tb);
    appendVertex(vertices, positions[3], left, secondV, tr, tg, tb);
}

void appendBox(std::vector<float>& vertices, float minX, float minY, float minZ,
               float maxX, float maxY, float maxZ, int u, int v,
               int width, int height, int depth,
               float tr = 1.0f, float tg = 1.0f, float tb = 1.0f,
               float vDivisor = 64.0f) {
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
               u + depth, faceTop, u + depth + width, faceBottom, tr, tg, tb, vDivisor);
    appendFace(vertices, {{{x1,y0,z0}, {x0,y0,z0}, {x0,y1,z0}, {x1,y1,z0}}},
               u + depth + width + depth, faceTop, u + depth + width + depth + width, faceBottom, tr, tg, tb, vDivisor);
    appendFace(vertices, {{{x1,y0,z1}, {x1,y0,z0}, {x1,y1,z0}, {x1,y1,z1}}},
               u, faceTop, u + depth, faceBottom, tr, tg, tb, vDivisor);
    appendFace(vertices, {{{x0,y0,z0}, {x0,y0,z1}, {x0,y1,z1}, {x0,y1,z0}}},
               u + depth + width, faceTop, u + depth + width + depth, faceBottom, tr, tg, tb, vDivisor);
    appendFace(vertices, {{{x0,y1,z1}, {x1,y1,z1}, {x1,y1,z0}, {x0,y1,z0}}},
               u + depth, v, u + depth + width, v + depth, tr, tg, tb, vDivisor);
    appendFace(vertices, {{{x0,y0,z0}, {x1,y0,z0}, {x1,y0,z1}, {x0,y0,z1}}},
               u + depth + width, v, u + depth + width + width, v + depth, tr, tg, tb, vDivisor);
}

// Emits one quad with Java model Box/Quad's exact UV assignment: corner i
// gets (k,j), j gets (i,j), k gets (i,l), l gets (k,l) in texture pixels.
// Java's v counts skin rows from the top; our texcoords count from the
// bottom (1 - v/64) because TextureManager flips the image on upload.
void appendJavaFace(std::vector<float>& vertices,
                    const std::array<Position, 4>& positions,
                    float u0, float v0, float u1, float v1,
                    float tr = 1.0f, float tg = 1.0f, float tb = 1.0f,
                    float vDivisor = 64.0f) {
    constexpr float textureScale = 1.0f / 64.0f;
    const float left = u0 * textureScale;
    const float right = u1 * textureScale;
    const float vScale = 1.0f / vDivisor;
    const float firstV = 1.0f - v0 * vScale;
    const float secondV = 1.0f - v1 * vScale;
    appendVertex(vertices, positions[0], right, firstV, tr, tg, tb);
    appendVertex(vertices, positions[1], left, firstV, tr, tg, tb);
    appendVertex(vertices, positions[2], left, secondV, tr, tg, tb);
    appendVertex(vertices, positions[0], right, firstV, tr, tg, tb);
    appendVertex(vertices, positions[2], left, secondV, tr, tg, tb);
    appendVertex(vertices, positions[3], right, secondV, tr, tg, tb);
}

// Port of Java's model Box: the six polygons with their exact vertex order
// and texture rects. Needed for the first-person arm, whose cuboid uses
// Java's raw y-down model coordinates — appendBox assumes our y-up body
// convention and would flip the arm skin vertically.
void appendArmBox(std::vector<float>& vertices,
                  float minX, float minY, float minZ,
                  float maxX, float maxY, float maxZ,
                  int u, int v, int width, int height, int depth,
                  float tr = 1.0f, float tg = 1.0f, float tb = 1.0f,
                  float vDivisor = 64.0f) {
    constexpr float pixel = 1.0f / 16.0f;
    const auto corner = [&](float x, float y, float z) {
        return Position{x * pixel, y * pixel, z * pixel};
    };
    const Position a = corner(minX, minY, minZ);
    const Position b = corner(maxX, minY, minZ);
    const Position c = corner(maxX, maxY, minZ);
    const Position d = corner(minX, maxY, minZ);
    const Position e = corner(minX, minY, maxZ);
    const Position f = corner(maxX, minY, maxZ);
    const Position g = corner(maxX, maxY, maxZ);
    const Position h = corner(minX, maxY, maxZ);
    const int xSize = width, ySize = height, zSize = depth;
    // +x face
    appendJavaFace(vertices, {f, b, c, g},
                   u + zSize + xSize, v + zSize,
                   u + zSize + xSize + zSize, v + zSize + ySize, tr, tg, tb, vDivisor);
    // -x face
    appendJavaFace(vertices, {a, e, h, d},
                   u, v + zSize, u + zSize, v + zSize + ySize, tr, tg, tb, vDivisor);
    // yMin face
    appendJavaFace(vertices, {f, e, a, b},
                   u + zSize, v, u + zSize + xSize, v + zSize, tr, tg, tb, vDivisor);
    // yMax face (Java authors this cap with reversed v)
    appendJavaFace(vertices, {c, d, h, g},
                   u + zSize + xSize, v + zSize,
                   u + zSize + xSize + xSize, v, tr, tg, tb, vDivisor);
    // zMin face
    appendJavaFace(vertices, {b, a, d, c},
                   u + zSize, v + zSize, u + zSize + xSize, v + zSize + ySize,
                   tr, tg, tb, vDivisor);
    // zMax face
    appendJavaFace(vertices, {e, f, g, h},
                   u + zSize + xSize + zSize, v + zSize,
                   u + zSize + xSize + zSize + xSize, v + zSize + ySize,
                   tr, tg, tb, vDivisor);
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

// Java BipedEntityModel head: the head (and hat layer) rotate by
// netHeadYaw around the neck pivot, then by headPitch — matching
// ModelRenderer's rotateAngleX(pitch) -> rotateAngleY(yaw) order.
// firstFloat/floatCount bound the vertex range in the flat vertex buffer
// (8 floats per vertex; head + hat layer = 2 boxes = 384 floats).
void rotateHeadVertices(std::vector<float>& vertices, std::size_t firstFloat,
                        std::size_t floatCount, float headYawDegrees,
                        float headPitchDegrees) {
    constexpr float pi = 3.14159265358979323846f;
    constexpr float pivotY = 24.0f / 16.0f; // neck pivot, model units
    const float yawRadians = headYawDegrees * pi / 180.0f;
    const float pitchRadians = headPitchDegrees * pi / 180.0f;
    const float yawCos = std::cos(yawRadians);
    const float yawSin = std::sin(yawRadians);
    const float pitchCos = std::cos(pitchRadians);
    const float pitchSin = std::sin(pitchRadians);
    const std::size_t end = firstFloat + floatCount;
    for (std::size_t index = firstFloat; index < end && index + 2 < vertices.size(); index += 8) {
        const float localX = vertices[index];
        const float localY = vertices[index + 1] - pivotY;
        const float localZ = vertices[index + 2];
        // Rx(pitch) first, then Ry(yaw) — Java ModelRenderer order.
        const float pitchedY = localY * pitchCos - localZ * pitchSin;
        const float pitchedZ = localY * pitchSin + localZ * pitchCos;
        vertices[index] = localX * yawCos - pitchedZ * yawSin;
        vertices[index + 1] = pivotY + pitchedY;
        vertices[index + 2] = localX * yawSin + pitchedZ * yawCos;
    }
}

void appendSwingingBox(std::vector<float>& vertices,
                       float minX, float minY, float minZ, float maxX, float maxY, float maxZ,
                       int u, int v, int width, int height, int depth,
                       float pivotX, float pivotY, float pitch,
                       float tr = 1.0f, float tg = 1.0f, float tb = 1.0f) {
    const std::size_t firstVertex = vertices.size();
    appendBox(vertices, minX, minY, minZ, maxX, maxY, maxZ, u, v, width, height, depth,
              tr, tg, tb);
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
        appendArmBox(vertices, -1.0f, -2.0f, -2.0f, 3.0f, 10.0f, 2.0f,
                     32, 48, 4, 12, 4);
    } else {
        appendArmBox(vertices, -3.0f, -2.0f, -2.0f, 1.0f, 10.0f, 2.0f,
                     40, 16, 4, 12, 4);
    }
    transformHandVertices(vertices, firstVertex, total);
}

// Java ModelPart cuboid with Box UVs (same face/UV assignment as
// appendArmBox) plus mirrorU — Java's ModelRenderer.mirror flips the
// texture U coordinate of every face, used for the left elytra wing.
void appendMirroredArmBox(std::vector<float>& vertices,
                          float minX, float minY, float minZ,
                          float maxX, float maxY, float maxZ,
                          int u, int v, int width, int height, int depth,
                          bool mirrorU,
                          float tr = 1.0f, float tg = 1.0f, float tb = 1.0f,
                          float vDivisor = 64.0f) {
    if (!mirrorU) {
        appendArmBox(vertices, minX, minY, minZ, maxX, maxY, maxZ,
                     u, v, width, height, depth, tr, tg, tb, vDivisor);
        return;
    }
    constexpr float pixel = 1.0f / 16.0f;
    const auto corner = [&](float x, float y, float z) {
        return Position{x * pixel, y * pixel, z * pixel};
    };
    const Position a = corner(minX, minY, minZ);
    const Position b = corner(maxX, minY, minZ);
    const Position c = corner(maxX, maxY, minZ);
    const Position d = corner(minX, maxY, minZ);
    const Position e = corner(minX, minY, maxZ);
    const Position f = corner(maxX, minY, maxZ);
    const Position g = corner(maxX, maxY, maxZ);
    const Position h = corner(minX, maxY, maxZ);
    const int xSize = width, ySize = height, zSize = depth;
    // Same rects as appendArmBox with u0/u1 swapped per face.
    auto face = [&](std::array<Position, 4> pos, float u0, float v0,
                    float u1, float v1) {
        appendJavaFace(vertices, pos, u1, v0, u0, v1, tr, tg, tb, vDivisor);
    };
    face({f, b, c, g}, static_cast<float>(u + zSize + xSize),
         static_cast<float>(v + zSize),
         static_cast<float>(u + zSize + xSize + zSize),
         static_cast<float>(v + zSize + ySize));
    face({a, e, h, d}, static_cast<float>(u), static_cast<float>(v + zSize),
         static_cast<float>(u + zSize),
         static_cast<float>(v + zSize + ySize));
    face({f, e, a, b}, static_cast<float>(u + zSize), static_cast<float>(v),
         static_cast<float>(u + zSize + xSize), static_cast<float>(v + zSize));
    face({c, d, h, g}, static_cast<float>(u + zSize + xSize),
         static_cast<float>(v + zSize),
         static_cast<float>(u + zSize + xSize + xSize),
         static_cast<float>(v));
    face({b, a, d, c}, static_cast<float>(u + zSize),
         static_cast<float>(v + zSize),
         static_cast<float>(u + zSize + xSize),
         static_cast<float>(v + zSize + ySize));
    face({e, f, g, h}, static_cast<float>(u + zSize + xSize + zSize),
         static_cast<float>(v + zSize),
         static_cast<float>(u + zSize + xSize + zSize + xSize),
         static_cast<float>(v + zSize + ySize));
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

void transformItemVertices(std::vector<float>& vertices, std::size_t firstVertex,
                           const Mat4& matrix) {
    transformHandVertices(vertices, firstVertex, matrix);
}

struct HeldItemTextures {
    std::string top;
    std::string side;
    bool sprite = false;
    bool bed = false;
    std::string model;
};

HeldItemTextures heldItemTexturesFor(int itemId) {
    const inventory::ItemIcon icon = inventory::iconForItem(itemId);
    if (icon.bedModel) {
        return {icon.bedTexture, "", false, true, icon.blockModelName};
    }
    if (icon.blockCube) {
        return {icon.block.top, icon.block.xSide, false};
    }
    if (!icon.sprite.empty()) {
        return {icon.sprite, "", true};
    }
    return {};
}

// Java item space: baked item models span [0,1] on x/y (z=0 for sprites, [0,1]
// for block cubes) with the origin at the min corner. Display transforms are
// authored around that anchor.
void appendUnitItemQuad(std::vector<float>& vertices) {
    // Single face like Java's baked sprite quad — culling is off in this
    // pass, so a second coplanar winding would just double-draw the sprite.
    appendItemFace(vertices, {{{0,0,0},{1,0,0},{1,1,0},{0,1,0}}});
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

// Java TridentEntityModel (textures/entity/trident.png, 32x32) ported as
// item-space cuboids. BuiltinModelItemRenderer renders the model inside
// scale(1,-1,-1) after the -0.5 item centering; this port's item space
// drops the -0.5 like every other item, leaving the y/z-negated cuboid.
// Coordinates are Java model pixels -> blocks; UVs follow Java's Box
// polygon rects with v flipped for the bottom-up texture upload.
void appendTridentFace(std::vector<float>& vertices,
                       const std::array<Position, 4>& positions,
                       float u0, float u1, float v0, float v1,
                       float texSize = 32.0f) {
    const float us[4] = {u1, u0, u0, u1};
    const float vs[4] = {v0, v0, v1, v1};
    constexpr int order[6] = {0, 1, 2, 0, 2, 3};
    for (const int i : order) {
        appendVertex(vertices, positions[i], us[i] / texSize,
                     1.0f - vs[i] / texSize);
    }
}

void appendTridentBox(std::vector<float>& vertices,
                      float x0, float y0, float z0,
                      float x1, float y1, float z1,
                      float tu, float tv, float w, float h, float d,
                      float texSize = 32.0f) {
    const auto corner = [](float x, float y, float z) {
        return Position{x / 16.0f, -y / 16.0f, -z / 16.0f};
    };
    const Position a = corner(x0, y0, z0), b = corner(x1, y0, z0);
    const Position c = corner(x1, y1, z0), dd = corner(x0, y1, z0);
    const Position e = corner(x0, y0, z1), f = corner(x1, y0, z1);
    const Position g = corner(x1, y1, z1), hh = corner(x0, y1, z1);
    const float u = tu, v = tv;
    // Java Box polygon order/UV rects (ModelPart.addCuboid).
    appendTridentFace(vertices, {f, b, c, g},
                      u + d + w, u + d + w + d, v + d, v + d + h, texSize);
    appendTridentFace(vertices, {a, e, hh, dd},
                      u, u + d, v + d, v + d + h, texSize);
    appendTridentFace(vertices, {f, e, a, b},
                      u + d, u + d + w, v, v + d, texSize);
    appendTridentFace(vertices, {c, dd, hh, g},
                      u + d + w, u + d + 2.0f * w, v + d, v, texSize);
    appendTridentFace(vertices, {b, a, dd, c},
                      u + d, u + d + w, v + d, v + d + h, texSize);
    appendTridentFace(vertices, {e, f, g, hh},
                      u + d + w + d, u + d + w + d + w, v + d, v + d + h,
                      texSize);
}

void appendTridentModelVertices(std::vector<float>& vertices) {
    // TridentEntityModel: 1x31x1 shaft, 3x2x1 crossguard, two 1x4x1
    // prongs — all child parts sit at the origin pivot.
    appendTridentBox(vertices, -0.5f, -4.0f, -0.5f, 0.5f, 27.0f, 0.5f,
                     0.0f, 0.0f, 1.0f, 31.0f, 1.0f);
    appendTridentBox(vertices, -1.5f, 0.0f, -0.5f, 1.5f, 2.0f, 0.5f,
                     4.0f, 0.0f, 3.0f, 2.0f, 1.0f);
    appendTridentBox(vertices, -2.5f, -3.0f, -0.5f, -1.5f, 1.0f, 0.5f,
                     4.0f, 3.0f, 1.0f, 4.0f, 1.0f);
    // Mirrored prong: Java flips the winding only — same geometry.
    appendTridentBox(vertices, 1.5f, -3.0f, -0.5f, 2.5f, 1.0f, 0.5f,
                     4.0f, 3.0f, 1.0f, 4.0f, 1.0f);
}

constexpr const char* kTridentHeldTexture =
    "minecraft/textures/entity/trident.png";

// Java ShieldEntityModel (textures/entity/shield_base_nopattern.png,
// 64x64): a 12x22x1 board plus the 2x6x6 handle boss, both child parts at
// the origin pivot. BuiltinModelItemRenderer renders it under
// scale(1,-1,-1) like the trident.
void appendShieldModelVertices(std::vector<float>& vertices) {
    appendTridentBox(vertices, -6.0f, -11.0f, -2.0f, 6.0f, 11.0f, -1.0f,
                     0.0f, 0.0f, 12.0f, 22.0f, 1.0f, 64.0f);
    appendTridentBox(vertices, -1.0f, -3.0f, -1.0f, 1.0f, 3.0f, 5.0f,
                     26.0f, 0.0f, 2.0f, 6.0f, 6.0f, 64.0f);
}

constexpr const char* kShieldHeldTexture =
    "minecraft/textures/entity/shield_base_nopattern.png";

bool isTridentItem(int itemId) {
    const auto* def = inventory::ItemRegistry::byId(itemId);
    return def && def->identifier == "minecraft:trident";
}

bool isShieldItem(int itemId) {
    const auto* def = inventory::ItemRegistry::byId(itemId);
    return def && def->identifier == "minecraft:shield";
}

// Items rendered by Java's BuiltinModelItemRenderer as entity models rather
// than baked item geometry (trident cuboids, shield cuboids).
bool isBuiltinModelItem(int itemId) {
    return isTridentItem(itemId) || isShieldItem(itemId);
}

// Baked block-model geometry for held items (beds). Mirrors
// Renderer::addBlockModelItem's corner/UV mapping so first/third-person
// items match the inventory icon.
struct ItemModelUvAxes { int uAxis, vAxis; float uSign, vSign; };
constexpr ItemModelUvAxes kItemModelUvAxes[6] = {
    {0, 2,  1.0f,  1.0f},  // up
    {0, 2,  1.0f, -1.0f},  // down
    {2, 1,  1.0f,  1.0f},  // west
    {2, 1, -1.0f,  1.0f},  // east
    {0, 1, -1.0f,  1.0f},  // north
    {0, 1,  1.0f,  1.0f},  // south
};

float itemModelAxisParam(float value, float lo, float hi, float sign) {
    if (hi - lo < 1e-6f) return 0.0f;
    const float t = (value - lo) / (hi - lo);
    return sign < 0.0f ? 1.0f - t : t;
}

std::array<Position, 4> itemModelFaceCorners(
    float x0, float y0, float z0, float x1, float y1, float z1, int dir) {
    switch (dir) {
    case 0: return {{{x0,y1,z0}, {x0,y1,z1}, {x1,y1,z1}, {x1,y1,z0}}};
    case 1: return {{{x0,y0,z1}, {x0,y0,z0}, {x1,y0,z0}, {x1,y0,z1}}};
    case 2: return {{{x0,y0,z0}, {x0,y0,z1}, {x0,y1,z1}, {x0,y1,z0}}};
    case 3: return {{{x1,y0,z1}, {x1,y0,z0}, {x1,y1,z0}, {x1,y1,z1}}};
    case 4: return {{{x1,y0,z0}, {x0,y0,z0}, {x0,y1,z0}, {x1,y1,z0}}};
    default:return {{{x0,y0,z1}, {x1,y0,z1}, {x1,y1,z1}, {x0,y1,z1}}};
    }
}

void appendModelQuad(std::vector<float>& vertices,
                     const std::array<Position, 4>& positions,
                     const std::array<std::array<float, 2>, 4>& uvs) {
    constexpr int order[6] = {0, 1, 2, 0, 2, 3};
    for (const int i : order) {
        appendVertex(vertices, positions[i], uvs[i][0], uvs[i][1]);
    }
}

void appendBlockModelItemVertices(
    std::vector<float>& vertices, const render::BlockModelTextures& model) {
    for (const render::BlockModelElement& element : model.elements) {
        if (element.rotAxis >= 0) continue;
        const float lo[3] = {element.x0, element.y0, element.z0};
        const float hi[3] = {element.x1, element.y1, element.z1};
        for (int dir = 0; dir < 6; ++dir) {
            const auto& face = element.faces[dir];
            if (!face || face->texture.empty()) continue;
            const auto corners = itemModelFaceCorners(
                element.x0, element.y0, element.z0,
                element.x1, element.y1, element.z1, dir);
            const ItemModelUvAxes& axes = kItemModelUvAxes[dir];
            std::array<std::array<float, 2>, 4> uvs;
            for (int c = 0; c < 4; ++c) {
                const float pv[3] = {corners[c][0], corners[c][1], corners[c][2]};
                const float tU = itemModelAxisParam(pv[axes.uAxis],
                                                     lo[axes.uAxis], hi[axes.uAxis],
                                                     axes.uSign);
                const float tV = itemModelAxisParam(pv[axes.vAxis],
                                                     lo[axes.vAxis], hi[axes.vAxis],
                                                     axes.vSign);
                uvs[c] = {face->u0 + tU * (face->u1 - face->u0),
                          face->v0 + tV * (face->v1 - face->v0)};
            }
            appendModelQuad(vertices, corners, uvs);
        }
    }
}

std::vector<float> buildFirstPersonHandModel(float equipProgress, float swingProgress,
                                             bool rightArm, bool leftArm) {
    std::vector<float> vertices;
    for (int hand = 0; hand < 2; ++hand) {
        const bool leftHand = hand == 1;
        if (leftHand ? !leftArm : !rightArm) continue;
        const float side = leftHand ? -1.0f : 1.0f;
        const Mat4 pivot = matTranslate((leftHand ? 5.0f : -5.0f) * 0.0625f,
                                        2.0f * 0.0625f, 0.0f);
        const Mat4 total = matMultiply(firstPersonArmMatrix(side, equipProgress, swingProgress),
                                       pivot);
        appendArmInto(vertices, leftHand, total);
    }
    return vertices;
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

// Java ElytraEntityModel + ElytraFeatureRenderer. The model is ONE wing
// slab drawn twice: field_3365 (pivot +5px, unmirrored cuboid x -11..1)
// and field_3364 (pivot -5px, mirrored cuboid x -1..11, flipped winding +
// mirrored texture). Both occupy the same space at rest but rotate about
// opposite pivots, so the pair spreads into the elytra V. Pose angles are
// Java setAngles() radians; p blends rest->fly by dive angle
// (1 - pow(-vel.y/|vel|, 1.5)). Coordinates are converted Java->ours:
// x same, y = 24 - jy, z = -jz; cuboid coords are pivot-relative and the
// feature renderer's +0.125z translate becomes -0.125 in our space.
std::vector<float> buildElytraVertices(bool sneaking, bool gliding,
                                       float velY, float velMag) {
    std::vector<float> vertices;
    float pitch, yaw = 0.0f, roll, pivotDropPx = 0.0f;
    if (gliding) {
        float p = 1.0f;
        if (velY < 0.0f && velMag > 0.0f) {
            const double t = -static_cast<double>(velY) / velMag;
            p = 1.0f - static_cast<float>(std::pow(t, 1.5));
        }
        pitch = p * 0.34906584f + (1.0f - p) * 0.2617994f;
        roll = p * -1.5707964f + (1.0f - p) * -0.2617994f;
    } else if (sneaking) {
        pitch = 0.6981317f;
        roll = -0.7853982f;
        yaw = 0.08726646f;
        pivotDropPx = 3.0f;
    } else {
        pitch = 0.2617994f;
        roll = -0.2617994f;
    }
    constexpr float radToDeg = 57.29577951308232f;
    for (int side = 0; side < 2; ++side) {
        const bool mirrored = side == 0; // field_3364: pivotX -5, mirror
        // Java cuboid (pivot-relative px) -> our rel coords (dx,-dy,-dz),
        // already inflated by Java's +1 cuboid scale: x[-11,1] or
        // mirrored x[-1,11]; y[-21,1]; z[-3,1]. UV rect uses the raw
        // 10x20x2 dims; vDivisor 32 for the 64x32 elytra texture.
        const float bx0 = mirrored ? -1.0f : -11.0f;
        const float bx1 = mirrored ? 11.0f : 1.0f;
        const std::size_t first = vertices.size();
        appendMirroredArmBox(vertices, bx0, -21.0f, -3.0f, bx1, 1.0f, 1.0f,
                             22, 0, 10, 20, 2, mirrored,
                             1.0f, 1.0f, 1.0f, 32.0f);
        // Our-space rotation R = Rz(-roll)·Ry(-yaw)·Rx(pitch) conjugated
        // from Java's Rz(roll)·Ry(yaw)·Rx(pitch) by diag(1,-1,-1); the
        // mirrored part's Java angles are negated on yaw/roll.
        const float jRoll = mirrored ? roll : -roll;
        const float jYaw = mirrored ? yaw : -yaw;
        Mat4 m = matTranslate((mirrored ? -5.0f : 5.0f) / 16.0f,
                              (24.0f - pivotDropPx) / 16.0f, -0.125);
        m = matMultiply(m, matRotateZ(jRoll * radToDeg));
        m = matMultiply(m, matRotateY(jYaw * radToDeg));
        m = matMultiply(m, matRotateX(pitch * radToDeg));
        transformHandVertices(vertices, first, m);
    }
    return vertices;
}

// Armor layer boxes, mirroring Java's ArmorFeatureRenderer + BipedEntityModel:
// layer_1 pieces (head/chest/feet) inflate boxes by 0.5px, leggings (slot 3)
// use layer_2 and inflate by 1.0px. UVs match the 64x32 armor textures,
// which share the skin's layout. Limbs keep the walk swing; torso and arms
// get the sneak crouch; the head gets the small sneak offset — same rules
// as buildAnimatedPlayerModel.
std::vector<float> buildArmorVertices(const ArmorPieceView& piece,
                                      float limbAngle, float limbDistance,
                                      bool sneaking) {
    std::vector<float> out;
    if (piece.slot < 2 || piece.slot > 5 || piece.texture.empty()) return out;
    constexpr float pi = 3.14159265358979323846f;
    const float phase = limbAngle * 0.6662f;
    const float rightLegPitch = std::cos(phase + pi) * 1.4f * limbDistance;
    const float leftLegPitch = std::cos(phase) * 1.4f * limbDistance;
    const float rightArmPitch = std::cos(phase + pi) * limbDistance;
    const float leftArmPitch = std::cos(phase) * limbDistance;
    const float tr = piece.r, tg = piece.g, tb = piece.b;
    const float i = piece.slot == 3 ? 1.0f : 0.5f; // leggings inflate more

    auto box = [&](float x0, float y0, float z0, float x1, float y1, float z1,
                   int u, int v, int w, int h, int d,
                   float pivotY, float swingPitch, bool crouch, bool headPart) {
        const std::size_t first = out.size();
        // Armor layer textures are 64x32 (vs the 64x64 skin).
        appendBox(out, x0, y0, z0, x1, y1, z1, u, v, w, h, d, tr, tg, tb, 32.0f);
        if (swingPitch != 0.0f) rotatePart(out, first, 0.0f, pivotY, -swingPitch);
        if (crouch && sneaking) rotatePart(out, first, 0.0f, 1.5f, 0.5f);
        if (headPart && sneaking) {
            for (std::size_t k = first; k < out.size(); k += 8) {
                out[k + 1] -= 0.04f;
                out[k + 2] += 0.08f;
            }
        }
    };

    constexpr float hipY = 20.0f / 16.0f;
    constexpr float shoulderY = 30.0f / 16.0f;
    constexpr float rightHipX = -1.9f / 16.0f;
    constexpr float leftHipX = 1.9f / 16.0f;
    constexpr float rightShoulderX = -5.0f / 16.0f;
    constexpr float leftShoulderX = 5.0f / 16.0f;

    if (piece.slot == 5) { // HEAD: skin head + outer helmet shell
        box(-4 - i, 24 - i, -4 - i, 4 + i, 32 + i, 4 + i,
            0, 0, 8, 8, 8, 0.0f, 0.0f, false, true);
        const float hi = i + 0.5f;
        box(-4 - hi, 24 - hi, -4 - hi, 4 + hi, 32 + hi, 4 + hi,
            32, 0, 8, 8, 8, 0.0f, 0.0f, false, true);
    } else {
        if (piece.slot == 4 || piece.slot == 3) { // CHEST/LEGS: torso
            box(-4 - i, 12 - i, -2 - i, 4 + i, 24 + i, 2 + i,
                16, 16, 8, 12, 4, 0.0f, 0.0f, true, false);
        }
        if (piece.slot == 4) { // CHEST: both arms
            box(-8 - i, 12 - i, -2 - i, -4 + i, 24 + i, 2 + i,
                40, 16, 4, 12, 4, shoulderY, rightArmPitch, true, false);
            box(4 - i, 12 - i, -2 - i, 8 + i, 24 + i, 2 + i,
                40, 16, 4, 12, 4, shoulderY, leftArmPitch, true, false);
        }
        if (piece.slot == 3 || piece.slot == 2) { // LEGS/FEET: both legs
            box(-4 - i, -i, -2 - i, i, 12 + i, 2 + i,
                0, 16, 4, 12, 4, hipY, rightLegPitch, false, false);
            box(-i, -i, -2 - i, 4 + i, 12 + i, 2 + i,
                0, 16, 4, 12, 4, hipY, leftLegPitch, false, false);
        }
    }
    return out;
}

void transformModelToWorld(std::vector<float>& vertices, double x, double y, double z,
                            float yaw, double camX, double camY, double camZ) {
    constexpr float pi = 3.14159265358979323846f;
    const float radians = yaw * pi / 180.0f;
    const float cosine = std::cos(radians);
    const float sine = std::sin(radians);
    // Bake camera-relative positions (double math) so the translation-free
    // viewProjection keeps sub-block precision at world coords ~1e6.
    const double rx = x - camX, ry = y - camY, rz = z - camZ;
    for (std::size_t index = 0; index < vertices.size(); index += 8) {
        const double localX = vertices[index];
        const double localY = vertices[index + 1];
        const double localZ = vertices[index + 2];
        vertices[index] = static_cast<float>(
            rx + localX * cosine - localZ * sine);
        vertices[index + 1] = static_cast<float>(ry + localY);
        vertices[index + 2] = static_cast<float>(
            rz + localX * sine + localZ * cosine);
    }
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
uniform float hurtFlash;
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
uniform float hurtFlash;
out vec4 fragmentColor;
void main() {
    vec4 texel = texture(blockTexture, uv);
    if (texel.a < 0.1) discard;
    // Java LivingEntityRenderer hurt overlay: red tint at 30% while
    // hurtTime > 0 (same mix as PassiveAnimalRenderer).
    texel.rgb = mix(texel.rgb, vec3(1.0, 0.0, 0.0), 0.3 * hurtFlash);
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
                                  double camX, double camY, double camZ,
                                  float limbAngle, float limbDistance, bool sneaking,
                                  const std::string& skinTexture,
                                  const std::array<ArmorPieceView, 4>& armor,
                                  int mainHandItem, int offHandItem,
                                  float headYaw, float headPitch,
                                  float hurtFlash, bool fullDetail,
                                  bool gliding, bool elytra,
                                  float velY, float velMag) {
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
    // Java LivingEntityRenderer: head turns by (headYaw - bodyYaw) and nods
    // by pitch, independently of the body. Head + hat layer = first 576
    // floats of the model vertex buffer (2 boxes x 288 floats).
    if (headYaw != 0.0f || headPitch != 0.0f) {
        float netHeadYaw = headYaw - yaw;
        while (netHeadYaw > 180.0f) netHeadYaw -= 360.0f;
        while (netHeadYaw < -180.0f) netHeadYaw += 360.0f;
        rotateHeadVertices(vertices, 0, 576, netHeadYaw, headPitch);
    }
    if (gliding) {
        // Java EntityPose.FALL_FLYING: the whole body lies prone — rotate
        // every model vertex ~83° forward around the hip pivot. Applied
        // after the head look-rotation so the head keeps its relative
        // pitch/yaw inside the prone silhouette.
        constexpr float pivotY = 0.9f;
        const float glideAngle = 1.45f;
        const float glideCos = std::cos(glideAngle);
        const float glideSin = std::sin(glideAngle);
        for (std::size_t index = 0; index < vertices.size(); index += 8) {
            const float relativeY = vertices[index + 1] - pivotY;
            const float localZ = vertices[index + 2];
            vertices[index + 1] = pivotY + relativeY * glideCos - localZ * glideSin;
            vertices[index + 2] = relativeY * glideSin + localZ * glideCos;
        }
    }
    transformModelToWorld(vertices, x, y, z, yaw, camX, camY, camZ);

    program_->use();
    program_->setUniform("blockTexture", 0);
    program_->setUniform("hurtFlash", hurtFlash);
    program_->setUniformMatrix4("viewProjection", viewProjection.data());
    // skinTexture is an absolute path to a downloaded skin PNG; empty falls
    // back to the bundled steve.png.
    const std::string& skin = skinTexture.empty()
        ? "minecraft/textures/entity/steve.png" : skinTexture;

    // Group every textured pass (skin, armor pieces, held items) by texture:
    // armor sets and matching held items share textures, so a crowded scene
    // goes from ~9 buffer uploads + draws per player to ~2-4.
    struct Pass {
        std::string texture;
        std::vector<float> verts;
        bool required; // skin loads unguarded like before
    };
    std::vector<Pass> passes;
    const auto addPass = [&passes](const std::string& texture,
                                   std::vector<float>&& verts, bool required) {
        if (verts.empty() || texture.empty()) return;
        for (auto& pass : passes) {
            if (pass.texture == texture && pass.required == required) {
                pass.verts.insert(pass.verts.end(),
                                  std::make_move_iterator(verts.begin()),
                                  std::make_move_iterator(verts.end()));
                return;
            }
        }
        passes.push_back({texture, std::move(verts), required});
    };
    addPass(skin, std::move(vertices), true);

    if (fullDetail) {
        // Armor layers (Java ArmorFeatureRenderer): each equipped piece is a
        // separate textured pass over the inflated armor-model boxes.
        for (const auto& piece : armor) {
            if (piece.texture.empty() || piece.slot < 0) continue;
            std::vector<float> armorVertices =
                buildArmorVertices(piece, limbAngle, limbDistance, sneaking);
            if (armorVertices.empty()) continue;
            // Helmet/head-layer armor is part of the head model in Java and
            // turns with it (first two boxes = head + hat shell, 576 floats).
            if (piece.slot == 5 && (headYaw != 0.0f || headPitch != 0.0f)) {
                float netHeadYaw = headYaw - yaw;
                while (netHeadYaw > 180.0f) netHeadYaw -= 360.0f;
                while (netHeadYaw < -180.0f) netHeadYaw += 360.0f;
                rotateHeadVertices(armorVertices, 0, 576, netHeadYaw, headPitch);
            }
            if (gliding) {
                // Same FALL_FLYING prone rotation as the skin pass.
                constexpr float pivotY = 0.9f;
                const float glideAngle = 1.45f;
                const float glideCos = std::cos(glideAngle);
                const float glideSin = std::sin(glideAngle);
                for (std::size_t index = 0; index < armorVertices.size();
                     index += 8) {
                    const float relativeY = armorVertices[index + 1] - pivotY;
                    const float localZ = armorVertices[index + 2];
                    armorVertices[index + 1] =
                        pivotY + relativeY * glideCos - localZ * glideSin;
                    armorVertices[index + 2] =
                        relativeY * glideSin + localZ * glideCos;
                }
            }
            transformModelToWorld(armorVertices, x, y, z, yaw, camX, camY, camZ);
            addPass(piece.texture, std::move(armorVertices), false);
        }

        // Elytra wings (Java ElytraFeatureRenderer): rendered whenever the
        // chest slot holds an elytra — gliding or not. Wing pose angles are
        // baked in buildElytraVertices; the body crouch and FALL_FLYING
        // prone rotations then apply exactly like the skin pass so the
        // wings stay glued to the back.
        if (elytra) {
            std::vector<float> elytraVertices =
                buildElytraVertices(sneaking, gliding, velY, velMag);
            if (sneaking) {
                constexpr float crouchAngle = 0.5f;
                constexpr float pivotY = 1.5f;
                const float cosineCrouch = std::cos(crouchAngle);
                const float sineCrouch = std::sin(crouchAngle);
                for (std::size_t index = 0; index < elytraVertices.size();
                     index += 8) {
                    const float relativeY = elytraVertices[index + 1] - pivotY;
                    const float localZ = elytraVertices[index + 2];
                    elytraVertices[index + 1] =
                        pivotY + relativeY * cosineCrouch - localZ * sineCrouch;
                    elytraVertices[index + 2] =
                        relativeY * sineCrouch + localZ * cosineCrouch;
                }
            }
            if (gliding) {
                constexpr float pivotY = 0.9f;
                const float glideAngle = 1.45f;
                const float glideCos = std::cos(glideAngle);
                const float glideSin = std::sin(glideAngle);
                for (std::size_t index = 0; index < elytraVertices.size();
                     index += 8) {
                    const float relativeY = elytraVertices[index + 1] - pivotY;
                    const float localZ = elytraVertices[index + 2];
                    elytraVertices[index + 1] =
                        pivotY + relativeY * glideCos - localZ * glideSin;
                    elytraVertices[index + 2] =
                        relativeY * glideSin + localZ * glideCos;
                }
            }
            transformModelToWorld(elytraVertices, x, y, z, yaw,
                                  camX, camY, camZ);
            addPass("minecraft/textures/entity/elytra.png",
                    std::move(elytraVertices), false);
        }

        // Held items (Java HeldItemFeatureRenderer + ItemRenderer): after
        // the arm swing the item gets rotateX(-90) * rotateY(180) *
        // translate(±1/16, 0.125, -0.625), then the model JSON's
        // display.thirdperson_* transform (ModelTransformation.applyGl) and
        // finally translate(-0.5,-0.5,-0.5) which centers the [0,1] baked
        // item model (ItemRenderer.renderItemAndGlow). Sneaking drops the
        // item by 0.2 first. The tail maps item space -> arm space. Our
        // model space mirrors Java's in Y about the neck line (y = 1.5),
        // but our shoulder pivot sits 0.5 blocks higher than Java's mapped
        // pivot, so arm-frame coords map as q' = (x, -y, z) + (0, -0.5, 0).
        auto drawHeldItem = [&](int itemId, bool leftHand) {
            const HeldItemTextures texturesFor = heldItemTexturesFor(itemId);
            const bool builtinModel = isBuiltinModelItem(itemId);
            if (!builtinModel && texturesFor.top.empty() && texturesFor.side.empty())
                return;
            item::Item* useItem = inventory::ItemRegistry::itemForId(itemId);
            const int useHand = ::client::StatusEffects::useHand();
            const int useTicksLeft = ::client::StatusEffects::useTicksLeft();
            const int maxUse = useItem ? useItem->getMaxUseTime() : 0;
            const bool inUse = useHand == (leftHand ? 1 : 0) &&
                               useTicksLeft > 0 && useItem && maxUse > 0;
            const inventory::ItemDisplayTransform xf =
                inventory::heldItemDisplayTransform(itemId, leftHand, true,
                                                   inUse);
            Mat4 display = matTranslate(0.0f, 0.0f, 0.0f);
            if (xf.valid) {
                float tx = xf.translation[0], ty = xf.translation[1], tz = xf.translation[2];
                float rx = xf.rotation[0], ry = xf.rotation[1], rz = xf.rotation[2];
                if (leftHand) {
                    tx = -tx;
                    ry = -ry;
                    rz = -rz;
                }
                display = matTranslate(tx / 16.0f, ty / 16.0f, tz / 16.0f);
                const Mat4 rotation = matMultiply(
                    matMultiply(matRotateX(rx), matRotateY(ry)), matRotateZ(rz));
                display = matMultiply(display, rotation);
                display = matMultiply(display,
                                      matScale(xf.scale[0], xf.scale[1], xf.scale[2]));
            }
            // Java op order (each post-multiplied op applies earlier to the
            // vertex): sneak translate, Rx(-90), Ry(180), hand offset,
            // display transform, then the -0.5 item-model centering.
            Mat4 tail = matTranslate(0.0f, 0.0f, 0.0f);
            if (sneaking) tail = matMultiply(tail, matTranslate(0.0f, 0.2f, 0.0f));
            tail = matMultiply(tail, matRotateX(-90.0f));
            tail = matMultiply(tail, matRotateY(180.0f));
            tail = matMultiply(tail,
                matTranslate(leftHand ? -1.0f / 16.0f : 1.0f / 16.0f, 0.125f, -0.625f));
            tail = matMultiply(tail, display);
            tail = matMultiply(tail, matTranslate(-0.5f, -0.5f, -0.5f));
            const Mat4 mirror = matMultiply(matTranslate(0.0f, -0.5f, 0.0f),
                                            matScale(1.0f, -1.0f, 1.0f));
            tail = matMultiply(mirror, tail);
            // Arm-swing angle matches buildAnimatedPlayerModel: rotatePart
            // is called with -swingPitch (radians); matRotateX takes degrees.
            constexpr float pi = 3.14159265358979323846f;
            const float phase = limbAngle * 0.6662f;
            const float armPitch = leftHand
                ? std::cos(phase) * limbDistance
                : std::cos(phase + pi) * limbDistance;
            const float thetaDeg = -armPitch * 180.0f / pi;
            const float shoulderX = (leftHand ? 5.0f : -5.0f) / 16.0f;
            const float shoulderY = 30.0f / 16.0f;
            Mat4 total = matTranslate(shoulderX, shoulderY, 0.0f);
            total = matMultiply(total, matRotateX(thetaDeg));
            total = matMultiply(total, tail);

            auto drawItemPass = [&](std::vector<float>& verts, const std::string& tex) {
                if (verts.empty() || tex.empty()) return;
                transformItemVertices(verts, 0, total);
                transformModelToWorld(verts, x, y, z, yaw, camX, camY, camZ);
                addPass(tex, std::move(verts), false);
            };
            if (isTridentItem(itemId)) {
                // Java BuiltinModelItemRenderer: trident renders the
                // TridentEntityModel cuboid in third person too.
                std::vector<float> trident;
                appendTridentModelVertices(trident);
                drawItemPass(trident, kTridentHeldTexture);
                return;
            }
            if (isShieldItem(itemId)) {
                // Java BuiltinModelItemRenderer: shield renders the
                // ShieldEntityModel cuboids in third person too.
                std::vector<float> shield;
                appendShieldModelVertices(shield);
                drawItemPass(shield, kShieldHeldTexture);
                return;
            }
            if (texturesFor.sprite) {
                std::vector<float> quad;
                appendUnitItemQuad(quad);
                drawItemPass(quad, texturesFor.top);
                return;
            }
            if (texturesFor.bed && !texturesFor.model.empty()) {
                std::vector<float> bed;
                appendBlockModelItemVertices(
                    bed, render::BlockModelResolver::forBlock(texturesFor.model));
                drawItemPass(bed, texturesFor.top);
                return;
            }
            std::vector<float> caps, sides;
            appendUnitItemCube(caps, sides);
            drawItemPass(sides, texturesFor.side);
            drawItemPass(caps, texturesFor.top);
        };
        if (mainHandItem != 0) drawHeldItem(mainHandItem, false);
        if (offHandItem != 0) drawHeldItem(offHandItem, true);
    }

    if (passes.empty()) {
        glBindVertexArray(0);
        return;
    }

    glBindVertexArray(static_cast<GLuint>(vertexArray_));
    glBindBuffer(GL_ARRAY_BUFFER, static_cast<GLuint>(vertexBuffer_));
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
    for (auto& pass : passes) {
        if (pass.required) {
            if (!textures_->getTexture(pass.texture))
                textures_->loadTexture(pass.texture);
        } else {
            if (!textures_->getTexture(pass.texture)) {
                if (failedTextures_.count(pass.texture)) continue;
                try {
                    textures_->loadTexture(pass.texture);
                } catch (...) {
                    failedTextures_.insert(pass.texture);
                    continue;
                }
            }
        }
        textures_->bindTexture(pass.texture);
        glBufferData(GL_ARRAY_BUFFER,
                     static_cast<GLsizeiptr>(pass.verts.size() * sizeof(float)),
                     pass.verts.data(), GL_STREAM_DRAW);
        glDrawArrays(GL_TRIANGLES, 0, static_cast<GLsizei>(pass.verts.size() / 8));
    }
    glDisable(GL_BLEND);
    glBindVertexArray(0);
}

void PlayerEntityRenderer::renderFirstPersonHand(const Camera::Matrix4& projection,
                                                 int mainHandItem, int offHandItem,
                                                 float swingProgress) {
    if (!program_ || !textures_) return;
    ensureGpuResources();

    // Java HeldItemRenderer.renderFirstPersonItem: the first-person arm is
    // only drawn for an EMPTY hand (renderArmHoldingItem) — a held item
    // renders on its own, and an invisible player shows no arms at all.
    const bool selfInvisible =
        ::client::StatusEffects::has(effect::Id::INVISIBILITY);
    const std::vector<float> vertices = buildFirstPersonHandModel(
        0.0f, swingProgress,
        !selfInvisible && mainHandItem == 0,
        !selfInvisible && offHandItem == 0);

    program_->use();
    program_->setUniform("blockTexture", 0);
    // The first-person hand is not part of the hurt overlay in Java.
    program_->setUniform("hurtFlash", 0.0f);
    program_->setUniformMatrix4("viewProjection", projection.data());

    auto drawVertices = [&](const std::vector<float>& verts, const char* texture,
                            bool depthTest) {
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
        if (depthTest) glEnable(GL_DEPTH_TEST);
        else           glDisable(GL_DEPTH_TEST);
        glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        glDrawArrays(GL_TRIANGLES, 0, static_cast<GLsizei>(verts.size() / 8));
        glDisable(GL_BLEND);
        glBindVertexArray(0);
    };

    drawVertices(vertices, "minecraft/textures/entity/steve.png", true);

    auto drawHeldItem = [&](int itemId, bool leftHand) {
        const HeldItemTextures texturesFor = heldItemTexturesFor(itemId);
        const bool builtinModel = isBuiltinModelItem(itemId);
        if (!builtinModel && texturesFor.top.empty() && texturesFor.side.empty())
            return;
        item::Item* useItem = inventory::ItemRegistry::itemForId(itemId);
        const int useHand = ::client::StatusEffects::useHand();
        const int useTicksLeft = ::client::StatusEffects::useTicksLeft();
        const int maxUse = useItem ? useItem->getMaxUseTime() : 0;
        const bool inUse = useHand == (leftHand ? 1 : 0) &&
                           useTicksLeft > 0 && useItem && maxUse > 0;
        const util::UseAction useAction =
            inUse ? useItem->getUseAction() : util::UseAction::NONE;
        // Position the item with the model JSON's display.firstperson_*
        // transform (ModelTransformation.applyGl: translate, XYZ-euler
        // rotate, scale; leftyFlip negates x translation and y/z rotation).
        // heldItemDisplayTransform resolves the trident's builtin/entity
        // trident_in_hand/trident_throwing models like Java's
        // ItemRenderer.getHeldItemModel.
        const inventory::ItemDisplayTransform xf =
            inventory::heldItemDisplayTransform(itemId, leftHand, false, inUse);
        // Java ItemRenderer.renderItem: ModelTransformation.applyGl
        // (translate, XYZ-euler rotate, scale; leftHanded negates x
        // translation and y/z rotation) then renderItemAndGlow's
        // translate(-0.5,-0.5,-0.5) ahead of the baked [0,1] item
        // geometry. A missing display transform is Transformation.IDENTITY.
        Mat4 local = matTranslate(-0.5f, -0.5f, -0.5f);
        if (xf.valid) {
            float tx = xf.translation[0], ty = xf.translation[1], tz = xf.translation[2];
            float rx = xf.rotation[0], ry = xf.rotation[1], rz = xf.rotation[2];
            if (leftHand) {
                tx = -tx;
                ry = -ry;
                rz = -rz;
            }
            Mat4 display = matTranslate(tx / 16.0f, ty / 16.0f, tz / 16.0f);
            const Mat4 rotation = matMultiply(
                matMultiply(matRotateX(rx), matRotateY(ry)), matRotateZ(rz));
            display = matMultiply(display, rotation);
            display = matMultiply(display,
                                  matScale(xf.scale[0], xf.scale[1], xf.scale[2]));
            local = matMultiply(display, local);
        }
        // Java HeldItemRenderer.renderFirstPersonItem use-action
        // transforms. EAT/DRINK ops are outermost like Java's call order
        // (applyEatOrDrinkTransformation before applyHandOffset); BOW and
        // SPEAR ops sit between the hand matrix and the display transform
        // (applyHandOffset before the use ops), matching Java's nesting.
        Mat4 useTransform{};
        bool useOpsInner = false;
        {
            constexpr float pi = 3.14159265358979323846f;
            if (inUse &&
                (useAction == util::UseAction::EAT ||
                 useAction == util::UseAction::DRINK)) {
                const float f = static_cast<float>(useTicksLeft);
                const float g = f / static_cast<float>(maxUse);
                const float side = leftHand ? -1.0f : 1.0f;
                float bobY = 0.0f;
                if (g < 0.8f) {
                    bobY = std::abs(std::cos(f / 4.0f * pi) * 0.1f);
                }
                const float h = 1.0f - std::pow(g, 27.0f);
                useTransform = matTranslate(0.0f, bobY, 0.0f);
                useTransform = matMultiply(useTransform,
                    matTranslate(h * 0.6f * side, h * -0.5f, 0.0f));
                useTransform = matMultiply(useTransform,
                    matRotateY(side * h * 90.0f));
                useTransform = matMultiply(useTransform,
                    matRotateX(h * 10.0f));
                useTransform = matMultiply(useTransform,
                    matRotateZ(side * h * 30.0f));
            } else if (inUse && useAction == util::UseAction::BOW) {
                // Java BOW: aim pose + pull progress g = ease(n/20).
                const float m = leftHand ? -1.0f : 1.0f;
                const float n = static_cast<float>(maxUse) -
                                static_cast<float>(useTicksLeft) - 1.0f;
                useTransform = matTranslate(m * -0.2785682f, 0.18344387f,
                                            0.15731531f);
                useTransform = matMultiply(useTransform, matRotateX(-13.935f));
                useTransform = matMultiply(useTransform, matRotateY(m * 35.3f));
                useTransform = matMultiply(useTransform, matRotateZ(m * -9.785f));
                float g = n / 20.0f;
                g = (g * g + g * 2.0f) / 3.0f;
                if (g > 1.0f) g = 1.0f;
                if (g > 0.1f) {
                    const float h = std::sin((n - 0.1f) * 1.3f);
                    const float k = h * (g - 0.1f);
                    useTransform = matMultiply(useTransform,
                        matTranslate(0.0f, k * 0.004f, 0.0f));
                }
                useTransform = matMultiply(useTransform,
                    matTranslate(0.0f, 0.0f, g * 0.04f));
                useTransform = matMultiply(useTransform,
                    matScale(1.0f, 1.0f, 1.0f + g * 0.2f));
                useTransform = matMultiply(useTransform, matRotateY(-m * 45.0f));
                useOpsInner = true;
            } else if (inUse && useAction == util::UseAction::SPEAR) {
                // Java SPEAR (trident charge): same aim pose, g = n/10.
                const float m = leftHand ? -1.0f : 1.0f;
                const float n = static_cast<float>(maxUse) -
                                static_cast<float>(useTicksLeft) - 1.0f;
                useTransform = matTranslate(m * -0.5f, 0.7f, 0.1f);
                useTransform = matMultiply(useTransform, matRotateX(-55.0f));
                useTransform = matMultiply(useTransform, matRotateY(m * 35.3f));
                useTransform = matMultiply(useTransform, matRotateZ(m * -9.785f));
                float g = n / 10.0f;
                if (g > 1.0f) g = 1.0f;
                if (g > 0.1f) {
                    const float h = std::sin((n - 0.1f) * 1.3f);
                    const float k = h * (g - 0.1f);
                    useTransform = matMultiply(useTransform,
                        matTranslate(0.0f, k * 0.004f, 0.0f));
                }
                useTransform = matMultiply(useTransform,
                    matTranslate(0.0f, 0.0f, g * 0.2f));
                useTransform = matMultiply(useTransform,
                    matScale(1.0f, 1.0f, 1.0f + g * 0.2f));
                useTransform = matMultiply(useTransform, matRotateY(-m * 45.0f));
                useOpsInner = true;
            } else {
                useTransform = matTranslate(0.0f, 0.0f, 0.0f);
            }
        }
        // Java HeldItemRenderer.renderFirstPersonItem: the item is NOT
        // parented to the arm bone — it lives in hand space. Idle applies
        // the swing translate, applyHandOffset and method_3217 rotations;
        // while a use action is active only applyHandOffset applies (the
        // use ops above slot between it and the display transform, and
        // EAT/DRINK ops stay outermost like Java's call order).
        const float side = leftHand ? -1.0f : 1.0f;
        const Mat4 handOffset =
            matTranslate(side * 0.56f, -0.52f, -0.72f);
        Mat4 handMatrix = handOffset;
        if (!inUse) {
            constexpr float pi = 3.14159265358979323846f;
            const float f = swingProgress;
            const float i = std::sqrt(f);
            const float o = -0.4f * std::sin(i * pi);
            const float n = 0.2f * std::sin(i * pi * 2.0f);
            const float g = -0.2f * std::sin(f * pi);
            const Mat4 swingTranslate = matTranslate(side * o, n, g);
            // method_3217: the equip/swing rotation set.
            const float g2 = std::sin(f * f * pi);
            const float h2 = std::sin(i * pi);
            Mat4 method3217 = matRotateY(side * (45.0f + g2 * -20.0f));
            method3217 = matMultiply(method3217, matRotateZ(side * h2 * -20.0f));
            method3217 = matMultiply(method3217, matRotateX(h2 * -80.0f));
            method3217 = matMultiply(method3217, matRotateY(side * -45.0f));
            handMatrix = matMultiply(swingTranslate,
                                     matMultiply(handOffset, method3217));
        }
        const Mat4 total = useOpsInner
            ? matMultiply(handMatrix, matMultiply(useTransform, local))
            : matMultiply(matMultiply(useTransform, handMatrix), local);
        if (isTridentItem(itemId)) {
            // Java BuiltinModelItemRenderer: trident renders the
            // TridentEntityModel cuboid, not the flat item sprite.
            std::vector<float> trident;
            appendTridentModelVertices(trident);
            transformItemVertices(trident, 0, total);
            drawVertices(trident, kTridentHeldTexture, false);
            return;
        }
        if (isShieldItem(itemId)) {
            // Java BuiltinModelItemRenderer: shield renders the
            // ShieldEntityModel cuboids, not the flat item sprite.
            std::vector<float> shield;
            appendShieldModelVertices(shield);
            transformItemVertices(shield, 0, total);
            drawVertices(shield, kShieldHeldTexture, false);
            return;
        }
        if (texturesFor.sprite) {
            // Java bow "pull"/"pulling" predicates swap the sprite for
            // bow_pulling_0/1/2 as the draw progresses.
            std::string spriteTexture = texturesFor.top;
            if (useAction == util::UseAction::BOW && inUse) {
                const float pull =
                    static_cast<float>(maxUse - useTicksLeft) / 20.0f;
                const int stage = pull >= 0.9f ? 2 : (pull >= 0.65f ? 1 : 0);
                spriteTexture = "minecraft/textures/item/bow_pulling_" +
                                std::to_string(stage) + ".png";
            }
            std::vector<float> quad;
            appendUnitItemQuad(quad);
            transformItemVertices(quad, 0, total);
            // Held items draw after the hand with depth testing off so the
            // fist never occludes them (Java renders item+arm as one pass).
            drawVertices(quad, spriteTexture.c_str(), false);
            return;
        }
        if (texturesFor.bed && !texturesFor.model.empty()) {
            std::vector<float> bed;
            appendBlockModelItemVertices(
                bed, render::BlockModelResolver::forBlock(texturesFor.model));
            transformItemVertices(bed, 0, total);
            drawVertices(bed, texturesFor.top.c_str(), false);
            return;
        }
        std::vector<float> caps;
        std::vector<float> sides;
        appendUnitItemCube(caps, sides);
        transformItemVertices(caps, 0, total);
        transformItemVertices(sides, 0, total);
        drawVertices(sides, texturesFor.side.c_str(), false);
        drawVertices(caps, texturesFor.top.c_str(), false);
    };

    if (mainHandItem != 0) drawHeldItem(mainHandItem, false);
    if (offHandItem != 0) drawHeldItem(offHandItem, true);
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
