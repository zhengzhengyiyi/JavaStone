#include "render/ItemEntityRenderer.h"

#include "entity/ItemEntity.h"
#include "inventory/ItemRegistry.h"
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
#include <cstdint>
#include <map>
#include <random>
#include <tuple>
#include <unordered_map>
#include <vector>

namespace Render {
namespace {

// Per-vertex: corner(-1..1), uv, world center, basisRight, basisUp, tint.
// world = center + basisRight*corner.x + basisUp*corner.y — any planar
// quad fits this basis, so baked block-model faces reuse the same path.
constexpr int kFloatsPerVertex = 16;

constexpr const char* VERTEX_SHADER = R"glsl(#version 330 core
layout (location = 0) in vec2 corner;
layout (location = 1) in vec2 texCoordIn;
layout (location = 2) in vec3 center;
layout (location = 3) in vec3 basisRight;
layout (location = 4) in vec3 basisUp;
layout (location = 5) in vec3 tintIn;
uniform mat4 viewProjection;
out vec2 texCoord;
out vec3 tint;
void main() {
    vec3 world = center + basisRight * corner.x + basisUp * corner.y;
    gl_Position = viewProjection * vec4(world, 1.0);
    texCoord = texCoordIn;
    tint = tintIn;
}
)glsl";

constexpr const char* FRAGMENT_SHADER = R"glsl(#version 330 core
in vec2 texCoord;
in vec3 tint;
uniform sampler2D itemTexture;
out vec4 fragmentColor;
void main() {
    vec4 texel = texture(itemTexture, texCoord);
    if (texel.a < 0.1) discard;
    fragmentColor = vec4(texel.rgb * tint, texel.a);
}
)glsl";

// Java ItemEntityRenderer.getModelCount: large stacks render as a
// cluster of up to 5 sprites/cubes.
int renderAmount(int count) {
    if (count > 48) return 5;
    if (count > 32) return 4;
    if (count > 16) return 3;
    if (count > 1) return 2;
    return 1;
}

// Per-entity bob phase — Java's heightOffset is a per-entity random in
// [0, 2pi); derive a deterministic one from the entity id.
double heightOffset(int entityId) {
    const std::uint32_t h =
        static_cast<std::uint32_t>(entityId) * 2654435761u;
    return static_cast<double>(h % 6283u) / 1000.0;
}

// Java hover: sin((age + partial)/10 + heightOffset) * 0.1 + 0.1.
double hoverOffset(const entity::ItemEntity* item) {
    return std::sin(item->getItemAge() / 10.0 +
                    heightOffset(item->getId())) * 0.1 + 0.1;
}

// Deterministic per-copy jitter like Java's Random offsets (±0.15).
void copyJitter(int entityId, int copy, double& jx, double& jy, double& jz) {
    std::mt19937 rng(static_cast<std::uint32_t>(entityId * 31 + copy));
    std::uniform_real_distribution<double> dist(-0.15, 0.15);
    jx = dist(rng); jy = dist(rng); jz = dist(rng);
}

struct CubeKey {
    std::string top, xSide, zSide;
    bool operator<(const CubeKey& o) const {
        return std::tie(top, xSide, zSide) <
               std::tie(o.top, o.xSide, o.zSide);
    }
};

// One cube face: base offset (pre-rotation), two tangent axes and the
// texture bucket (0 = top, 1 = xSide, 2 = zSide).
struct CubeFace {
    std::array<double, 3> off;
    std::array<double, 3> t1;
    std::array<double, 3> t2;
    int textureBucket;
};

constexpr double kHalf = 0.21; // ~0.42-block items, slightly under Java's 0.5.

const CubeFace kCubeFaces[6] = {
    // +Y top
    {{{0, kHalf, 0}}, {{1, 0, 0}}, {{0, 0, -1}}, 0},
    // -Y bottom (side texture — Java's bottom face approximates to side)
    {{{0, -kHalf, 0}}, {{1, 0, 0}}, {{0, 0, 1}}, 1},
    // +X / -X sides
    {{{kHalf, 0, 0}}, {{0, 0, 1}}, {{0, 1, 0}}, 1},
    {{{-kHalf, 0, 0}}, {{0, 0, -1}}, {{0, 1, 0}}, 1},
    // +Z / -Z sides
    {{{0, 0, kHalf}}, {{1, 0, 0}}, {{0, 1, 0}}, 2},
    {{{0, 0, -kHalf}}, {{-1, 0, 0}}, {{0, 1, 0}}, 2},
};

// Rotate a vector around world-Y by angle (Java's item spin).
void rotateY(const std::array<double, 3>& in, double angle,
             std::array<double, 3>& out) {
    const double c = std::cos(angle), s = std::sin(angle);
    out[0] = in[0] * c + in[2] * s;
    out[1] = in[1];
    out[2] = -in[0] * s + in[2] * c;
}

void emitVertex(std::vector<float>& verts, float cornerX, float cornerY,
                float u, float v, double cx, double cy, double cz,
                const double right[3], const double up[3],
                float tr, float tg, float tb) {
    verts.push_back(cornerX);
    verts.push_back(cornerY);
    verts.push_back(u);
    verts.push_back(v);
    verts.push_back(static_cast<float>(cx));
    verts.push_back(static_cast<float>(cy));
    verts.push_back(static_cast<float>(cz));
    for (int i = 0; i < 3; ++i) verts.push_back(static_cast<float>(right[i]));
    for (int i = 0; i < 3; ++i) verts.push_back(static_cast<float>(up[i]));
    verts.push_back(tr);
    verts.push_back(tg);
    verts.push_back(tb);
}

constexpr int kCornerIndex[6] = {0, 1, 2, 0, 2, 3};
constexpr float kCorners[4][2] = {{-1, -1}, {1, -1}, {1, 1}, {-1, 1}};
constexpr float kUvs[4][2] = {{0, 1}, {1, 1}, {1, 0}, {0, 0}};

// Flat sprite quad (camera-facing, like Java's non-depth branch).
void emitBillboard(std::vector<float>& verts, double cx, double cy, double cz,
                   const double right[3], const double up[3],
                   float tr = 1.0f, float tg = 1.0f, float tb = 1.0f) {
    for (int i = 0; i < 6; ++i) {
        const int c = kCornerIndex[i];
        emitVertex(verts, kCorners[c][0], kCorners[c][1],
                   kUvs[c][0], kUvs[c][1], cx, cy, cz, right, up, tr, tg, tb);
    }
}

// Textured cube face for a spinning block item.
void emitCubeFace(std::vector<float>& verts, const CubeFace& face,
                  double angle, double cx, double cy, double cz) {
    std::array<double, 3> off, t1, t2;
    rotateY(face.off, angle, off);
    rotateY(face.t1, angle, t1);
    rotateY(face.t2, angle, t2);
    std::array<double, 3> right, up;
    for (int i = 0; i < 3; ++i) {
        right[i] = t1[i] * kHalf;
        up[i] = t2[i] * kHalf;
    }
    const double fx = cx + off[0], fy = cy + off[1], fz = cz + off[2];
    for (int i = 0; i < 6; ++i) {
        const int c = kCornerIndex[i];
        emitVertex(verts, kCorners[c][0], kCorners[c][1],
                   kUvs[c][0], kUvs[c][1], fx, fy, fz,
                   right.data(), up.data(), 1.0f, 1.0f, 1.0f);
    }
}

// --- Baked block-model elements (stairs, slabs, panes, crops, ...) ---
// Same conventions as BlockRenderer: face order 0=up 1=down 2=west 3=east
// 4=north 5=south; element bounds are 0..1 block space.

// Java's directional face shade, same table as BlockRenderer.
const float kFaceShade[6][3] = {
    {1.0f, 1.0f, 1.0f}, {0.55f, 0.55f, 0.55f}, {0.78f, 0.78f, 0.78f},
    {0.72f, 0.72f, 0.72f}, {0.86f, 0.86f, 0.86f}, {0.82f, 0.82f, 0.82f}};

std::array<std::array<double, 3>, 4> elementFaceCorners(
    double x0, double y0, double z0, double x1, double y1, double z1, int dir) {
    switch (dir) {
    case 0: return {{{x0,y1,z0}, {x0,y1,z1}, {x1,y1,z1}, {x1,y1,z0}}};
    case 1: return {{{x0,y0,z1}, {x0,y0,z0}, {x1,y0,z0}, {x1,y0,z1}}};
    case 2: return {{{x0,y0,z0}, {x0,y0,z1}, {x0,y1,z1}, {x0,y1,z0}}};
    case 3: return {{{x1,y0,z1}, {x1,y0,z0}, {x1,y1,z0}, {x1,y1,z1}}};
    case 4: return {{{x1,y0,z0}, {x0,y0,z0}, {x0,y1,z0}, {x1,y1,z0}}};
    default:return {{{x0,y0,z1}, {x1,y0,z1}, {x1,y1,z1}, {x0,y1,z1}}};
    }
}

// UV axis mapping per direction — identical to BlockRenderer's table.
struct FaceUvAxes { int uAxis, vAxis; float uSign, vSign; };
constexpr FaceUvAxes kFaceUvAxes[6] = {
    {0, 2,  1.0f,  1.0f},  // up
    {0, 2,  1.0f, -1.0f},  // down
    {2, 1,  1.0f,  1.0f},  // west
    {2, 1, -1.0f,  1.0f},  // east
    {0, 1, -1.0f,  1.0f},  // north
    {0, 1,  1.0f,  1.0f},  // south
};

float axisParam(double value, double lo, double hi, float sign) {
    if (hi - lo < 1e-6) return 0.0f;
    const double t = (value - lo) / (hi - lo);
    return static_cast<float>(sign < 0.0f ? 1.0 - t : t);
}

// Element-space rotation (rotAxis 0=x 1=y 2=z about rotOrigin), copied
// from BlockRenderer's rotatePoint.
void rotateElementPoint(const render::BlockModelElement& e,
                        double px, double py, double pz,
                        double& ox, double& oy, double& oz) {
    const double vx = px - e.rotOrigin[0];
    const double vy = py - e.rotOrigin[1];
    const double vz = pz - e.rotOrigin[2];
    const double cs = std::cos(e.rotAngleDeg * 0.0174532925),
                 sn = std::sin(e.rotAngleDeg * 0.0174532925);
    if (e.rotAxis == 0) {
        ox = vx;
        oy = vy * cs - vz * sn;
        oz = vy * sn + vz * cs;
    } else if (e.rotAxis == 1) {
        ox = vz * sn + vx * cs;
        oy = vy;
        oz = vz * cs - vx * sn;
    } else {
        ox = vx * cs - vy * sn;
        oy = vx * sn + vy * cs;
        oz = vz;
    }
    ox += e.rotOrigin[0]; oy += e.rotOrigin[1]; oz += e.rotOrigin[2];
}

// Simplified port of BlockRenderer::tintColorFor with the default
// (plains-like) colormap values — item entities tint by block name, not
// by the biome they're lying in.
std::array<float, 3> itemTintColor(const std::string& blockName) {
    const std::string shortName = blockName.substr(blockName.find(':') + 1);
    auto rgb = [](std::uint32_t c) {
        return std::array<float, 3>{
            static_cast<float>((c >> 16) & 0xff) / 255.0f,
            static_cast<float>((c >> 8) & 0xff) / 255.0f,
            static_cast<float>(c & 0xff) / 255.0f};
    };
    if (shortName == "spruce_leaves") return rgb(0x619961);
    if (shortName == "birch_leaves") return rgb(8431445);
    if (shortName == "vine" || shortName == "oak_leaves" ||
        shortName == "jungle_leaves" || shortName == "acacia_leaves" ||
        shortName == "dark_oak_leaves")
        return rgb(4764952); // default foliage colormap entry
    if (shortName == "grass_block" || shortName == "fern" ||
        shortName == "grass" || shortName == "potted_fern" ||
        shortName == "tall_grass" || shortName == "large_fern" ||
        shortName == "sugar_cane")
        return rgb(0x91BD59); // default grass colormap entry
    if (shortName == "lily_pad") return rgb(2129968);
    if (shortName == "attached_melon_stem" || shortName == "attached_pumpkin_stem")
        return rgb(14731036);
    if (shortName == "melon_stem" || shortName == "pumpkin_stem")
        return rgb(0x00FF00);
    return {1.0f, 1.0f, 1.0f};
}

// Emit one baked-model face as a textured quad. Corners are the four
// element-local positions (already element-rotated); uvs come from the
// face's uv rect mapped across the element bounds. tint = shade x biome.
void emitModelFace(std::vector<float>& verts,
                   const std::array<std::array<double, 3>, 4>& corners,
                   const std::array<std::array<float, 2>, 4>& uvs,
                   double angle, double cx, double cy, double cz,
                   float tr, float tg, float tb) {
    // corners -> camera-relative world offsets: model 0..1 -> centered
    // (-0.25..0.25) -> spin about Y -> entity position + hover.
    double world[4][3];
    for (int i = 0; i < 4; ++i) {
        double px = (corners[i][0] - 0.5) * 0.42;
        double py = (corners[i][1] - 0.5) * 0.42;
        double pz = (corners[i][2] - 0.5) * 0.42;
        const double c = std::cos(angle), s = std::sin(angle);
        world[i][0] = px * c + pz * s + cx;
        world[i][1] = py + cy;
        world[i][2] = -px * s + pz * c + cz;
    }
    // Express the quad as center + right*x + up*y for corner order
    // (-1,-1),(1,-1),(1,1),(-1,1) == p0,p1,p2,p3.
    double center[3], right[3], up[3];
    for (int i = 0; i < 3; ++i) {
        center[i] = (world[0][i] + world[2][i]) * 0.5;
        right[i] = (world[1][i] - world[0][i]) * 0.5;
        up[i] = (world[2][i] - world[1][i]) * 0.5;
    }
    for (int i = 0; i < 6; ++i) {
        const int c = kCornerIndex[i];
        emitVertex(verts, kCorners[c][0], kCorners[c][1],
                   uvs[c][0], uvs[c][1], center[0], center[1], center[2],
                   right, up, tr, tg, tb);
    }
}

// Sphere-vs-frustum test on a column-major viewProjection.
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
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, kFloatsPerVertex * sizeof(float), nullptr);
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, kFloatsPerVertex * sizeof(float),
                          reinterpret_cast<void*>(2 * sizeof(float)));
    glEnableVertexAttribArray(2);
    glVertexAttribPointer(2, 3, GL_FLOAT, GL_FALSE, kFloatsPerVertex * sizeof(float),
                          reinterpret_cast<void*>(4 * sizeof(float)));
    glEnableVertexAttribArray(3);
    glVertexAttribPointer(3, 3, GL_FLOAT, GL_FALSE, kFloatsPerVertex * sizeof(float),
                          reinterpret_cast<void*>(7 * sizeof(float)));
    glEnableVertexAttribArray(4);
    glVertexAttribPointer(4, 3, GL_FLOAT, GL_FALSE, kFloatsPerVertex * sizeof(float),
                          reinterpret_cast<void*>(10 * sizeof(float)));
    glEnableVertexAttribArray(5);
    glVertexAttribPointer(5, 3, GL_FLOAT, GL_FALSE, kFloatsPerVertex * sizeof(float),
                          reinterpret_cast<void*>(13 * sizeof(float)));
    glBindVertexArray(0);
}

void ItemEntityRenderer::render(const std::array<float, 16>& viewProjection,
                                const std::array<float, 3>& billboardRight,
                                const std::array<float, 3>& billboardUp,
                                double cameraX, double cameraY, double cameraZ,
                                const std::vector<std::shared_ptr<entity::ItemEntity>>& items) {
    if (!program_ || items.empty()) return;

    // Group flat items by texture, model items emit verts per texture,
    // and element-less block items fall back to the spinning cube.
    // Cull beyond 96 blocks / outside the frustum.
    std::unordered_map<std::string, std::vector<const entity::ItemEntity*>> flat;
    std::map<CubeKey, std::vector<const entity::ItemEntity*>> cubes;
    struct ModelItem {
        const entity::ItemEntity* item;
        const render::BlockModelTextures* model;
        std::string blockName;
    };
    std::vector<ModelItem> models;
    for (const auto& item : items) {
        const double dx = item->getX() - cameraX;
        const double dy = item->getY() - cameraY;
        const double dz = item->getZ() - cameraZ;
        if (dx * dx + dy * dy + dz * dz > 96.0 * 96.0) continue;
        if (!isSphereVisible(viewProjection, item->getX() - cameraX,
                             item->getY() + 0.25 - cameraY,
                             item->getZ() - cameraZ, 0.35)) continue;
        const inventory::ItemIcon icon = inventory::iconForItem(item->getItemId());
        if (icon.blockCube) {
            if (!icon.blockModelName.empty()) {
                // Real baked geometry (block/cube and friends all carry
                // elements) — render the model like Java's item renderer.
                models.push_back({item.get(),
                    &render::BlockModelResolver::forBlock(icon.blockModelName),
                    icon.blockModelName});
            } else {
                cubes[{icon.block.top, icon.block.xSide, icon.block.zSide}]
                    .push_back(item.get());
            }
        } else {
            std::string texture;
            if (icon.bedModel && !icon.bedTexture.empty()) texture = icon.bedTexture;
            else if (!icon.sprite.empty()) texture = icon.sprite;
            else if (icon.blockCube) texture = icon.block.top;
            if (!texture.empty()) flat[texture].push_back(item.get());
        }
    }
    if (flat.empty() && cubes.empty() && models.empty()) return;

    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LEQUAL);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    program_->use();
    program_->setUniformMatrix4("viewProjection", viewProjection.data());
    program_->setUniform("itemTexture", 0);
    glActiveTexture(GL_TEXTURE0);

    glBindVertexArray(vertexArray_);
    glBindBuffer(GL_ARRAY_BUFFER, vertexBuffer_);

    auto drawBatch = [&](const std::string& texture,
                         const std::vector<float>& vertices) {
        if (vertices.empty()) return;
        const auto* tex = textures_->getTexture(texture);
        if (!tex) {
            textures_->loadTexture(texture);
            if (!textures_->getTexture(texture)) return;
        }
        textures_->bindTexture(texture);
        glBufferData(GL_ARRAY_BUFFER,
                     static_cast<GLsizeiptr>(vertices.size() * sizeof(float)),
                     vertices.data(), GL_DYNAMIC_DRAW);
        glDrawArrays(GL_TRIANGLES, 0,
                     static_cast<GLsizei>(vertices.size() / kFloatsPerVertex));
    };

    // Flat items: camera-facing billboards with Java's bob and
    // multi-copy cluster jitter.
    const double br[3] = {billboardRight[0] * kHalf, billboardRight[1] * kHalf,
                          billboardRight[2] * kHalf};
    const double bu[3] = {billboardUp[0] * kHalf, billboardUp[1] * kHalf,
                          billboardUp[2] * kHalf};
    for (const auto& [texture, group] : flat) {
        std::vector<float> vertices;
        vertices.reserve(group.size() * 6 * kFloatsPerVertex);
        for (const auto* item : group) {
            const double bob = hoverOffset(item);
            const double cx = item->getX() - cameraX;
            const double cy = item->getY() - cameraY + bob;
            const double cz = item->getZ() - cameraZ;
            for (int copy = 0; copy < renderAmount(item->getCount()); ++copy) {
                double jx = 0.0, jy = 0.0, jz = 0.0;
                if (copy > 0) copyJitter(item->getId(), copy, jx, jy, jz);
                emitBillboard(vertices, cx + jx, cy + jy, cz + jz, br, bu);
            }
        }
        drawBatch(texture, vertices);
    }

    // Block items: spinning textured cube (Java's hasDepth branch).
    for (const auto& [key, group] : cubes) {
        std::array<std::vector<float>, 3> faceVerts;
        for (const auto* item : group) {
            const double bob = hoverOffset(item);
            const double cx = item->getX() - cameraX;
            const double cy = item->getY() - cameraY + bob;
            const double cz = item->getZ() - cameraZ;
            // Java: rotateBy = (age + partial)/20 radians around Y.
            const double angle = item->getItemAge() / 20.0;
            for (int copy = 0; copy < renderAmount(item->getCount()); ++copy) {
                double jx = 0.0, jy = 0.0, jz = 0.0;
                if (copy > 0) copyJitter(item->getId(), copy, jx, jy, jz);
                const double ccx = cx + jx, ccy = cy + jy, ccz = cz + jz;
                for (const CubeFace& face : kCubeFaces) {
                    emitCubeFace(faceVerts[face.textureBucket], face,
                                 angle, ccx, ccy, ccz);
                }
            }
        }
        const std::array<const std::string*, 3> textures = {
            &key.top, &key.xSide, &key.zSide};
        for (int bucket = 0; bucket < 3; ++bucket) {
            drawBatch(*textures[bucket], faceVerts[bucket]);
        }
    }

    // Baked-model items: emit every element face, grouped by texture —
    // stairs render as stairs, crops as crossed quads, etc.
    if (!models.empty()) {
        std::unordered_map<std::string, std::vector<float>> modelVerts;
        for (const ModelItem& mi : models) {
            const entity::ItemEntity* item = mi.item;
            const double bob = hoverOffset(item);
            const double cx = item->getX() - cameraX;
            const double cy = item->getY() - cameraY + bob;
            const double cz = item->getZ() - cameraZ;
            const double angle = item->getItemAge() / 20.0;
            const auto dynTint = itemTintColor(mi.blockName);
            for (int copy = 0; copy < renderAmount(item->getCount()); ++copy) {
                double jx = 0.0, jy = 0.0, jz = 0.0;
                if (copy > 0) copyJitter(item->getId(), copy, jx, jy, jz);
                const double ccx = cx + jx, ccy = cy + jy, ccz = cz + jz;
                for (const render::BlockModelElement& element : mi.model->elements) {
                    const double bounds[3][2] = {
                        {element.x0, element.x1}, {element.y0, element.y1},
                        {element.z0, element.z1}};
                    for (int dir = 0; dir < 6; ++dir) {
                        const auto& face = element.faces[dir];
                        if (!face) continue;
                        auto corners = elementFaceCorners(
                            element.x0, element.y0, element.z0,
                            element.x1, element.y1, element.z1, dir);
                        // UVs come from the unrotated element-local
                        // corners, like BlockRenderer.
                        const FaceUvAxes& axes = kFaceUvAxes[dir];
                        std::array<std::array<float, 2>, 4> uvs;
                        for (int c = 0; c < 4; ++c) {
                            const double pv[3] = {corners[c][0], corners[c][1],
                                                  corners[c][2]};
                            const float tU = axisParam(pv[axes.uAxis],
                                bounds[axes.uAxis][0], bounds[axes.uAxis][1],
                                axes.uSign);
                            const float tV = axisParam(pv[axes.vAxis],
                                bounds[axes.vAxis][0], bounds[axes.vAxis][1],
                                axes.vSign);
                            uvs[c] = {face->u0 + tU * (face->u1 - face->u0),
                                      face->v0 + tV * (face->v1 - face->v0)};
                        }
                        if (element.rotAxis >= 0) {
                            for (auto& corner : corners) {
                                double ox, oy, oz;
                                rotateElementPoint(element, corner[0], corner[1],
                                                   corner[2], ox, oy, oz);
                                corner = {ox, oy, oz};
                            }
                        }
                        float tr, tg, tb;
                        if (element.unshaded) {
                            tr = tg = tb = 1.0f;
                        } else {
                            tr = kFaceShade[dir][0];
                            tg = kFaceShade[dir][1];
                            tb = kFaceShade[dir][2];
                        }
                        if (face->tintIndex >= 0) {
                            tr *= dynTint[0]; tg *= dynTint[1]; tb *= dynTint[2];
                        }
                        emitModelFace(modelVerts[face->texture], corners, uvs,
                                      angle, ccx, ccy, ccz, tr, tg, tb);
                    }
                }
            }
        }
        for (const auto& [texture, verts] : modelVerts) {
            drawBatch(texture, verts);
        }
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
