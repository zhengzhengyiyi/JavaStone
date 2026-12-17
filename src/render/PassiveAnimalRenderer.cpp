#include "render/PassiveAnimalRenderer.h"

#include "entity/EntityType.h"
#include "entity/EndCrystalEntity.h"
#include "entity/HorseEntity.h"
#include "entity/PassiveAnimalEntity.h"
#include "inventory/ItemRegistry.h"
#include "render/DragonModel.h"
#include "render/EntityModel.h"
#include "render/ShaderProgram.h"
#include "render/TextureManager.h"
#include "village/VillagerData.h"

#if defined(__APPLE__)
#define GL_SILENCE_DEPRECATION
#include <OpenGL/gl3.h>
#else
#include <GL/glew.h>
#endif

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <map>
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

// Emits the six faces of one model box from 8 corners (bit0 = xMax,
// bit1 = yMax, bit2 = zMax), matching Java's Box polygons exactly:
// vertex order and UV region per face come from
// net.minecraft.client.model.Box (polygon[0..5]). UV args are pixel
// coords into the texture; appendQuad takes (uMax, vMax, uMin, vMin)
// because its corner-to-UV mapping is the transpose of Java's Quad remap.
void appendPartFaces(std::vector<float>& vertices,
                     const std::array<std::array<float, 3>, 8>& c,
                     float u, float v, float w, float h, float d,
                     float texScaleX, float texScaleY,
                     float legPhase, float pivotX, float pivotY, float pivotZ) {
    // Java model space -> ours is a full inversion: Java renders with
    // rotatef(180-yaw) about Y while we rotate by -yaw, and Java Y is
    // down-positive while ours is up-positive. So Java (x,y,z) maps to
    // our (-x,-y,-z): xMin->xMax, yMin(top)->yMax, zMin(front)->zMax.
    // Java vertex -> our corner (bit0=xMax, bit1=yMax, bit2=zMax):
    //   v=(xMin,yMin,zMin)->c7  v2=(xMax,yMin,zMin)->c6
    //   v3=(xMax,yMax,zMin)->c4 v4=(xMin,yMax,zMin)->c5
    //   v5=(xMin,yMin,zMax)->c3 v6=(xMax,yMin,zMax)->c2
    //   v7=(xMax,yMax,zMax)->c0 v8=(xMin,yMax,zMax)->c1
    // Keeping Java vertex order per polygon preserves each vertex's UV,
    // so every face shows the texture region Java intended, unmirrored.
    // +X face (Java polygon[0], lands on our -X): verts {v6,v2,v3,v7},
    // region u:[u+d+w, u+2d+w] v:[v+d, v+d+h]
    appendQuad(vertices, {c[2], c[6], c[4], c[0]},
               u + 2 * d + w, v + d + h, u + d + w, v + d,
               texScaleX, texScaleY, legPhase, pivotX, pivotY, pivotZ);
    // -X face (polygon[1], lands on our +X): verts {v,v5,v8,v4}, region
    // u:[u, u+d] v:[v+d, v+d+h]
    appendQuad(vertices, {c[7], c[3], c[1], c[5]},
               u + d, v + d + h, u, v + d,
               texScaleX, texScaleY, legPhase, pivotX, pivotY, pivotZ);
    // Top / +Y face — Java polygon[2] is the yMin side = TOP in our
    // Y-up space: verts {v6,v5,v,v2}, region u:[u+d, u+d+w] v:[v, v+d]
    appendQuad(vertices, {c[2], c[3], c[7], c[6]},
               u + d + w, v + d, u + d, v,
               texScaleX, texScaleY, legPhase, pivotX, pivotY, pivotZ);
    // Bottom / -Y face — Java polygon[3] is the yMax side = BOTTOM:
    // verts {v3,v4,v8,v7}, region u:[u+d+w, u+d+2w] v:[v, v+d] —
    // note Java's Quad args are (i=uMin, j=vAtVerts01, k=uMax,
    // l=vAtVerts23) with j>l here, so the v-range is swapped.
    appendQuad(vertices, {c[4], c[5], c[1], c[0]},
               u + d + 2 * w, v, u + d + w, v + d,
               texScaleX, texScaleY, legPhase, pivotX, pivotY, pivotZ);
    // Front / +Z face (Java polygon[4], zMin side = front): verts
    // {v2,v,v4,v3}, region u:[u+d, u+d+w] v:[v+d, v+d+h]
    appendQuad(vertices, {c[6], c[7], c[5], c[4]},
               u + d + w, v + d + h, u + d, v + d,
               texScaleX, texScaleY, legPhase, pivotX, pivotY, pivotZ);
    // Back / -Z face (polygon[5], zMax side): verts {v5,v6,v7,v8},
    // region u:[u+2d+w, u+2d+2w] v:[v+d, v+d+h] — Java maps v5->uMax,
    // v6->uMin, so left/right are intentionally swapped on this face.
    appendQuad(vertices, {c[3], c[2], c[0], c[1]},
               u + 2 * d + 2 * w, v + d + h, u + 2 * d + w, v + d,
               texScaleX, texScaleY, legPhase, pivotX, pivotY, pivotZ);
}

// Static per-part rotation (JSON "rot", degrees) baked into the corners:
// v' = Ry(rotY) * Rx(rotX) * Rz(rotZ) * (v - pivot) + pivot, matching the
// yaw convention of the vertex shader's instance rotation.
void rotateCorner(float& x, float& y, float& z,
                  float px, float py, float pz,
                  float rotXDeg, float rotYDeg, float rotZDeg) {
    x -= px; y -= py; z -= pz;
    if (rotZDeg != 0.0f) {
        const float rad = rotZDeg * static_cast<float>(M_PI / 180.0);
        const float c = std::cos(rad), s = std::sin(rad);
        const float nx = c * x - s * y, ny = s * x + c * y;
        x = nx; y = ny;
    }
    if (rotXDeg != 0.0f) {
        const float rad = rotXDeg * static_cast<float>(M_PI / 180.0);
        const float c = std::cos(rad), s = std::sin(rad);
        const float ny = c * y - s * z, nz = s * y + c * z;
        y = ny; z = nz;
    }
    if (rotYDeg != 0.0f) {
        const float rad = rotYDeg * static_cast<float>(M_PI / 180.0);
        const float c = std::cos(rad), s = std::sin(rad);
        const float nx = c * x + s * z, nz = -s * x + c * z;
        x = nx; z = nz;
    }
    x += px; y += py; z += pz;
}

void appendPart(std::vector<float>& vertices, const EntityModelPart& p,
                float texScaleX, float texScaleY) {
    const float minX = p.minX, minY = p.minY, minZ = p.minZ;
    const float maxX = p.maxX, maxY = p.maxY, maxZ = p.maxZ;
    const float u = static_cast<float>(p.u), v = static_cast<float>(p.v);
    const float w = static_cast<float>(p.w), h = static_cast<float>(p.h);
    const float d = static_cast<float>(p.d);
    const float lp = p.legPhase, px = p.pivotX, py = p.pivotY, pz = p.pivotZ;
    // Corner index: bit0 = xMax, bit1 = yMax, bit2 = zMax.
    std::array<std::array<float, 3>, 8> c = {{
        {minX, minY, minZ}, {maxX, minY, minZ},
        {minX, maxY, minZ}, {maxX, maxY, minZ},
        {minX, minY, maxZ}, {maxX, minY, maxZ},
        {minX, maxY, maxZ}, {maxX, maxY, maxZ},
    }};
    if (p.rotX != 0.0f || p.rotY != 0.0f || p.rotZ != 0.0f) {
        for (auto& corner : c)
            rotateCorner(corner[0], corner[1], corner[2],
                         p.pivotX, p.pivotY, p.pivotZ, p.rotX, p.rotY, p.rotZ);
    }
    appendPartFaces(vertices, c, u, v, w, h, d, texScaleX, texScaleY,
                    lp, px, py, pz);
}

// ---- End crystal (Java EndCrystalEntityModel) ----
// Column-major 4x4 for transforming cuboid corners on the CPU.
struct Mat4 { float m[16]; };

Mat4 matIdentity() {
    Mat4 r{};
    r.m[0] = r.m[5] = r.m[10] = r.m[15] = 1.0f;
    return r;
}
Mat4 matMultiply(const Mat4& a, const Mat4& b) {
    Mat4 r{};
    for (int col = 0; col < 4; ++col)
        for (int row = 0; row < 4; ++row)
            for (int k = 0; k < 4; ++k)
                r.m[col * 4 + row] += a.m[k * 4 + row] * b.m[col * 4 + k];
    return r;
}
Mat4 matTranslate(float x, float y, float z) {
    Mat4 r = matIdentity();
    r.m[12] = x; r.m[13] = y; r.m[14] = z;
    return r;
}
Mat4 matScale(float s) {
    Mat4 r = matIdentity();
    r.m[0] = r.m[5] = r.m[10] = s;
    return r;
}
Mat4 matRotateY(float rad) {
    Mat4 r = matIdentity();
    const float c = std::cos(rad), s = std::sin(rad);
    r.m[0] = c; r.m[2] = -s; r.m[8] = s; r.m[10] = c;
    return r;
}
Mat4 matRotateAxis(float rad, float ax, float ay, float az) {
    const float c = std::cos(rad), s = std::sin(rad), t = 1.0f - c;
    Mat4 r = matIdentity();
    r.m[0]  = t * ax * ax + c;     r.m[4]  = t * ax * ay - s * az; r.m[8]  = t * ax * az + s * ay;
    r.m[1]  = t * ax * ay + s * az; r.m[5]  = t * ay * ay + c;     r.m[9]  = t * ay * az - s * ax;
    r.m[2]  = t * ax * az - s * ay; r.m[6]  = t * ay * az + s * ax; r.m[10] = t * az * az + c;
    return r;
}
void matTransform(const Mat4& m, float& x, float& y, float& z) {
    const float ox = x, oy = y, oz = z;
    x = m.m[0] * ox + m.m[4] * oy + m.m[8] * oz + m.m[12];
    y = m.m[1] * ox + m.m[5] * oy + m.m[9] * oz + m.m[13];
    z = m.m[2] * ox + m.m[6] * oy + m.m[10] * oz + m.m[14];
}

// Emits one crystal cuboid: Java cuboid coords are pixels, rendered at
// scale 0.0625 then doubled by the outer glScalef(2) -> 0.125 blocks/px.
void emitCrystalPart(std::vector<float>& vertices, const Mat4& m,
                     float x0, float y0, float z0,
                     float x1, float y1, float z1,
                     float u, float v, float w, float h, float d,
                     float texScaleX, float texScaleY) {
    const float xs[2] = {x0 * 0.125f, x1 * 0.125f};
    const float ys[2] = {y0 * 0.125f, y1 * 0.125f};
    const float zs[2] = {z0 * 0.125f, z1 * 0.125f};
    std::array<std::array<float, 3>, 8> c;
    for (int i = 0; i < 8; ++i) {
        c[i] = {xs[i & 1], ys[(i >> 1) & 1], zs[(i >> 2) & 1]};
        matTransform(m, c[i][0], c[i][1], c[i][2]);
    }
    appendPartFaces(vertices, c, u, v, w, h, d, texScaleX, texScaleY,
                    -1.0f, 0.0f, 0.0f, 0.0f);
}

namespace {

// Java AbstractHorseEntity family — these ids share the horse/llama
// builtin models and carry "<variantInt>/<saddled>/<armorItemId>" in
// their variant string (see HorseEntity).
bool isHorseFamily(const std::string& id) {
    return id == "minecraft:horse" || id == "minecraft:donkey" ||
           id == "minecraft:mule" || id == "minecraft:llama" ||
           id == "minecraft:trader_llama" ||
           id == "minecraft:skeleton_horse" ||
           id == "minecraft:zombie_horse";
}

// Java HorseEntity.initTextureInfo + LlamaEntityRenderer: colour and
// markings select layered 64x64 skins; armor appends the
// horse_armor_<type>.png overlay (HorseArmorFeatureRenderer).
std::string horseTextureSpec(const std::string& id,
                             const entity::HorseEntity* horse) {
    const int variantInt = horse ? horse->getVariantInt() : 0;
    const int armorItemId = horse ? horse->getArmorItemId() : 0;
    if (id == "minecraft:llama" || id == "minecraft:trader_llama") {
        static const char* colors[] = {"white", "creamy", "brown", "gray"};
        const char* color = id == "minecraft:trader_llama"
            ? "brown" : colors[variantInt & 3];
        std::string spec =
            "minecraft/textures/entity/llama/" + std::string(color) + ".png";
        if (id == "minecraft:trader_llama") {
            spec = "composite:" + spec +
                   "|minecraft/textures/entity/llama/decor/trader_llama.png";
        }
        return spec;
    }
    if (id == "minecraft:donkey")
        return "minecraft/textures/entity/horse/donkey.png";
    if (id == "minecraft:mule")
        return "minecraft/textures/entity/horse/mule.png";
    if (id == "minecraft:skeleton_horse")
        return "minecraft/textures/entity/horse/horse_skeleton.png";
    if (id == "minecraft:zombie_horse")
        return "minecraft/textures/entity/horse/horse_zombie.png";
    // minecraft:horse — Java HORSE_TEX / HORSE_MARKING_TEX tables.
    static const char* colors[] = {"white", "creamy", "chestnut", "brown",
                                   "black", "gray", "darkbrown"};
    static const char* markings[] = {"", "white", "whitefield", "whitedots",
                                     "blackdots"};
    const int color = (variantInt & 0xFF) % 7;
    const int marking = ((variantInt & 0xFF00) >> 8) % 5;
    std::string spec =
        "composite:minecraft/textures/entity/horse/horse_" +
        std::string(colors[color]) + ".png";
    if (marking > 0) {
        spec += "|minecraft/textures/entity/horse/horse_markings_" +
                std::string(markings[marking]) + ".png";
    }
    if (armorItemId != 0) {
        if (const auto* def = inventory::ItemRegistry::byId(armorItemId)) {
            std::string name = def->identifier;
            const auto colon = name.find(':');
            if (colon != std::string::npos) name = name.substr(colon + 1);
            if (name.size() > 13 &&
                name.compare(name.size() - 13, 13, "_horse_armor") == 0) {
                name.resize(name.size() - 13);
                if (name == "golden") name = "gold";
                spec += "|minecraft/textures/entity/horse/armor/horse_armor_" +
                        name + ".png";
            }
        }
    }
    return spec;
}

} // namespace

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
    // + walkSwing(1) + emoteSeconds(1) + scale(1) + swell(3) = 12 floats.
    // swell = (xzScale, yScale, whiteFlash) — Java creeper fuse swell.
    constexpr GLsizei instanceStride = 12 * sizeof(float);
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
    glEnableVertexAttribArray(9);
    glVertexAttribPointer(9, 1, GL_FLOAT, GL_FALSE, instanceStride,
                          reinterpret_cast<const void*>(7 * sizeof(float)));
    glVertexAttribDivisor(9, 1);
    glEnableVertexAttribArray(10);
    glVertexAttribPointer(10, 1, GL_FLOAT, GL_FALSE, instanceStride,
                          reinterpret_cast<const void*>(8 * sizeof(float)));
    glVertexAttribDivisor(10, 1);
    // Java CreeperEntityRenderer.scale: anisotropic swell + white flash.
    glEnableVertexAttribArray(11);
    glVertexAttribPointer(11, 3, GL_FLOAT, GL_FALSE, instanceStride,
                          reinterpret_cast<const void*>(9 * sizeof(float)));
    glVertexAttribDivisor(11, 1);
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
layout (location = 9) in float instanceEmote;
layout (location = 10) in float instanceScale;
layout (location = 11) in vec3 instanceSwell;
uniform mat4 viewProjection;
out vec2 uv;
out float hurtFlash;
out float swellFlash;
void main() {
    vec3 p = position;
    if (legPhase >= 90.0) {
        // Emote head-roll (Java sayNo): pitch the head down and wobble it
        // side to side about the neck pivot while the emote timer runs.
        if (instanceEmote >= 0.0) {
            float pitch = 0.4;
            float roll = 0.3 * sin(9.0 * instanceEmote);
            vec3 rel = p - legPivot;
            float cp = cos(pitch), sp = sin(pitch);
            vec3 r = vec3(rel.x, rel.y * cp - rel.z * sp,
                          rel.y * sp + rel.z * cp);
            float cr = cos(roll), sr = sin(roll);
            p = legPivot + vec3(r.x * cr - r.y * sr, r.x * sr + r.y * cr, r.z);
        }
    } else if (legPhase >= 0.0) {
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
                        p.x * sy + p.z * cy) * instanceScale;
    // Java CreeperEntityRenderer.scale: x/z and y swell differently.
    rotated.xz *= instanceSwell.x;
    rotated.y *= instanceSwell.y;
    gl_Position = viewProjection * vec4(rotated + instancePosition, 1.0);
    uv = textureCoordinate;
    hurtFlash = instanceHurt;
    swellFlash = instanceSwell.z;
}
)glsl";
    constexpr const char* fragmentShader = R"glsl(#version 330 core
in vec2 uv;
in float hurtFlash;
in float swellFlash;
uniform sampler2D animalTexture;
out vec4 fragmentColor;
void main() {
    vec4 texel = texture(animalTexture, uv);
    if (texel.a < 0.1) discard;
    texel.rgb = mix(texel.rgb, vec3(1.0, 0.0, 0.0), 0.3 * hurtFlash);
    // Java CreeperEntityRenderer.getOverlayColor: translucent white strobe.
    texel.rgb = mix(texel.rgb, vec3(1.0), swellFlash);
    fragmentColor = texel;
}
)glsl";
    program_ = std::make_unique<ShaderProgram>(vertexShader, fragmentShader);
    textures_ = std::make_unique<TextureManager>(assetRoot);
    dragonModel_ = std::make_unique<DragonModel>();
    dragonVertices_.reserve(8192);
    glGenVertexArrays(1, &vertexArray_);
    glGenBuffers(1, &instanceBuffer_);
    glGenBuffers(1, &dragonVertexBuffer_);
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
                                   float cameraYaw,
                                   const std::vector<std::shared_ptr<entity::PassiveAnimalEntity>>& animals) {
    if (!program_ || !textures_ || animals.empty()) {
        dragonPartBoxes_.clear();
        return;
    }
    dragonPartBoxes_.clear();
    for (auto& [model, batch] : batches_) (void)model, batch.instances.clear();
    // 160 covers the Ender Dragon's orbit (~126 blocks from the End
    // arrival point at (100,0)); ordinary mobs are unaffected since they
    // despawn well inside this range anyway.
    constexpr double maxRenderDistanceSquared = 160.0 * 160.0;
    std::vector<const entity::PassiveAnimalEntity*> dragons;
    std::vector<const entity::PassiveAnimalEntity*> crystals;
    std::vector<const entity::PassiveAnimalEntity*> fireballs;
    std::vector<const entity::PassiveAnimalEntity*> arrows;
    std::vector<const entity::PassiveAnimalEntity*> tridents;
    std::vector<const entity::PassiveAnimalEntity*> burning;
    // Java mob equipment: skeleton/stray always hold a bow, pillagers a
    // crossbow — rendered as a textured quad at the right hand.
    std::vector<std::pair<const entity::PassiveAnimalEntity*, const char*>>
        heldWeapons;
    for (const auto& animal : animals) {
        const auto* type = animal ? animal->getType() : nullptr;
        if (!type) continue;
        if (animal->isOnFire()) burning.push_back(animal.get());
        if (type->identifier == "minecraft:ender_dragon") {
            dragons.push_back(animal.get());
        } else if (type->identifier == "minecraft:ender_crystal") {
            crystals.push_back(animal.get());
        } else if (type->identifier == "minecraft:small_fireball" ||
                   type->identifier == "minecraft:dragon_fireball") {
            fireballs.push_back(animal.get());
        } else if (type->identifier == "minecraft:arrow") {
            arrows.push_back(animal.get());
        } else if (type->identifier == "minecraft:trident") {
            tridents.push_back(animal.get());
        } else if (!animal->isDead() &&
                   (type->identifier == "minecraft:skeleton" ||
                    type->identifier == "minecraft:stray")) {
            heldWeapons.push_back(
                {animal.get(), "minecraft/textures/item/bow.png"});
        } else if (!animal->isDead() &&
                   type->identifier == "minecraft:pillager") {
            heldWeapons.push_back({animal.get(),
                "minecraft/textures/item/crossbow_standby.png"});
        } else if (!animal->isDead() &&
                   type->identifier == "minecraft:piglin") {
            heldWeapons.push_back({animal.get(),
                animal->isPiglinAdmiring()
                    ? "minecraft/textures/item/gold_ingot.png"
                    : animal->piglinWeaponVariant() == "crossbow"
                    ? "minecraft/textures/item/crossbow_standby.png"
                    : "minecraft/textures/item/golden_sword.png"});
        } else if (!animal->isDead() &&
                   type->identifier == "minecraft:piglin_brute") {
            heldWeapons.push_back({animal.get(),
                "minecraft/textures/item/golden_axe.png"});
        } else if (!animal->isDead() &&
                   type->identifier == "minecraft:mooshroom") {
            heldWeapons.push_back({animal.get(),
                "minecraft/textures/item/golden_sword.png"});
        }
    }
    for (const auto& animal : animals) {
        if (!animal || animal->isDead()) continue;
        const auto* type = animal->getType();
        if (!type || type->identifier == "minecraft:ender_dragon" ||
            type->identifier == "minecraft:ender_crystal" ||
            type->identifier == "minecraft:small_fireball" ||
            type->identifier == "minecraft:dragon_fireball" ||
            type->identifier == "minecraft:arrow" ||
            type->identifier == "minecraft:trident") continue;
        const std::string_view registeredModelId = type->model.empty()
            ? std::string_view(type->identifier) : std::string_view(type->model);
        const std::string_view modelId =
            type->identifier == "minecraft:piglin" &&
                    animal->isPiglinAdmiring()
                ? std::string_view("minecraft:piglin_admiring")
                                : type->identifier == "minecraft:piglin" &&
                                            animal->isPiglinCelebrating()
                                        ? std::string_view("minecraft:piglin_celebrating")
                : registeredModelId;
        const EntityModel* model = EntityModels::forModelId(modelId);
        // Villager skins (Java VillagerClothingFeatureRenderer): the
        // variant is "type/profession/level" — villager.png + type
        // overlay always, profession + level-badge overlays when the
        // villager has a job. Layers are alpha-composited once per
        // combo by TextureManager's "composite:" convention.
        if (model && type->identifier == "minecraft:villager" &&
            !animal->getVariant().empty()) {
            const std::string& variant = animal->getVariant();
            const std::size_t slash1 = variant.find('/');
            const std::size_t slash2 = variant.find('/', slash1 == std::string::npos
                                                     ? slash1 : slash1 + 1);
            const std::string vType = slash1 == std::string::npos
                ? variant : variant.substr(0, slash1);
            const std::string vProfession =
                slash1 == std::string::npos || slash2 == std::string::npos
                    ? std::string{} : variant.substr(slash1 + 1, slash2 - slash1 - 1);
            const std::string vLevel =
                slash2 == std::string::npos ? std::string{} : variant.substr(slash2 + 1);
            std::string spec =
                "composite:minecraft/textures/entity/villager/villager.png";
            spec += "|minecraft/textures/entity/villager/type/" + vType + ".png";
            if (!vProfession.empty()) {
                spec += "|minecraft/textures/entity/villager/profession/" +
                        vProfession + ".png";
                int level = 1;
                try { level = std::stoi(vLevel); } catch (...) {}
                spec += "|minecraft/textures/entity/villager/profession_level/" +
                        std::string(village::levelBadgeName(level)) + ".png";
            }
            model = EntityModels::forModelIdWithTexture(modelId, spec);
        }
        // Java MooshroomEntity renders CowEntityModel with the
        // brown_mooshroom skin; WanderingTraderEntity reuses the
        // villager model layout with its own 64x64 skin.
        if (model && type->identifier == "minecraft:mooshroom") {
            model = EntityModels::forModelIdWithTexture(
                modelId, "minecraft/textures/entity/cow/brown_mooshroom.png");
        }
        if (model && type->identifier == "minecraft:wandering_trader") {
            model = EntityModels::forModelIdWithTexture(
                modelId, "minecraft/textures/entity/wandering_trader.png");
        }
        // Java BoatEntityRenderer: SKIN[boatType.ordinal()] — the wood
        // variant picks textures/entity/boat/<type>.png.
        if (model && type->identifier == "minecraft:boat" &&
            !animal->getVariant().empty()) {
            model = EntityModels::forModelIdWithTexture(
                modelId, "minecraft/textures/entity/boat/" +
                             animal->getVariant() + ".png");
        }
        // Horse family (Java HorseEntityRenderer/HorseArmorFeatureRenderer):
        // the variant int picks colour+marking layers and the armor item
        // appends the horse_armor overlay — all alpha-composited by the
        // "composite:" texture convention.
        const entity::HorseEntity* horse = nullptr;
        std::string horseSpec;
        if (model && isHorseFamily(type->identifier)) {
            horse = dynamic_cast<const entity::HorseEntity*>(animal.get());
            horseSpec = horseTextureSpec(type->identifier, horse);
            model = EntityModels::forModelIdWithTexture(modelId, horseSpec);
        }
        if (!model) continue;

        const double radius = model->boundsRadius > 0.0f ? model->boundsRadius : 1.0f;
        const double centerX = animal->getX();
        const double centerY = animal->getY() + radius * 0.75;
        const double centerZ = animal->getZ();
        const double dx = centerX - cameraX;
        const double dy = centerY - cameraY;
        const double dz = centerZ - cameraZ;
        if (dx * dx + dy * dy + dz * dz > maxRenderDistanceSquared) continue;

        // Camera-relative frustum test: viewProjection carries no
        // translation, so project (entity - camera) instead of the
        // absolute position (which would also lose float32 precision
        // at far coords).
        const auto& matrix = viewProjection;
        const float rx = static_cast<float>(dx), ry = static_cast<float>(dy),
                    rz = static_cast<float>(dz);
        const float clipX = matrix[0] * rx + matrix[4] * ry +
                            matrix[8] * rz + matrix[12];
        const float clipY = matrix[1] * rx + matrix[5] * ry +
                            matrix[9] * rz + matrix[13];
        const float clipZ = matrix[2] * rx + matrix[6] * ry +
                            matrix[10] * rz + matrix[14];
        const float clipW = matrix[3] * rx + matrix[7] * ry +
                            matrix[11] * rz + matrix[15];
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
        // Store camera-relative position (computed in double) so the
        // instanced draw stays precise at world coords ~1e6.
        instances.push_back(static_cast<float>(centerX - cameraX));
        instances.push_back(static_cast<float>(animal->getY() - cameraY));
        instances.push_back(static_cast<float>(centerZ - cameraZ));
        instances.push_back(hurtFlash);
        instances.push_back(yawRadians);
        instances.push_back(walkPhase);
        instances.push_back(walkSwing);
        instances.push_back(animal->getEmoteSeconds());
        // Java SlimeEntity/MagmaCubeEntity scale the whole model by size.
        instances.push_back(static_cast<float>(animal->getMobSize()));
        // Java CreeperEntityRenderer.scale + getOverlayColor: fuse progress
        // p (~0..1.07) -> pulsing anisotropic inflate and a white strobe.
        float swellXZ = 1.0f, swellY = 1.0f, swellFlash = 0.0f;
        if (type->identifier == "minecraft:creeper") {
            const float p = animal->swellForRender();
            if (p > 0.001f) {
                const float pulse =
                    1.0f + std::sin(p * 100.0f) * p * 0.01f;
                float g = std::clamp(p, 0.0f, 1.0f);
                g *= g;
                g *= g;
                swellXZ = (1.0f + g * 0.4f) * pulse;
                swellY = (1.0f + g * 0.1f) / pulse;
                swellFlash = ((static_cast<int>(p * 10.0f) % 2) == 0)
                    ? 0.0f
                    : std::clamp(p * 0.2f, 0.0f, 1.0f);
            }
        }
        instances.push_back(swellXZ);
        instances.push_back(swellY);
        instances.push_back(swellFlash);
        // Java HorseEntityModel field_3304/field_3301: the saddle shell
        // renders iff isSaddled, the reins iff saddled && ridden — extra
        // instanced draws sharing this entity's transform.
        if (horse && horse->isSaddled() && !horseSpec.empty() &&
            type->identifier != "minecraft:llama" &&
            type->identifier != "minecraft:trader_llama") {
            const auto instBegin = instances.end() - 12;
            if (const EntityModel* saddleModel =
                    EntityModels::forModelIdWithTexture("horse_saddle",
                                                        horseSpec)) {
                auto& saddleInstances =
                    batchFor(*saddleModel).instances;
                saddleInstances.insert(saddleInstances.end(),
                                       instBegin, instances.end());
                if (horse->hasPassengers()) {
                    if (const EntityModel* reinsModel =
                            EntityModels::forModelIdWithTexture(
                                "horse_reins", horseSpec)) {
                        auto& reinsInstances =
                            batchFor(*reinsModel).instances;
                        reinsInstances.insert(reinsInstances.end(),
                                              instBegin, instances.end());
                    }
                }
            }
        }
    }
    bool hasVertices = false;
    for (const auto& [model, batch] : batches_) {
        (void)model;
        hasVertices = hasVertices || !batch.instances.empty();
    }
    if (!hasVertices && dragons.empty() && crystals.empty() &&
        heldWeapons.empty()) return;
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
                static_cast<GLsizei>(batch.instances.size() / 12));
        }
    }
    for (const auto* dragon : dragons) {
        if (dragon && !dragon->isDead())
            renderDragon(*dragon, viewProjection, cameraX, cameraY, cameraZ);
    }
    for (const auto* crystal : crystals) {
        if (crystal && !crystal->isDead())
            renderCrystal(*crystal, viewProjection, cameraX, cameraY, cameraZ);
    }
    // Crystal->dragon charge beams: the server heals the dragon from the
    // nearest crystal inside a 32-block cuboid; mirror that pick here so
    // only the connected crystal draws its beam (Java connectedCrystal).
    for (const auto* dragon : dragons) {
        if (!dragon || dragon->isDead()) continue;
        const entity::PassiveAnimalEntity* best = nullptr;
        double bestDist = std::numeric_limits<double>::max();
        for (const auto* crystal : crystals) {
            if (!crystal || crystal->isDead()) continue;
            const double cdx = crystal->getX() - dragon->getX();
            const double cdy = crystal->getY() - dragon->getY();
            const double cdz = crystal->getZ() - dragon->getZ();
            if (std::abs(cdx) > 32.0 || std::abs(cdy) > 32.0 ||
                std::abs(cdz) > 32.0) continue;
            const double d2 = cdx * cdx + cdy * cdy + cdz * cdz;
            if (d2 < bestDist) { bestDist = d2; best = crystal; }
        }
        if (best) {
            renderCrystalBeam(*best, *dragon, viewProjection,
                              cameraX, cameraY, cameraZ);
        }
    }
    // Java EndCrystalEntityRenderer: a crystal with BEAM_TARGET draws its
    // beam to that BlockPos center (dragon respawn sequence — fountain,
    // then each spike in turn). Independent of the heal beam above.
    for (const auto* crystal : crystals) {
        if (!crystal || crystal->isDead()) continue;
        const auto* endCrystal =
            dynamic_cast<const entity::EndCrystalEntity*>(crystal);
        if (!endCrystal) continue;
        const auto& target = endCrystal->getBeamTarget();
        if (!target) continue;
        renderCrystalBeamTo(*crystal,
                            static_cast<double>((*target)[0]) + 0.5,
                            static_cast<double>((*target)[1]) + 0.5,
                            static_cast<double>((*target)[2]) + 0.5,
                            viewProjection, cameraX, cameraY, cameraZ);
    }
    for (const auto* fireball : fireballs) {
        if (fireball && !fireball->isDead()) {
            renderFireball(*fireball, viewProjection, cameraX, cameraY, cameraZ);
        }
    }
    for (const auto* arrow : arrows) {
        if (arrow && !arrow->isDead()) {
            renderArrow(*arrow, viewProjection, cameraX, cameraY, cameraZ);
        }
    }
    for (const auto* trident : tridents) {
        if (trident && !trident->isDead()) {
            renderTrident(*trident, viewProjection, cameraX, cameraY, cameraZ);
        }
    }
    renderEntityFire(burning, viewProjection, cameraX, cameraY, cameraZ,
                     cameraYaw);
    renderHeldWeapons(heldWeapons, viewProjection, cameraX, cameraY,
                      cameraZ);
    glDisable(GL_BLEND);
    glBindVertexArray(0);
    ShaderProgram::stopUsing();
}

void PassiveAnimalRenderer::renderDragon(
    const entity::PassiveAnimalEntity& dragon,
    const std::array<float, 16>& viewProjection,
    double cameraX, double cameraY, double cameraZ) {
    if (!dragonModel_) return;
    dragonVertices_.clear();
    dragonLocalBoxes_.clear();
    dragonModel_->buildVertices(dragon, dragonVertices_, &dragonLocalBoxes_);
    if (dragonVertices_.empty()) return;

    constexpr const char* dragonTexture =
        "minecraft/textures/entity/enderdragon/dragon.png";
    if (!textures_->getTexture(dragonTexture)) {
        textures_->loadTexture(dragonTexture);
    }

    glBindBuffer(GL_ARRAY_BUFFER, dragonVertexBuffer_);
    glBufferData(GL_ARRAY_BUFFER,
        static_cast<GLsizeiptr>(dragonVertices_.size() * sizeof(float)),
        dragonVertices_.data(), GL_STREAM_DRAW);
    setVertexAttribs();

    const float instance[12] = {
        static_cast<float>(dragon.getX() - cameraX),
        static_cast<float>(dragon.getY() - cameraY),
        static_cast<float>(dragon.getZ() - cameraZ),
        dragon.isHurt() ? 1.0f : 0.0f,
        dragon.getYaw() * static_cast<float>(M_PI / 180.0),
        dragon.getWalkPhase(),
        dragon.getWalkSwing(),
        -1.0f,  // emote: none
        static_cast<float>(dragon.getMobSize()),
        1.0f, 1.0f, 0.0f,  // swell: identity (non-creeper)
    };
    glBindBuffer(GL_ARRAY_BUFFER, instanceBuffer_);
    glBufferData(GL_ARRAY_BUFFER, sizeof(instance), instance, GL_STREAM_DRAW);
    setInstanceAttribs();

    textures_->bindTexture(dragonTexture);
    glDrawArraysInstanced(GL_TRIANGLES, 0,
        static_cast<GLsizei>(dragonVertices_.size() / 9), 1);

    // Cache world-space part boxes for the F3+B hitbox pass — same
    // yaw/position transform the instanced vertex shader applies.
    const double yaw = static_cast<double>(dragon.getYaw()) * (M_PI / 180.0);
    const double cy = std::cos(yaw), sy = std::sin(yaw);
    const double px = dragon.getX(), py = dragon.getY(), pz = dragon.getZ();
    auto& worldBoxes = dragonPartBoxes_[dragon.getId()];
    worldBoxes.clear();
    worldBoxes.reserve(dragonLocalBoxes_.size());
    for (const auto& lb : dragonLocalBoxes_) {
        double loX = 1e300, loY = 1e300, loZ = 1e300;
        double hiX = -1e300, hiY = -1e300, hiZ = -1e300;
        for (int i = 0; i < 8; ++i) {
            const double lx = (i & 1) ? lb.x2 : lb.x1;
            const double ly = (i & 2) ? lb.y2 : lb.y1;
            const double lz = (i & 4) ? lb.z2 : lb.z1;
            const double wx = lx * cy - lz * sy + px;
            const double wy = ly + py;
            const double wz = lx * sy + lz * cy + pz;
            loX = std::min(loX, wx); hiX = std::max(hiX, wx);
            loY = std::min(loY, wy); hiY = std::max(hiY, wy);
            loZ = std::min(loZ, wz); hiZ = std::max(hiZ, wz);
        }
        worldBoxes.emplace_back(loX, loY, loZ, hiX, hiY, hiZ);
    }
}

const std::vector<Math::Box>* PassiveAnimalRenderer::dragonPartBoxes(
    int entityId) const {
    const auto it = dragonPartBoxes_.find(entityId);
    return it == dragonPartBoxes_.end() ? nullptr : &it->second;
}

void PassiveAnimalRenderer::renderCrystal(
    const entity::PassiveAnimalEntity& crystal,
    const std::array<float, 16>& viewProjection,
    double cameraX, double cameraY, double cameraZ) {
    crystalVertices_.clear();
    // Java EnderCrystalEntityRenderer/EndCrystalEntityModel: i is the
    // entity age in ticks (field_7034, tick-driven so it freezes on
    // pause), j the bounce factor; the model spins the glass around Y
    // while bobbing, with two nested 60-degree facets.
    const float ageTicks = crystal.getAgeTicks();
    const float bounce = std::sin(ageTicks * 0.2f) * 0.5f + 0.5f;
    const float j = bounce * bounce + bounce;
    const float spinDeg = ageTicks * 3.0f;
    const float bobY = 1.6f + 0.4f * j;   // (0.8 + j*0.2) * outer scale 2
    constexpr float kAxisX = 0.7071f, kAxisZ = 0.7071f;
    const float facetRad = 60.0f * static_cast<float>(M_PI / 180.0);
    const float spinRad = spinDeg * static_cast<float>(M_PI / 180.0);

    // Outer glScalef(2) + translatef(0,-0.5,0) -> -1 block base offset.
    const Mat4 base = matTranslate(0.0f, -1.0f, 0.0f);
    const Mat4 facet = matRotateAxis(facetRad, kAxisX, 0.0f, kAxisZ);
    const Mat4 spinY = matRotateY(spinRad);
    // Java model order: base -> Ry(spin) -> T(bob) -> facet -> glass ->
    // S(.875) -> facet -> Ry(spin) -> glass -> S(.875) -> facet ->
    // Ry(spin) -> cube. Each inner shell re-applies the spin rotation.
    const Mat4 outerGlass = matMultiply(base,
        matMultiply(spinY,
            matMultiply(matTranslate(0.0f, bobY, 0.0f), facet)));
    const Mat4 innerGlass = matMultiply(outerGlass,
        matMultiply(matScale(0.875f), matMultiply(facet, spinY)));
    const Mat4 cubeFrame = matMultiply(innerGlass,
        matMultiply(matScale(0.875f), matMultiply(facet, spinY)));

    // end_crystal.png is 128x64.
    constexpr float texScaleX = 1.0f / 128.0f;
    constexpr float texScaleY = 1.0f / 64.0f;
    // Draw order matters: the solid core cube must land in the depth
    // buffer before the mostly-transparent glass shells, or the glass's
    // depth writes occlude it and only the frame texture remains visible.
    // Java's glass faces are picture frames — the opaque cube is the body.
    emitCrystalPart(crystalVertices_, cubeFrame,
                    -4.0f, -4.0f, -4.0f, 4.0f, 4.0f, 4.0f,
                    32.0f, 0.0f, 8.0f, 8.0f, 8.0f, texScaleX, texScaleY);
    emitCrystalPart(crystalVertices_, innerGlass,
                    -4.0f, -4.0f, -4.0f, 4.0f, 4.0f, 4.0f,
                    0.0f, 0.0f, 8.0f, 8.0f, 8.0f, texScaleX, texScaleY);
    emitCrystalPart(crystalVertices_, outerGlass,
                    -4.0f, -4.0f, -4.0f, 4.0f, 4.0f, 4.0f,
                    0.0f, 0.0f, 8.0f, 8.0f, 8.0f, texScaleX, texScaleY);
    // Base plate only when Java's SHOW_BOTTOM is set (spike crystals sit
    // on the bedrock cap; player-placed crystals suppress it).
    const auto* crystalEntity =
        dynamic_cast<const entity::EndCrystalEntity*>(&crystal);
    if (!crystalEntity || crystalEntity->getShowBottom()) {
        emitCrystalPart(crystalVertices_, base,
                        -6.0f, 0.0f, -6.0f, 6.0f, 4.0f, 6.0f,
                        0.0f, 16.0f, 12.0f, 4.0f, 12.0f, texScaleX, texScaleY);
    }
    if (crystalVertices_.empty()) return;

    constexpr const char* crystalTexture =
        "minecraft/textures/entity/end_crystal/end_crystal.png";
    if (!textures_->getTexture(crystalTexture)) {
        textures_->loadTexture(crystalTexture);
    }

    glBindBuffer(GL_ARRAY_BUFFER, dragonVertexBuffer_);
    glBufferData(GL_ARRAY_BUFFER,
        static_cast<GLsizeiptr>(crystalVertices_.size() * sizeof(float)),
        crystalVertices_.data(), GL_STREAM_DRAW);
    setVertexAttribs();

    const float instance[12] = {
        static_cast<float>(crystal.getX() - cameraX),
        static_cast<float>(crystal.getY() - cameraY),
        static_cast<float>(crystal.getZ() - cameraZ),
        crystal.isHurt() ? 1.0f : 0.0f,
        crystal.getYaw() * static_cast<float>(M_PI / 180.0),
        crystal.getWalkPhase(),
        crystal.getWalkSwing(),
        -1.0f,  // emote: none
        static_cast<float>(crystal.getMobSize()),
        1.0f, 1.0f, 0.0f,  // swell: identity (non-creeper)
    };
    glBindBuffer(GL_ARRAY_BUFFER, instanceBuffer_);
    glBufferData(GL_ARRAY_BUFFER, sizeof(instance), instance, GL_STREAM_DRAW);
    setInstanceAttribs();

    textures_->bindTexture(crystalTexture);
    glDrawArraysInstanced(GL_TRIANGLES, 0,
        static_cast<GLsizei>(crystalVertices_.size() / 9), 1);
}

namespace {

// Emits one world-space quad (two triangles) into the FX vertex stream.
// Layout matches setVertexAttribs: pos(3) + uv(2) + legPhase(1) + pivot(3).
// Corners go p0->p1->p2->p3 around the quad; uvs map p0=(0,0), p1=(1,0),
// p2=(1,1), p3=(0,1) so v runs along the quad length for beams.
void emitQuad(std::vector<float>& vertices,
              const double p[4][3],
              double camX, double camY, double camZ) {
    const float uvs[4][2] = {{0, 0}, {1, 0}, {1, 1}, {0, 1}};
    const int tris[6] = {0, 1, 2, 0, 2, 3};
    for (int i : tris) {
        vertices.push_back(static_cast<float>(p[i][0] - camX));
        vertices.push_back(static_cast<float>(p[i][1] - camY));
        vertices.push_back(static_cast<float>(p[i][2] - camZ));
        vertices.push_back(uvs[i][0]);
        vertices.push_back(uvs[i][1]);
        vertices.push_back(-1.0f);   // legPhase: rigid geometry
        vertices.push_back(0.0f);
        vertices.push_back(0.0f);
        vertices.push_back(0.0f);
    }
}

// Quad spanning start->end with a half-width vector `w` perpendicular
// to the beam (the beam's "thickness").
void emitBeamQuad(std::vector<float>& vertices,
                  double sx, double sy, double sz,
                  double ex, double ey, double ez,
                  double wx, double wy, double wz,
                  double camX, double camY, double camZ) {
    const double p[4][3] = {
        {sx - wx, sy - wy, sz - wz}, {sx + wx, sy + wy, sz + wz},
        {ex + wx, ey + wy, ez + wz}, {ex - wx, ey - wy, ez - wz},
    };
    emitQuad(vertices, p, camX, camY, camZ);
}

// emitQuad with explicit texture coords per corner (p0..p3 order as
// emitQuad). Used to crop a sprite region out of a larger texture.
void emitQuadRegion(std::vector<float>& vertices,
                    const double p[4][3],
                    const float uvs[4][2],
                    double camX, double camY, double camZ) {
    const int tris[6] = {0, 1, 2, 0, 2, 3};
    for (int i : tris) {
        vertices.push_back(static_cast<float>(p[i][0] - camX));
        vertices.push_back(static_cast<float>(p[i][1] - camY));
        vertices.push_back(static_cast<float>(p[i][2] - camZ));
        vertices.push_back(uvs[i][0]);
        vertices.push_back(uvs[i][1]);
        vertices.push_back(-1.0f);
        vertices.push_back(0.0f);
        vertices.push_back(0.0f);
        vertices.push_back(0.0f);
    }
}

// Java TridentEntityModel cuboids for the thrown-trident projectile,
// emitted as world-space quads. Model space is Java pixels/16 with +Y up
// the shaft; TridentEntityRenderer applies Ry(yaw-90) then Rz(pitch+90)
// (GL post-multiply: Rz hits the vertex first) and translates to the
// entity position. UVs follow Java's Box polygon rects on the 32x32
// entity/trident.png with v flipped for the bottom-up upload.
struct TridentProjectileBox {
    float x0, y0, z0, x1, y1, z1;
    float tu, tv, w, h, d;
};

void emitTridentBox(std::vector<float>& vertices,
                    const TridentProjectileBox& b,
                    double yawDeg, double pitchDeg,
                    double ex, double ey, double ez,
                    double camX, double camY, double camZ) {
    constexpr double kPi = 3.14159265358979323846;
    const double yaw = (yawDeg - 90.0) * kPi / 180.0;
    const double pitch = (pitchDeg + 90.0) * kPi / 180.0;
    const double cy = std::cos(yaw), sy = std::sin(yaw);
    const double cp = std::cos(pitch), sp = std::sin(pitch);
    auto world = [&](float px, float py, float pz,
                     double& ox, double& oy, double& oz) {
        const double x = px / 16.0, y = py / 16.0, z = pz / 16.0;
        // Rz(pitch) first, then Ry(yaw) — GL call order in the renderer.
        const double rx = cp * x - sp * y;
        const double ry = sp * x + cp * y;
        const double rz = z;
        ox = ex + rx * cy + rz * sy;
        oy = ey + ry;
        oz = ez - rx * sy + rz * cy;
    };
    const float x0 = b.x0, y0 = b.y0, z0 = b.z0;
    const float x1 = b.x1, y1 = b.y1, z1 = b.z1;
    const float u = b.tu, v = b.tv;
    const float w = b.w, h = b.h, d = b.d;
    // Corner letters a..h in model pixels (Java Box vertex order).
    const float corners[8][3] = {
        {x0, y0, z0}, {x1, y0, z0}, {x1, y1, z0}, {x0, y1, z0},
        {x0, y0, z1}, {x1, y0, z1}, {x1, y1, z1}, {x0, y1, z1}};
    // Java Box polygon vertex orders: [f,b,c,g] [a,e,h,d] [f,e,a,b]
    // [c,d,h,g] [b,a,d,c] [e,f,g,h] -> corner indices {5,1,2,6}
    // {0,4,7,3} {5,4,0,1} {2,3,7,6} {1,0,3,2} {4,5,6,7}.
    const int faces[6][4] = {
        {5, 1, 2, 6}, {0, 4, 7, 3}, {5, 4, 0, 1},
        {2, 3, 7, 6}, {1, 0, 3, 2}, {4, 5, 6, 7}};
    const float rects[6][4] = {
        {u + d + w,     u + d + w + d, v + d,     v + d + h},
        {u,             u + d,         v + d,     v + d + h},
        {u + d,         u + d + w,     v,         v + d},
        {u + d + w,     u + d + 2 * w, v + d,     v},
        {u + d,         u + d + w,     v + d,     v + d + h},
        {u + w + 2 * d,   u + 2 * w + 2 * d, v + d,     v + d + h}};
    for (int face = 0; face < 6; ++face) {
        double p[4][3];
        for (int i = 0; i < 4; ++i) {
            world(corners[faces[face][i]][0], corners[faces[face][i]][1],
                  corners[faces[face][i]][2], p[i][0], p[i][1], p[i][2]);
        }
        const float u0 = rects[face][0], u1 = rects[face][1];
        const float v0 = rects[face][2], v1 = rects[face][3];
        const float uvs[4][2] = {
            {u1 / 32.0f, 1.0f - v0 / 32.0f},
            {u0 / 32.0f, 1.0f - v0 / 32.0f},
            {u0 / 32.0f, 1.0f - v1 / 32.0f},
            {u1 / 32.0f, 1.0f - v1 / 32.0f}};
        emitQuadRegion(vertices, p, uvs, camX, camY, camZ);
    }
}

void emitTridentModel(std::vector<float>& vertices,
                      double yawDeg, double pitchDeg,
                      double ex, double ey, double ez,
                      double camX, double camY, double camZ) {
    // TridentEntityModel: 1x31x1 shaft, 3x2x1 crossguard, two 1x4x1
    // prongs — all child parts sit at the origin pivot.
    const TridentProjectileBox boxes[4] = {
        {-0.5f, -4.0f, -0.5f, 0.5f, 27.0f, 0.5f, 0.0f, 0.0f, 1.0f, 31.0f, 1.0f},
        {-1.5f, 0.0f, -0.5f, 1.5f, 2.0f, 0.5f, 4.0f, 0.0f, 3.0f, 2.0f, 1.0f},
        {-2.5f, -3.0f, -0.5f, -1.5f, 1.0f, 0.5f, 4.0f, 3.0f, 1.0f, 4.0f, 1.0f},
        {1.5f, -3.0f, -0.5f, 2.5f, 1.0f, 0.5f, 4.0f, 3.0f, 1.0f, 4.0f, 1.0f}};
    for (const auto& box : boxes) {
        emitTridentBox(vertices, box, yawDeg, pitchDeg, ex, ey, ez,
                       camX, camY, camZ);
    }
}

} // namespace

void PassiveAnimalRenderer::renderCrystalBeam(
    const entity::PassiveAnimalEntity& crystal,
    const entity::PassiveAnimalEntity& dragon,
    const std::array<float, 16>& viewProjection,
    double cameraX, double cameraY, double cameraZ) {
    renderCrystalBeamTo(crystal, dragon.getX(), dragon.getY() + 1.5,
                        dragon.getZ(), viewProjection, cameraX, cameraY,
                        cameraZ);
}

void PassiveAnimalRenderer::renderCrystalBeamTo(
    const entity::PassiveAnimalEntity& crystal,
    double ex, double ey, double ez,
    const std::array<float, 16>& viewProjection,
    double cameraX, double cameraY, double cameraZ) {
    fxVertices_.clear();
    const double sx = crystal.getX(), sy = crystal.getY() + 1.0, sz = crystal.getZ();
    double dx = ex - sx, dy = ey - sy, dz = ez - sz;
    const double len = std::sqrt(dx * dx + dy * dy + dz * dz);
    if (len < 0.5) return;
    dx /= len; dy /= len; dz /= len;

    // Two crossed ribbons: one faces the camera, one is perpendicular,
    // so the beam reads as a volume from any angle (Java draws a
    // camera-aware beam quad strip; this is the cheap equivalent).
    const double midX = (sx + ex) * 0.5, midY = (sy + ey) * 0.5,
                 midZ = (sz + ez) * 0.5;
    double vx = cameraX - midX, vy = cameraY - midY, vz = cameraZ - midZ;
    const double vlen = std::sqrt(vx * vx + vy * vy + vz * vz);
    if (vlen < 1.0e-6) return;
    vx /= vlen; vy /= vlen; vz /= vlen;
    // rightA = normalize(cross(dir, view)); degenerate when looking
    // straight down the beam -> fall back to a fixed perpendicular.
    double ax = dy * vz - dz * vy, ay = dz * vx - dx * vz, az = dx * vy - dy * vx;
    double alen = std::sqrt(ax * ax + ay * ay + az * az);
    if (alen < 1.0e-4) { ax = 0.0; ay = 1.0; az = 0.0; alen = 1.0; }
    ax /= alen; ay /= alen; az /= alen;
    // rightB = normalize(cross(dir, rightA)).
    const double bx = dy * az - dz * ay, by = dz * ax - dx * az, bz = dx * ay - dy * ax;
    constexpr double halfWidth = 0.1;
    emitBeamQuad(fxVertices_, sx, sy, sz, ex, ey, ez,
                 ax * halfWidth, ay * halfWidth, az * halfWidth,
                 cameraX, cameraY, cameraZ);
    emitBeamQuad(fxVertices_, sx, sy, sz, ex, ey, ez,
                 bx * halfWidth, by * halfWidth, bz * halfWidth,
                 cameraX, cameraY, cameraZ);
    if (fxVertices_.empty()) return;

    constexpr const char* beamTexture =
        "minecraft/textures/entity/end_crystal/end_crystal_beam.png";
    if (!textures_->getTexture(beamTexture)) {
        textures_->loadTexture(beamTexture);
    }

    glBindBuffer(GL_ARRAY_BUFFER, dragonVertexBuffer_);
    glBufferData(GL_ARRAY_BUFFER,
        static_cast<GLsizeiptr>(fxVertices_.size() * sizeof(float)),
        fxVertices_.data(), GL_STREAM_DRAW);
    setVertexAttribs();
    const float instance[12] = {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, -1.0f, 1.0f, 1.0f, 1.0f, 0.0f};
    glBindBuffer(GL_ARRAY_BUFFER, instanceBuffer_);
    glBufferData(GL_ARRAY_BUFFER, sizeof(instance), instance, GL_STREAM_DRAW);
    setInstanceAttribs();
    glDepthMask(GL_FALSE);
    textures_->bindTexture(beamTexture);
    glDrawArraysInstanced(GL_TRIANGLES, 0,
        static_cast<GLsizei>(fxVertices_.size() / 9), 1);
    glDepthMask(GL_TRUE);
    (void)viewProjection;
}

void PassiveAnimalRenderer::renderFireball(
    const entity::PassiveAnimalEntity& fireball,
    const std::array<float, 16>& viewProjection,
    double cameraX, double cameraY, double cameraZ) {
    fxVertices_.clear();
    const double cx = fireball.getX();
    const double cy = fireball.getY() + 0.25;
    const double cz = fireball.getZ();
    // Camera-facing billboard: normal points at the camera.
    double nx = cameraX - cx, ny = cameraY - cy, nz = cameraZ - cz;
    const double nlen = std::sqrt(nx * nx + ny * ny + nz * nz);
    if (nlen < 1.0e-6) return;
    nx /= nlen; ny /= nlen; nz /= nlen;
       // right = normalize(cross(normal, worldUp)) = normalize((-nz, 0, nx))
    double rx = -nz, ry = 0.0, rz = nx;
    const double rlen = std::sqrt(rx * rx + ry * ry + rz * rz);
    if (rlen < 1.0e-4) return;
    rx /= rlen; ry /= rlen; rz /= rlen;
    // up2 = cross(right, normal)
    const double ux = ry * nz - rz * ny;
    const double uy = rz * nx - rx * nz;
    const double uz = rx * ny - ry * nx;
    constexpr double half = 0.3;
    const double p[4][3] = {
        {cx - rx * half - ux * half, cy - ry * half - uy * half,
         cz - rz * half - uz * half},
        {cx + rx * half - ux * half, cy + ry * half - uy * half,
         cz + rz * half - uz * half},
        {cx + rx * half + ux * half, cy + ry * half + uy * half,
         cz + rz * half + uz * half},
        {cx - rx * half + ux * half, cy - ry * half + uy * half,
         cz - rz * half + uz * half},
    };
    emitQuad(fxVertices_, p, cameraX, cameraY, cameraZ);
    if (fxVertices_.empty()) return;

    constexpr const char* fireballTexture =
        "minecraft/textures/entity/enderdragon/dragon_fireball.png";
    if (!textures_->getTexture(fireballTexture)) {
        textures_->loadTexture(fireballTexture);
    }

    glBindBuffer(GL_ARRAY_BUFFER, dragonVertexBuffer_);
    glBufferData(GL_ARRAY_BUFFER,
        static_cast<GLsizeiptr>(fxVertices_.size() * sizeof(float)),
        fxVertices_.data(), GL_STREAM_DRAW);
    setVertexAttribs();
    const float instance[12] = {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, -1.0f, 1.0f, 1.0f, 1.0f, 0.0f};
    glBindBuffer(GL_ARRAY_BUFFER, instanceBuffer_);
    glBufferData(GL_ARRAY_BUFFER, sizeof(instance), instance, GL_STREAM_DRAW);
    setInstanceAttribs();
    glDepthMask(GL_FALSE);
    textures_->bindTexture(fireballTexture);
    glDrawArraysInstanced(GL_TRIANGLES, 0,
        static_cast<GLsizei>(fxVertices_.size() / 9), 1);
    glDepthMask(GL_TRUE);
    (void)viewProjection;
}

void PassiveAnimalRenderer::renderArrow(
    const entity::PassiveAnimalEntity& arrow,
    const std::array<float, 16>& viewProjection,
    double cameraX, double cameraY, double cameraZ) {
    fxVertices_.clear();
    // Flight direction from the synced yaw/pitch (ArrowEntity sets them
    // from velocity each tick; the net update carries both to clients).
    const double yaw = arrow.getYaw() * (M_PI / 180.0);
    const double pitch = arrow.getPitch() * (M_PI / 180.0);
    const double cp = std::cos(pitch);
    const double dx = -std::sin(yaw) * cp;
    const double dy = -std::sin(pitch);
    const double dz = std::cos(yaw) * cp;
    // Dart plane = span(dir, horizontal perpendicular): level arrows
    // lie flat (edge-on from above), matching Java's flat sprite.
    double sx = -dz, sz = dx;
    const double sl = std::sqrt(sx * sx + sz * sz);
    if (sl < 1.0e-4) { sx = 1.0; sz = 0.0; }
    else { sx /= sl; sz /= sl; }
    const double cx = arrow.getX();
    const double cy = arrow.getY() + 0.25;
    const double cz = arrow.getZ();
    constexpr double halfLen = 0.275;   // ~0.55 blocks long
    constexpr double halfWid = 0.17;    // sprite is 16x10 -> 1.6 aspect
    const double tx = cx - dx * halfLen, ty = cy - dy * halfLen,
                 tz = cz - dz * halfLen;           // tail
    const double hx = cx + dx * halfLen, hy = cy + dy * halfLen,
                 hz = cz + dz * halfLen;           // head
    const double p[4][3] = {
        {hx - sx * halfWid, hy,             hz - sz * halfWid},
        {hx + sx * halfWid, hy,             hz + sz * halfWid},
        {tx + sx * halfWid, ty,             tz + sz * halfWid},
        {tx - sx * halfWid, ty,             tz - sz * halfWid},
    };
    // Crop to the 16x10 sprite at the texture's top-left (u 0..0.5,
    // v 0..0.3125); the rest of the sheet is transparent padding.
    // Sprite "up" (fletching side) maps to -S so the head points +dir.
    const float uvs[4][2] = {
        {0.0f, 0.0f}, {0.5f, 0.0f}, {0.5f, 0.3125f}, {0.0f, 0.3125f}};
    emitQuadRegion(fxVertices_, p, uvs, cameraX, cameraY, cameraZ);
    if (fxVertices_.empty()) return;

    constexpr const char* arrowTexture =
        "minecraft/textures/entity/projectiles/arrow.png";
    if (!textures_->getTexture(arrowTexture)) {
        textures_->loadTexture(arrowTexture);
    }

    glBindBuffer(GL_ARRAY_BUFFER, dragonVertexBuffer_);
    glBufferData(GL_ARRAY_BUFFER,
        static_cast<GLsizeiptr>(fxVertices_.size() * sizeof(float)),
        fxVertices_.data(), GL_STREAM_DRAW);
    setVertexAttribs();
    const float instance[12] = {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, -1.0f, 1.0f, 1.0f, 1.0f, 0.0f};
    glBindBuffer(GL_ARRAY_BUFFER, instanceBuffer_);
    glBufferData(GL_ARRAY_BUFFER, sizeof(instance), instance, GL_STREAM_DRAW);
    setInstanceAttribs();
    glDepthMask(GL_FALSE);
    textures_->bindTexture(arrowTexture);
    glDrawArraysInstanced(GL_TRIANGLES, 0,
        static_cast<GLsizei>(fxVertices_.size() / 9), 1);
    glDepthMask(GL_TRUE);
    (void)viewProjection;
}

// Java TridentEntityRenderer: the thrown trident is the
// TridentEntityModel cuboid (entity/trident.png) oriented by the
// synced yaw/pitch — same FX-quad instanced path as renderArrow.
void PassiveAnimalRenderer::renderTrident(
    const entity::PassiveAnimalEntity& trident,
    const std::array<float, 16>& viewProjection,
    double cameraX, double cameraY, double cameraZ) {
    fxVertices_.clear();
    emitTridentModel(fxVertices_, trident.getYaw(), trident.getPitch(),
                     trident.getX(), trident.getY(), trident.getZ(),
                     cameraX, cameraY, cameraZ);
    if (fxVertices_.empty()) return;

    constexpr const char* tridentTexture =
        "minecraft/textures/entity/trident.png";
    if (!textures_->getTexture(tridentTexture)) {
        textures_->loadTexture(tridentTexture);
    }

    glBindBuffer(GL_ARRAY_BUFFER, dragonVertexBuffer_);
    glBufferData(GL_ARRAY_BUFFER,
        static_cast<GLsizeiptr>(fxVertices_.size() * sizeof(float)),
        fxVertices_.data(), GL_STREAM_DRAW);
    setVertexAttribs();
    const float instance[12] = {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, -1.0f, 1.0f, 1.0f, 1.0f, 0.0f};
    glBindBuffer(GL_ARRAY_BUFFER, instanceBuffer_);
    glBufferData(GL_ARRAY_BUFFER, sizeof(instance), instance, GL_STREAM_DRAW);
    setInstanceAttribs();
    glDepthMask(GL_FALSE);
    textures_->bindTexture(tridentTexture);
    glDrawArraysInstanced(GL_TRIANGLES, 0,
        static_cast<GLsizei>(fxVertices_.size() / 9), 1);
    glDepthMask(GL_TRUE);
    (void)viewProjection;
}

// Java mob equipment: skeletons/strays hold a bow, pillagers a
// crossbow. The entity models have no held-item layer, so each weapon
// is a textured quad pinned to the right hand — same FX-quad path as
// renderArrow (world-space verts, identity instance).
void PassiveAnimalRenderer::renderHeldWeapons(
    const std::vector<std::pair<const entity::PassiveAnimalEntity*,
                                const char*>>& weapons,
    const std::array<float, 16>& viewProjection,
    double cameraX, double cameraY, double cameraZ) {
    if (weapons.empty()) return;
    // Group quads by texture so each item sprite binds once.
    std::map<std::string, std::vector<float>> byTexture;
    for (const auto& [mob, texture] : weapons) {
        if (!mob || mob->isDead()) continue;
        const double yaw = mob->getYaw() * (M_PI / 180.0);
        const double sy = std::sin(yaw), cy = std::cos(yaw);
        // Facing = (-sin yaw, 0, cos yaw) (renderArrow convention);
        // entity-right = forward x up = (-cos yaw, 0, -sin yaw).
        const double rx = -cy, rz = -sy;
        const double fx = -sy, fz = cy;
        const bool heldGold =
            std::string_view(texture).find("gold_ingot.png") !=
                std::string_view::npos;
        const double handSide = heldGold ? -1.0 : 1.0;
        const double handX = rx * handSide, handZ = rz * handSide;
        // Weapons sit in the right hand at chest height. Admired gold is
        // held in the offhand just ahead of the lowered face so the head
        // cuboids cannot depth-occlude the icon.
        const double forwardOffset = heldGold ? 0.42 : 0.12;
        const double hx = mob->getX() + handX * 0.30 + fx * forwardOffset;
        const double hy = mob->getY() + (heldGold ? 1.52 : 1.02);
        const double hz = mob->getZ() + handZ * 0.30 + fz * forwardOffset;
        const double half = heldGold ? 0.12 : 0.28;
        const double p[4][3] = {
            {hx - handX * half, hy + half, hz - handZ * half},
            {hx + handX * half, hy + half, hz + handZ * half},
            {hx + handX * half, hy - half, hz + handZ * half},
            {hx - handX * half, hy - half, hz - handZ * half},
        };
        const float uvs[4][2] = {
            {0.0f, 0.0f}, {1.0f, 0.0f}, {1.0f, 1.0f}, {0.0f, 1.0f}};
        emitQuadRegion(byTexture[texture], p, uvs, cameraX, cameraY,
                       cameraZ);
    }
    if (byTexture.empty()) return;

    glBindBuffer(GL_ARRAY_BUFFER, dragonVertexBuffer_);
    glBindVertexArray(vertexArray_);
    setVertexAttribs();
    const float instance[12] = {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f,
                                0.0f, -1.0f, 1.0f, 1.0f, 1.0f, 0.0f};
    glBindBuffer(GL_ARRAY_BUFFER, instanceBuffer_);
    glBufferData(GL_ARRAY_BUFFER, sizeof(instance), instance, GL_STREAM_DRAW);
    setInstanceAttribs();
    glDepthMask(GL_FALSE);
    for (const auto& [texture, vertices] : byTexture) {
        if (vertices.empty()) continue;
        if (!textures_->getTexture(texture)) {
            try {
                textures_->loadTexture(texture);
            } catch (...) {
                continue; // missing sprite — skip the quad, never crash
            }
            if (!textures_->getTexture(texture)) continue;
        }
        glBindBuffer(GL_ARRAY_BUFFER, dragonVertexBuffer_);
        glBufferData(GL_ARRAY_BUFFER,
            static_cast<GLsizeiptr>(vertices.size() * sizeof(float)),
            vertices.data(), GL_STREAM_DRAW);
        textures_->bindTexture(texture);
        glDrawArraysInstanced(GL_TRIANGLES, 0,
            static_cast<GLsizei>(vertices.size() / 9), 1);
    }
    glDepthMask(GL_TRUE);
    (void)viewProjection;
}

// Literal port of Java EntityRenderer.renderEntityOnFire
// (minecraftsource/net/minecraft/client/render/entity/EntityRenderer.java:114).
// Geometry is built in entity-local space:
//   T(entity) * S(g) * R_y(-cameraYaw) * T(0,0,-0.3+int(j)*0.02)
// then a stack of quads that shrink 0.9x and rise 0.45 per layer,
// alternating fire_0/fire_1 sprites with a U-flip every other pair.
void PassiveAnimalRenderer::renderEntityFire(
    const std::vector<const entity::PassiveAnimalEntity*>& burning,
    const std::array<float, 16>& viewProjection,
    double cameraX, double cameraY, double cameraZ,
    float cameraYaw) {
    fxVertices_.clear();
    std::vector<float> oddVertices;
    if (burning.empty()) return;

    // The fire strips are 32-frame animations (fire_0.png.mcmeta /
    // fire_1.png.mcmeta, frame size 16x16, frametime 1 tick = 20 fps).
    // Java's Sprite uploads one frame at a time, so getMinV/getMaxV
    // span a SINGLE 16px frame — not the whole strip. Map the current
    // frame's band into our row-flipped V space: frame f occupies PNG
    // rows [16f,16f+16), i.e. GL v in [(31-f)/32, (32-f)/32].
    const double animTicks = std::chrono::duration<double>(
        std::chrono::steady_clock::now().time_since_epoch()).count() * 20.0;
    const int animPos = static_cast<int>(std::floor(animTicks));
    // fire_0's mcmeta plays frames [16..31,0..15]; fire_1 is sequential.
    const int frame0 = (animPos + 16) % 32;
    const int frame1 = ((animPos % 32) + 32) % 32;
    const float vBot0 = (31 - frame0) / 32.0f, vTop0 = (32 - frame0) / 32.0f;
    const float vBot1 = (31 - frame1) / 32.0f, vTop1 = (32 - frame1) / 32.0f;

    constexpr double pi = 3.14159265358979323846;
    const double theta = -static_cast<double>(cameraYaw) * pi / 180.0;
    const double ct = std::cos(theta);
    const double st = std::sin(theta);

    // local -> camera-relative world position, Java transform order:
    // translate z by pull, rotate about Y, scale by g, add entity pos.
    auto toWorld = [&](double lx, double ly, double lz,
                       double g, double pullZ,
                       double ex, double ey, double ez,
                       double out[3]) {
        const double pz = lz + pullZ;
        const double rx = lx * ct + pz * st;
        const double rz = -lx * st + pz * ct;
        out[0] = ex + rx * g - cameraX;
        out[1] = ey + ly * g - cameraY;
        out[2] = ez + rz * g - cameraZ;
    };
    auto emitLayer = [&](std::vector<float>& verts, const double p[4][3],
                         const float uvs[4][2]) {
        const int tris[6] = {0, 1, 2, 0, 2, 3};
        for (int i : tris) {
            verts.push_back(static_cast<float>(p[i][0]));
            verts.push_back(static_cast<float>(p[i][1]));
            verts.push_back(static_cast<float>(p[i][2]));
            verts.push_back(uvs[i][0]);
            verts.push_back(uvs[i][1]);
            verts.push_back(-1.0f);
            verts.push_back(0.0f);
            verts.push_back(0.0f);
            verts.push_back(0.0f);
        }
    };

    for (const auto* animal : burning) {
        if (!animal || animal->isDead() || !animal->isOnFire()) continue;
        const Math::Box box = animal->getBoundingBox();
        const double ex = animal->getX();
        const double ey = animal->getY();
        const double ez = animal->getZ();
        const double g = (box.x2 - box.x1) * 1.4;
        const double height = box.y2 - box.y1;
        if (g <= 1.0e-4 || height <= 1.0e-4) continue;
        double j = height / g;
        double k = ey - box.y1;
        const double pullZ = -0.3 + static_cast<int>(j) * 0.02;
        double h = 0.5;
        double l = 0.0;
        int m = 0;
        while (j > 0.0) {
            // Java: m%2 picks the sprite, m/2%2==0 swaps U.
            const bool flipU = (m / 2) % 2 == 0;
            const float uRight = flipU ? 0.0f : 1.0f;
            const float uLeft = flipU ? 1.0f : 0.0f;
            // Quad corners in local space (Java vertex order):
            // bottom verts sample the image bottom (v=0 after our
            // row-flipped upload), top verts v=1.
            const double lc[4][3] = {
                { h,    -k,     l},
                {-h,    -k,     l},
                {-h, 1.4 - k,    l},
                { h,  1.4 - k,    l},
            };
            const bool evenLayer = (m % 2) == 0;
            const float vBot = evenLayer ? vBot0 : vBot1;
            const float vTop = evenLayer ? vTop0 : vTop1;
            const float uvs[4][2] = {
                {uRight, vBot}, {uLeft, vBot},
                {uLeft, vTop},  {uRight, vTop},
            };
            double p[4][3];
            for (int c = 0; c < 4; ++c) {
                toWorld(lc[c][0], lc[c][1], lc[c][2], g, pullZ,
                        ex, ey, ez, p[c]);
            }
            auto& verts = evenLayer ? fxVertices_ : oddVertices;
            emitLayer(verts, p, uvs);
            j -= 0.45;
            k -= 0.45;
            h *= 0.9;
            l += 0.03;
            ++m;
        }
    }

    auto drawBatch = [&](std::vector<float>& verts, const char* tex) {
        if (verts.empty()) return;
        if (!textures_->getTexture(tex)) textures_->loadTexture(tex);
        glBindBuffer(GL_ARRAY_BUFFER, dragonVertexBuffer_);
        glBufferData(GL_ARRAY_BUFFER,
            static_cast<GLsizeiptr>(verts.size() * sizeof(float)),
            verts.data(), GL_STREAM_DRAW);
        setVertexAttribs();
        const float instance[12] = {0.0f, 0.0f, 0.0f, 0.0f,
                                   0.0f, 0.0f, 0.0f, -1.0f, 1.0f,
                                   1.0f, 1.0f, 0.0f};
        glBindBuffer(GL_ARRAY_BUFFER, instanceBuffer_);
        glBufferData(GL_ARRAY_BUFFER, sizeof(instance), instance,
                     GL_STREAM_DRAW);
        setInstanceAttribs();
        glDepthMask(GL_FALSE);
        textures_->bindTexture(tex);
        if (const auto* bound = textures_->getTexture(tex)) {
            glBindTexture(GL_TEXTURE_2D, bound->getId());
            glGenerateMipmap(GL_TEXTURE_2D);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER,
                            GL_LINEAR_MIPMAP_LINEAR);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        }
        glDrawArraysInstanced(GL_TRIANGLES, 0,
            static_cast<GLsizei>(verts.size() / 9), 1);
        glDepthMask(GL_TRUE);
    };
    drawBatch(fxVertices_, "minecraft/textures/block/fire_0.png");
    drawBatch(oddVertices, "minecraft/textures/block/fire_1.png");
    (void)viewProjection;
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
    if (dragonVertexBuffer_ != 0) {
        glDeleteBuffers(1, &dragonVertexBuffer_);
        dragonVertexBuffer_ = 0;
    }
    if (vertexArray_ != 0) {
        glDeleteVertexArrays(1, &vertexArray_);
        vertexArray_ = 0;
    }
    textures_.reset();
    program_.reset();
}

} // namespace Render
