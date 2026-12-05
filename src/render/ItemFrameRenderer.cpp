#include "render/ItemFrameRenderer.h"

#include "client/MapTextureCache.h"
#include "entity/ItemFrameEntity.h"
#include "entity/PassiveAnimalEntity.h"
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
#include <unordered_map>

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

// ---- Model baking helpers (mirrors BlockRenderer's element-face path) ----

// Face order: 0=up(+y) 1=down(-y) 2=west(-x) 3=east(+x) 4=north(-z) 5=south(+z)
struct FaceUvAxes { int uAxis, vAxis; float uSign, vSign; };
constexpr FaceUvAxes kFaceUvAxes[6] = {
    {0, 2,  1.0f,  1.0f},  // up
    {0, 2,  1.0f, -1.0f},  // down
    {2, 1,  1.0f,  1.0f},  // west
    {2, 1, -1.0f,  1.0f},  // east
    {0, 1, -1.0f,  1.0f},  // north
    {0, 1,  1.0f,  1.0f},  // south
};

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

using Vec3 = std::array<float, 3>;

std::array<Vec3, 4> elementFaceCorners(float x0, float y0, float z0,
                                       float x1, float y1, float z1, int dir) {
    switch (dir) {
    case 0: return {{{x0,y1,z0}, {x0,y1,z1}, {x1,y1,z1}, {x1,y1,z0}}};
    case 1: return {{{x0,y0,z1}, {x0,y0,z0}, {x1,y0,z0}, {x1,y0,z1}}};
    case 2: return {{{x0,y0,z0}, {x0,y0,z1}, {x0,y1,z1}, {x0,y1,z0}}};
    case 3: return {{{x1,y0,z1}, {x1,y0,z0}, {x1,y1,z0}, {x1,y1,z1}}};
    case 4: return {{{x1,y0,z0}, {x0,y0,z0}, {x0,y1,z0}, {x1,y1,z0}}};
    default:return {{{x0,y0,z1}, {x1,y0,z1}, {x1,y1,z1}, {x0,y1,z1}}};
    }
}

float axisParam(float value, float lo, float hi, float sign) {
    if (hi - lo < 1e-6f) return 0.0f;
    const float t = (value - lo) / (hi - lo);
    return sign < 0.0f ? 1.0f - t : t;
}

void appendQuad(std::vector<float>& verts, const std::array<Vec3, 4>& corners,
                const std::array<std::array<float, 2>, 4>& uvs) {
    const int order[6] = {0, 1, 2, 0, 2, 3};
    for (const int i : order) {
        verts.push_back(corners[i][0]);
        verts.push_back(corners[i][1]);
        verts.push_back(corners[i][2]);
        verts.push_back(uvs[i][0]);
        verts.push_back(uvs[i][1]);
    }
}

// Java Direction unit vectors (0=down 1=up 2=north 3=south 4=west 5=east).
constexpr float kDirX[6] = {0, 0, 0, 0, -1, 1};
constexpr float kDirY[6] = {-1, 1, 0, 0, 0, 0};
constexpr float kDirZ[6] = {0, 0, -1, 1, 0, 0};

struct Mat3 { float m[9]; };

Mat3 rotY(float deg) {
    const float r = deg * 3.14159265358979323846f / 180.0f;
    const float c = std::cos(r), s = std::sin(r);
    Mat3 m{};
    m.m[0] = c; m.m[1] = 0; m.m[2] = s;
    m.m[3] = 0; m.m[4] = 1; m.m[5] = 0;
    m.m[6] = -s; m.m[7] = 0; m.m[8] = c;
    return m;
}

Mat3 rotX(float deg) {
    const float r = deg * 3.14159265358979323846f / 180.0f;
    const float c = std::cos(r), s = std::sin(r);
    Mat3 m{};
    m.m[0] = 1; m.m[1] = 0; m.m[2] = 0;
    m.m[3] = 0; m.m[4] = c; m.m[5] = -s;
    m.m[6] = 0; m.m[7] = s; m.m[8] = c;
    return m;
}

Vec3 matVec(const Mat3& m, const Vec3& v) {
    return {
        m.m[0] * v[0] + m.m[1] * v[1] + m.m[2] * v[2],
        m.m[3] * v[0] + m.m[4] * v[1] + m.m[5] * v[2],
        m.m[6] * v[0] + m.m[7] * v[1] + m.m[8] * v[2]};
}

// Java ItemFrameEntityRenderer transform: model verts (cell space 0..1)
// are centred, rotated by Ry(180-yaw) then Rx(pitch), then translated to
// the attachment cell centre.
struct FrameTransform {
    Mat3 m;
    Vec3 center;
};

FrameTransform transformForFacing(int facing, int attachX, int attachY, int attachZ) {
    // yaw/pitch per Java ItemFrameEntity.setFacing.
    float yaw = 0.0f, pitch = 0.0f;
    switch (facing) {
    case 0: pitch = 90.0f; break;          // DOWN (floor, facing down)
    case 1: pitch = -90.0f; break;         // UP (ceiling, facing up)
    case 2: yaw = 180.0f; break;           // NORTH
    case 3: yaw = 0.0f; break;             // SOUTH
    case 4: yaw = 90.0f; break;            // WEST
    case 5: yaw = 270.0f; break;           // EAST
    default: break;
    }
    const Mat3 ry = rotY(180.0f - yaw);
    const Mat3 rx = rotX(pitch);
    // v' = Rx * (Ry * v): Ry applied first (Java rotatef order).
    Mat3 m;
    for (int i = 0; i < 3; ++i)
        for (int j = 0; j < 3; ++j)
            m.m[i * 3 + j] = rx.m[i * 3] * ry.m[j] +
                             rx.m[i * 3 + 1] * ry.m[3 + j] +
                             rx.m[i * 3 + 2] * ry.m[6 + j];
    return {m, {static_cast<float>(attachX) + 0.5f,
                static_cast<float>(attachY) + 0.5f,
                static_cast<float>(attachZ) + 0.5f}};
}

// Texture for the held item, like ItemEntityRenderer::textureForItem:
// flat sprite for item models, top face for block items. filled_map uses
// the live map texture rasterized by MapTextureCache.
std::string textureForFrameItem(int itemId, int mapId) {
    if (const auto* def = inventory::ItemRegistry::byId(itemId);
        def && def->identifier == "minecraft:filled_map" && mapId >= 0) {
        const std::string path = Client::mapIconPath(mapId);
        if (!path.empty()) return path;
    }
    const inventory::ItemIcon icon = inventory::iconForItem(itemId);
    if (!icon.sprite.empty()) return icon.sprite;
    if (icon.blockCube) return icon.block.top;
    return {};
}

} // namespace

ItemFrameRenderer::ItemFrameRenderer() = default;

ItemFrameRenderer::~ItemFrameRenderer() {
    shutdown();
}

void ItemFrameRenderer::initialize(const std::filesystem::path& assetRoot) {
    if (program_) return;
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
    render::BlockModelResolver::initialize(assetRoot);
    bakeVariant("map=false", normalFrame_);
    bakeVariant("map=true", mapFrame_);
    baked_ = true;
}

void ItemFrameRenderer::bakeVariant(const std::string& stateKey, BakedVariant& out) {
    const render::BlockModelTextures& model =
        render::BlockModelResolver::forBlockState("minecraft:item_frame", stateKey);
    if (!model.resolved) return;
    for (const auto& element : model.elements) {
        for (int dir = 0; dir < 6; ++dir) {
            const auto& face = element.faces[dir];
            if (!face || face->texture.empty()) continue;
            const auto corners = elementFaceCorners(
                element.x0, element.y0, element.z0, element.x1, element.y1, element.z1, dir);
            const FaceUvAxes& axes = kFaceUvAxes[dir];
            std::array<std::array<float, 2>, 4> uvs;
            // UVs interpolate the face rect across the element bounds on the
            // two varying axes (same as BlockRenderer).
            const float bounds[3][2] = {
                {element.x0, element.x1}, {element.y0, element.y1}, {element.z0, element.z1}};
            for (int c = 0; c < 4; ++c) {
                const float pv[3] = {corners[c][0], corners[c][1], corners[c][2]};
                const float tU = axisParam(pv[axes.uAxis], bounds[axes.uAxis][0],
                                           bounds[axes.uAxis][1], axes.uSign);
                const float tV = axisParam(pv[axes.vAxis], bounds[axes.vAxis][0],
                                           bounds[axes.vAxis][1], axes.vSign);
                uvs[c] = {face->u0 + tU * (face->u1 - face->u0),
                          face->v0 + tV * (face->v1 - face->v0)};
            }
            // The frame model declares coplanar north+south faces on the
            // back panel — without culling they z-fight and the "back"
            // flickers through the front. Nudge each quad along its outward
            // normal (same trick BlockRenderer uses for overlay faces) so
            // front and back separate deterministically.
            static const float kFaceNormal[6][3] = {
                {0,1,0}, {0,-1,0}, {-1,0,0},
                {1,0,0}, {0,0,-1}, {0,0,1}};
            std::array<Vec3, 4> nudged = corners;
            for (auto& corner : nudged) {
                corner[0] += kFaceNormal[dir][0] * 0.001f;
                corner[1] += kFaceNormal[dir][1] * 0.001f;
                corner[2] += kFaceNormal[dir][2] * 0.001f;
            }
            appendQuad(out.byTexture[face->texture], nudged, uvs);
        }
    }
}

void ItemFrameRenderer::render(
    const std::array<float, 16>& viewProjection,
    double cameraX, double cameraY, double cameraZ,
    const std::vector<std::shared_ptr<entity::PassiveAnimalEntity>>& animals) {
    if (!program_ || !baked_) return;

    struct FrameInstance {
        const entity::ItemFrameEntity* frame;
        const BakedVariant* variant;
        FrameTransform transform;
    };
    std::vector<FrameInstance> instances;
    instances.reserve(animals.size());
    for (const auto& animal : animals) {
        const auto* frame = dynamic_cast<const entity::ItemFrameEntity*>(animal.get());
        if (!frame || frame->isDead()) continue;
        // Cheap distance cull: frames beyond ~6 chunks never matter.
        const double dx = frame->getX() - cameraX;
        const double dy = frame->getY() - cameraY;
        const double dz = frame->getZ() - cameraZ;
        if (dx * dx + dy * dy + dz * dz > 96.0 * 96.0) continue;
        if (!isSphereVisible(viewProjection, frame->getX() - cameraX,
                             frame->getY() + 0.5 - cameraY,
                             frame->getZ() - cameraZ, 0.75)) continue;
        bool isMap = false;
        if (frame->hasItem()) {
            if (const auto* def = inventory::ItemRegistry::byId(frame->getHeldItemId()))
                isMap = def->identifier == "minecraft:filled_map";
        }
        instances.push_back({frame, isMap ? &mapFrame_ : &normalFrame_,
            transformForFacing(frame->getFacing(), frame->getAttachmentX(),
                               frame->getAttachmentY(), frame->getAttachmentZ())});
    }
    if (instances.empty()) return;

    // Accumulate transformed verts per texture across all frames.
    std::unordered_map<std::string, std::vector<float>> groups;
    std::unordered_map<std::string, std::vector<float>> itemGroups;

    for (const auto& inst : instances) {
        const entity::ItemFrameEntity* frame = inst.frame;
        for (const auto& [texPath, cellVerts] : inst.variant->byTexture) {
            auto& out = groups[texPath];
            out.reserve(out.size() + cellVerts.size());
            for (std::size_t i = 0; i + 4 < cellVerts.size(); i += 5) {
                const Vec3 p = {cellVerts[i], cellVerts[i + 1], cellVerts[i + 2]};
                // Centre the cell model, rotate, translate to attach centre.
                const Vec3 c = {p[0] - 0.5f, p[1] - 0.5f, p[2] - 0.5f};
                const Vec3 w = matVec(inst.transform.m, c);
                // Camera-relative in double so far coords keep
                // sub-block precision under the translation-free matrix.
                out.push_back(static_cast<float>(
                    static_cast<double>(w[0]) + inst.transform.center[0] - cameraX));
                out.push_back(static_cast<float>(
                    static_cast<double>(w[1]) + inst.transform.center[1] - cameraY));
                out.push_back(static_cast<float>(
                    static_cast<double>(w[2]) + inst.transform.center[2] - cameraZ));
                out.push_back(cellVerts[i + 3]);
                out.push_back(cellVerts[i + 4]);
            }
        }

        if (!frame->hasItem()) continue;
        const std::string itemTex =
            textureForFrameItem(frame->getHeldItemId(), frame->getHeldMapId());
        if (itemTex.empty()) continue;

        const bool isMap = frame->getHeldMapId() >= 0 &&
            [&] {
                const auto* def = inventory::ItemRegistry::byId(frame->getHeldItemId());
                return def && def->identifier == "minecraft:filled_map";
            }();
        // Java: non-map steps = rotation (45° each); maps use rotation%4*2
        // (90° each). Spin is about the frame's view axis (local +z).
        const int steps = isMap ? (frame->getRotation() % 4) * 2 : frame->getRotation();
        const float angle = steps * 45.0f * 3.14159265358979323846f / 180.0f;
        const float ca = std::cos(angle), sa = std::sin(angle);

        // Item origin: Java's 0.4375 sits exactly on the frame's front
        // surface — pull it a touch toward the viewer (-z local) so the
        // quad wins depth against the backing panel instead of z-fighting.
        const Vec3 localOffset = {0.0f, 0.0f, 0.425f};
        const Vec3 worldOffset = matVec(inst.transform.m, localOffset);
        const Vec3 center = {
            inst.transform.center[0] + worldOffset[0],
            inst.transform.center[1] + worldOffset[1],
            inst.transform.center[2] + worldOffset[2]};

        // In-plane basis. The viewer sits on the frame's front (-z local)
        // side, where local +x appears on their LEFT — negate it so item
        // textures and maps read unmirrored. local +y stays screen-up.
        const Vec3 bx = matVec(inst.transform.m, {-1.0f, 0.0f, 0.0f});
        const Vec3 by = matVec(inst.transform.m, {0.0f, 1.0f, 0.0f});
        const Vec3 right = {ca * bx[0] + sa * by[0],
                            ca * bx[1] + sa * by[1],
                            ca * bx[2] + sa * by[2]};
        const Vec3 up = {-sa * bx[0] + ca * by[0],
                         -sa * bx[1] + ca * by[1],
                         -sa * bx[2] + ca * by[2]};

        // Java renders maps as a full 1x1 block quad (128 map texels at
        // 1/128 scale centered on the frame), covering the whole surface —
        // not just the frame opening. Regular items stay at 0.5 scale.
        const float half = (isMap ? 0.5f : 0.25f);
        const Vec3 corners[4] = {
            {center[0] - right[0] * half - up[0] * half,
             center[1] - right[1] * half - up[1] * half,
             center[2] - right[2] * half - up[2] * half},
            {center[0] + right[0] * half - up[0] * half,
             center[1] + right[1] * half - up[1] * half,
             center[2] + right[2] * half - up[2] * half},
            {center[0] + right[0] * half + up[0] * half,
             center[1] + right[1] * half + up[1] * half,
             center[2] + right[2] * half + up[2] * half},
            {center[0] - right[0] * half + up[0] * half,
             center[1] - right[1] * half + up[1] * half,
             center[2] - right[2] * half + up[2] * half}};
        // v=0 samples the PNG bottom row (bottom-up upload), so the quad's
        // lower edge gets v=0 and its upper edge v=1 — upright sprites.
        const float uvs[4][2] = {{0, 0}, {1, 0}, {1, 1}, {0, 1}};
        auto& out = itemGroups[itemTex];
        const int order[6] = {0, 1, 2, 0, 2, 3};
        for (const int i : order) {
            out.push_back(static_cast<float>(
                static_cast<double>(corners[i][0]) - cameraX));
            out.push_back(static_cast<float>(
                static_cast<double>(corners[i][1]) - cameraY));
            out.push_back(static_cast<float>(
                static_cast<double>(corners[i][2]) - cameraZ));
            out.push_back(uvs[i][0]);
            out.push_back(uvs[i][1]);
        }
    }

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

    // loadTexture routes absolute paths (rasterized map PNGs) to
    // loadTextureFile automatically; asset-relative sprite paths resolve
    // under the asset root.
    auto drawGroups = [&](std::unordered_map<std::string, std::vector<float>>& gs) {
        for (auto& [texPath, verts] : gs) {
            if (verts.empty()) continue;
            try {
                textures_->loadTexture(texPath);
            } catch (...) {
                continue;
            }
            const auto* tex = textures_->getTexture(texPath);
            if (!tex) continue;
            textures_->bindTexture(texPath);
            glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(verts.size() * sizeof(float)),
                         verts.data(), GL_DYNAMIC_DRAW);
            glDrawArrays(GL_TRIANGLES, 0, static_cast<GLsizei>(verts.size() / 5));
        }
    };

    drawGroups(groups);
    // Item quads are single-sided by construction (CCW from the frame's
    // front); cull their backs so the held item can never show through the
    // frame's rear even at glancing angles or depth edge cases.
    glEnable(GL_CULL_FACE);
    glCullFace(GL_BACK);
    drawGroups(itemGroups);
    glDisable(GL_CULL_FACE);

    glBindVertexArray(0);
    ShaderProgram::stopUsing();
    glDisable(GL_BLEND);
    glDisable(GL_DEPTH_TEST);
}

void ItemFrameRenderer::shutdown() {
    program_.reset();
    textures_.reset();
    if (vertexBuffer_ != 0) glDeleteBuffers(1, &vertexBuffer_);
    if (vertexArray_ != 0) glDeleteVertexArrays(1, &vertexArray_);
    vertexBuffer_ = 0;
    vertexArray_ = 0;
    baked_ = false;
}

} // namespace Render
