#include "render/BlockRenderer.h"

#include "block/Blocks.h"
#include "render/BlockModelResolver.h"
#include "render/Camera.h"
#include "render/ShaderProgram.h"
#include "render/TextureManager.h"
#include "util/Logger.h"
#include "util/text/JsonValue.h"
#include "world/gen/BiomeRegistry.h"

#if defined(__APPLE__)
#define GL_SILENCE_DEPRECATION
#include <OpenGL/gl3.h>
#else
#include <GL/glew.h>
#endif

#include <png.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <fstream>
#include <limits>
#include <sstream>
#include <map>
#include <mutex>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <utility>

namespace Render {
namespace {

// JS_CHUNK_DEBUG=1 traces chunk mesh requests/uploads alongside the
// network-layer ChunkNet logs.
bool chunkMeshTraceEnabled() {
    static const bool enabled = std::getenv("JS_CHUNK_DEBUG") != nullptr;
    return enabled;
}

constexpr const char* BLOCK_VERTEX_SHADER = R"glsl(#version 330 core
layout (location = 0) in vec3 position;
layout (location = 1) in vec2 textureCoordinate;
layout (location = 2) in vec3 blockTint;
uniform mat4 viewProjection;
uniform vec2 uvOffset;
out vec2 uv;
out vec3 tint;
void main() {
    gl_Position = viewProjection * vec4(position, 1.0);
    uv = textureCoordinate + uvOffset;
    tint = blockTint;
}
)glsl";

constexpr const char* BLOCK_FRAGMENT_SHADER = R"glsl(#version 330 core
in vec2 uv;
in vec3 tint;
uniform sampler2D blockTexture;
uniform float materialOpacity;
out vec4 fragmentColor;
void main() {
    vec4 texel = texture(blockTexture, uv);
    if (texel.a < 0.1) discard;
    fragmentColor = vec4(texel.rgb * tint, texel.a * materialOpacity);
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
bool isChunkVisible(const Camera::Matrix4& matrix, int chunkX, int chunkZ) {
    const float minX = static_cast<float>(chunkX * 16);
    const float maxX = minX + 16.0f;
    const float minZ = static_cast<float>(chunkZ * 16);
    const float maxZ = minZ + 16.0f;
    bool outsideLeft = true;
    bool outsideRight = true;
    bool outsideBottom = true;
    bool outsideTop = true;
    bool outsideNear = true;
    bool outsideFar = true;

    for (int ySide = 0; ySide < 2; ++ySide) {
        const float y = ySide == 0 ? 0.0f : 256.0f;
        for (int zSide = 0; zSide < 2; ++zSide) {
            const float z = zSide == 0 ? minZ : maxZ;
            for (int xSide = 0; xSide < 2; ++xSide) {
                const float x = xSide == 0 ? minX : maxX;
                const float clipX = matrix[0] * x + matrix[4] * y + matrix[8] * z + matrix[12];
                const float clipY = matrix[1] * x + matrix[5] * y + matrix[9] * z + matrix[13];
                const float clipZ = matrix[2] * x + matrix[6] * y + matrix[10] * z + matrix[14];
                const float clipW = matrix[3] * x + matrix[7] * y + matrix[11] * z + matrix[15];
                outsideLeft &= clipX < -clipW;
                outsideRight &= clipX > clipW;
                outsideBottom &= clipY < -clipW;
                outsideTop &= clipY > clipW;
                outsideNear &= clipZ < -clipW;
                outsideFar &= clipZ > clipW;
            }
        }
    }
    return !(outsideLeft || outsideRight || outsideBottom || outsideTop || outsideNear || outsideFar);
}

// Materials with the high bit set encode (blockId, face) pairs resolved from
// the block model JSONs; plain values below it are raw block ids.
constexpr std::uint16_t MATERIAL_FACE_BIT = 0x8000u;
std::vector<render::BlockModelTextures> g_blockModels;
// Lazily-resolved models for state-variant block ids (registered after
// initialize() by world generation / template placement).
std::unordered_map<std::uint16_t, render::BlockModelTextures> g_variantModels;
std::mutex g_variantModelsMutex;
// Animation-strip info for fluid textures, keyed by texture path. Frame
// geometry follows Java's Sprite.getDimensions: frame size defaults to
// min(imageW, imageH) unless the .mcmeta overrides it; frames are laid out
// row-major across the strip.
struct FluidAnim {
    float frameU = 1.0f;
    float frameV = 1.0f;
    int framesPerRow = 1;
    int frameCount = 1;
    int ticksPerFrame = 1;  // .mcmeta frametime, in 20tps ticks (default 1)
    std::vector<int> frameList;  // explicit frames sequence, empty = linear
};
std::unordered_map<std::string, FluidAnim> g_fluidAnim;

// Builds strip-frame info for a fluid texture: frame size follows Java's
// Sprite.getDimensions (explicit .mcmeta width/height, else min(w,h)
// square), and timing/sequence come from the .mcmeta "animation" object.
FluidAnim loadFluidAnim(TextureManager* textures,
                        const std::filesystem::path& assetRoot,
                        const std::string& path) {
    FluidAnim anim;
    const TextureManager::Texture* tex = textures->getTexture(path);
    if (!tex || tex->getWidth() <= 0 || tex->getHeight() <= 0) return anim;
    const int imgW = tex->getWidth();
    const int imgH = tex->getHeight();

    int metaW = -1, metaH = -1, frametime = 1;
    Texts::JsonValue::Array frameList;
    const std::filesystem::path metaPath = assetRoot / (path + ".mcmeta");
    std::ifstream metaFile(metaPath);
    if (metaFile) {
        std::stringstream buffer;
        buffer << metaFile.rdbuf();
        try {
            const Texts::JsonValue root = Texts::JsonValue::parse(buffer.str());
            if (root.isObject() && root.contains("animation") &&
                root.at("animation").isObject()) {
                const Texts::JsonValue& animation = root.at("animation");
                if (animation.contains("frametime"))
                    frametime = std::max(1, static_cast<int>(
                        animation.at("frametime").asNumber()));
                if (animation.contains("width"))
                    metaW = static_cast<int>(animation.at("width").asNumber());
                if (animation.contains("height"))
                    metaH = static_cast<int>(animation.at("height").asNumber());
                if (animation.contains("frames") &&
                    animation.at("frames").isArray()) {
                    for (const Texts::JsonValue& f : animation.at("frames").asArray())
                        frameList.push_back(static_cast<int>(f.asNumber()));
                }
            }
        } catch (...) {
        }
    }

    int frameW, frameH;
    if (metaW > 0 && metaH > 0) { frameW = metaW; frameH = metaH; }
    else if (metaW > 0) { frameW = metaW; frameH = imgH; }
    else if (metaH > 0) { frameW = imgW; frameH = metaH; }
    else { frameW = frameH = std::min(imgW, imgH); }
    if (frameW <= 0 || frameH <= 0 || imgW % frameW != 0 || imgH % frameH != 0) {
        frameW = imgW; frameH = imgH;
    }
    anim.frameU = static_cast<float>(frameW) / imgW;
    anim.frameV = static_cast<float>(frameH) / imgH;
    anim.framesPerRow = imgW / frameW;
    anim.frameCount = anim.framesPerRow * (imgH / frameH);
    anim.ticksPerFrame = frametime;
    for (const Texts::JsonValue& f : frameList) anim.frameList.push_back(
        static_cast<int>(f.asNumber()));
    return anim;
}

// Asset root captured at initialize() so static mesh builders can locate
// .mcmeta files for animated block textures (fire, nether_portal, kelp...).
std::filesystem::path g_animAssetRoot;

// Lazily-resolved animation info for non-fluid block textures, keyed by the
// resolved "minecraft/textures/..." path. Values are heap-held so pointers
// stay valid across unordered_map rehashes; misses are cached separately.
std::mutex g_blockAnimMutex;
std::unordered_map<std::string, std::unique_ptr<FluidAnim>> g_blockAnim;
std::unordered_set<std::string> g_blockAnimMiss;

bool pngHeaderSize(const std::filesystem::path& path, int& width, int& height) {
    std::ifstream input(path, std::ios::binary);
    if (!input) return false;
    unsigned char header[24];
    input.read(reinterpret_cast<char*>(header), sizeof(header));
    if (!input || header[0] != 0x89 || header[1] != 'P' ||
        header[2] != 'N' || header[3] != 'G') return false;
    width = (header[16] << 24) | (header[17] << 16) | (header[18] << 8) | header[19];
    height = (header[20] << 24) | (header[21] << 16) | (header[22] << 8) | header[23];
    return width > 0 && height > 0;
}

// Returns animation info for a block texture, or nullptr when the texture
// has no .mcmeta "animation" (Java only animates textures that declare it).
// Safe to call from chunk-mesh worker threads.
const FluidAnim* blockAnimForTexture(const std::string& path) {
    if (path.empty() || g_animAssetRoot.empty()) return nullptr;
    {
        std::lock_guard<std::mutex> lock(g_blockAnimMutex);
        if (const auto it = g_blockAnim.find(path); it != g_blockAnim.end())
            return it->second.get();
        if (g_blockAnimMiss.count(path) != 0) return nullptr;
    }

    const std::filesystem::path imagePath = g_animAssetRoot / path;
    int imgW = 0, imgH = 0;
    if (!pngHeaderSize(imagePath, imgW, imgH)) {
        std::lock_guard<std::mutex> lock(g_blockAnimMutex);
        g_blockAnimMiss.insert(path);
        return nullptr;
    }

    int metaW = -1, metaH = -1, frametime = 1;
    Texts::JsonValue::Array frameList;
    bool animated = false;
    const std::filesystem::path metaPath = g_animAssetRoot / (path + ".mcmeta");
    std::ifstream metaFile(metaPath);
    if (metaFile) {
        std::stringstream buffer;
        buffer << metaFile.rdbuf();
        try {
            const Texts::JsonValue root = Texts::JsonValue::parse(buffer.str());
            if (root.isObject() && root.contains("animation") &&
                root.at("animation").isObject()) {
                animated = true;
                const Texts::JsonValue& animation = root.at("animation");
                if (animation.contains("frametime"))
                    frametime = std::max(1, static_cast<int>(
                        animation.at("frametime").asNumber()));
                if (animation.contains("width"))
                    metaW = static_cast<int>(animation.at("width").asNumber());
                if (animation.contains("height"))
                    metaH = static_cast<int>(animation.at("height").asNumber());
                if (animation.contains("frames") &&
                    animation.at("frames").isArray()) {
                    for (const Texts::JsonValue& f : animation.at("frames").asArray())
                        frameList.push_back(static_cast<int>(f.asNumber()));
                }
            }
        } catch (...) {
        }
    }

    std::lock_guard<std::mutex> lock(g_blockAnimMutex);
    if (!animated) {
        g_blockAnimMiss.insert(path);
        return nullptr;
    }
    auto anim = std::make_unique<FluidAnim>();
    int frameW, frameH;
    if (metaW > 0 && metaH > 0) { frameW = metaW; frameH = metaH; }
    else if (metaW > 0) { frameW = metaW; frameH = imgH; }
    else if (metaH > 0) { frameW = imgW; frameH = metaH; }
    else { frameW = frameH = std::min(imgW, imgH); }
    if (frameW <= 0 || frameH <= 0 || imgW % frameW != 0 || imgH % frameH != 0) {
        frameW = imgW; frameH = imgH;
    }
    anim->frameU = static_cast<float>(frameW) / imgW;
    anim->frameV = static_cast<float>(frameH) / imgH;
    anim->framesPerRow = imgW / frameW;
    anim->frameCount = anim->framesPerRow * (imgH / frameH);
    anim->ticksPerFrame = frametime;
    for (const Texts::JsonValue& f : frameList)
        anim->frameList.push_back(static_cast<int>(f.asNumber()));
    const FluidAnim* result = anim.get();
    g_blockAnim.emplace(path, std::move(anim));
    return result;
}

// Scales face UVs down to a single animation frame; the per-batch uvOffset
// uniform then selects the current frame at draw time (same scheme fluids
// use). Without this, an animated strip texture is sampled across all of
// its frames at once — the "sliced" fire look.
void scaleUvsForTextureAnim(std::array<std::array<float, 2>, 4>& uvs,
                            const std::string& texturePath) {
    const FluidAnim* anim = blockAnimForTexture(texturePath);
    if (!anim) return;
    for (auto& uv : uvs) {
        uv[0] *= anim->frameU;
        uv[1] *= anim->frameV;
    }
}

// Returns the resolved model entry for a raw block id. In-range base
// blocks use g_blockModels; state variants (Blocks::stateKeyOf) resolve
// lazily through BlockModelResolver::forBlockState.
const render::BlockModelTextures* modelEntryFor(std::uint16_t block) {
    // Fast path: resolved base-block model — no locking, same cost as the
    // old direct g_blockModels[] lookup (called millions of times per mesh).
    if (block < g_blockModels.size() && g_blockModels[block].resolved)
        return &g_blockModels[block];
    std::lock_guard<std::mutex> lock(g_variantModelsMutex);
    if (const auto it = g_variantModels.find(block); it != g_variantModels.end())
        return it->second.resolved ? &it->second : nullptr;
    const std::string stateKey =
        block::Blocks::stateKeyOf(static_cast<block::BlockId>(block));
    if (stateKey.empty()) {
        g_variantModels.emplace(block, render::BlockModelTextures{});
        return nullptr;
    }
    const std::string name = block::Blocks::getName(static_cast<block::BlockId>(block));
    auto& entry = g_variantModels[block];
    entry = render::BlockModelResolver::forBlockState(name, stateKey);
    if (!entry.resolved) entry = render::BlockModelResolver::forBlock(name);
    return entry.resolved ? &entry : nullptr;
}

// Texture-keyed materials for model faces whose texture differs from the
// canonical per-direction entry->faces[dir] — e.g. grass_block's tinted
// grass_block_side_overlay element, which must bind a different sprite than
// the dirt side it is coplanar with. Ids live below MATERIAL_FACE_BIT so
// blockIdFromMaterial can still recover the source block for translucency.
std::unordered_map<std::string, std::uint16_t> g_texMaterialIds;
std::unordered_map<std::uint16_t, std::uint16_t> g_texMaterialBlock;
std::unordered_map<std::uint16_t, std::string> g_texMaterialTexture;
std::uint16_t g_nextTexMaterial = 0x4000;
// Mesh builds run on worker threads while the render thread reads these
// maps every frame in textureForMaterial — all access must be serialized.
std::mutex g_texMaterialMutex;

std::uint16_t blockIdFromMaterial(std::uint16_t material) {
    if ((material & MATERIAL_FACE_BIT) != 0)
        return static_cast<std::uint16_t>((material & ~MATERIAL_FACE_BIT) / 8u);
    std::lock_guard<std::mutex> lock(g_texMaterialMutex);
    if (const auto it = g_texMaterialBlock.find(material);
        it != g_texMaterialBlock.end())
        return it->second;
    return material;
}

std::uint16_t materialFor(std::uint16_t block, int face) {
    if (const render::BlockModelTextures* entry = modelEntryFor(block)) {
        if (entry->uniform) return block;
        return static_cast<std::uint16_t>(
            MATERIAL_FACE_BIT | (block * 8u + static_cast<std::uint16_t>(face)));
    }
    return block;
}

// Java FluidRenderer sprite selection: sprites[0]=still, sprites[1]=flow.
// Side faces always use the flow sprite; the bottom always uses still; the
// top uses still only for the sourceless (no-flow) case, i.e. the base id.
// Face indices match the mesh face order: 0 up, 1 down, 2-5 sides.
std::string fluidTexturePath(std::uint16_t block, int face) {
    const std::string& name =
        block::Blocks::get(static_cast<block::BlockId>(block)).name;
    const bool lava = name.find("lava") != std::string::npos;
    const bool stillBlock = block::Blocks::stateKeyOf(
        static_cast<block::BlockId>(block)).empty();
    const bool useStill = face == 1 || (face == 0 && stillBlock);
    return "minecraft/textures/block/" + std::string(lava ? "lava_" : "water_") +
           (useStill ? "still" : "flow") + ".png";
}

// Fluids always emit face-encoded materials so each face can bind its own
// still/flow texture (Java renders sprites[0]/sprites[1] per face).
std::uint16_t fluidMaterialFor(std::uint16_t block, int face) {
    return static_cast<std::uint16_t>(
        MATERIAL_FACE_BIT | (block * 8u + static_cast<std::uint16_t>(face)));
}

std::uint16_t materialForElementFace(std::uint16_t block, int dir,
                                     const std::string& texture,
                                     const render::BlockModelTextures* entry) {
    if (texture.empty() || (dir < 6 && texture == entry->faces[dir])) {
        // Caller already resolved `entry` — skip materialFor's redundant
        // modelEntryFor lookup (runs once per emitted face).
        if (entry->uniform) return block;
        return static_cast<std::uint16_t>(
            MATERIAL_FACE_BIT | (block * 8u + static_cast<std::uint16_t>(dir)));
    }
    std::lock_guard<std::mutex> lock(g_texMaterialMutex);
    const std::string key = std::to_string(block) + "|" + std::to_string(dir) +
                            "|" + texture;
    if (const auto it = g_texMaterialIds.find(key); it != g_texMaterialIds.end())
        return it->second;
    const std::uint16_t id = g_nextTexMaterial++;
    g_texMaterialIds.emplace(key, id);
    g_texMaterialBlock[id] = block;
    g_texMaterialTexture[id] = texture;
    return id;
}

std::string textureForMaterial(std::uint16_t material) {
    {
        std::lock_guard<std::mutex> lock(g_texMaterialMutex);
        if (const auto it = g_texMaterialTexture.find(material);
            it != g_texMaterialTexture.end())
            return it->second;
    }
    if ((material & MATERIAL_FACE_BIT) != 0) {
        const std::uint16_t raw = material & ~MATERIAL_FACE_BIT;
        const std::uint16_t block = static_cast<std::uint16_t>(raw / 8u);
        const int face = raw % 8u;
        if (const render::BlockModelTextures* entry = modelEntryFor(block)) {
            if (face < 6 && !entry->faces[face].empty()) {
                return entry->faces[face];
            }
        }
        // Fluids have no model faces; pick still/flow per Java's
        // FluidRenderer sprite rule (see fluidTexturePath).
        if (block::Blocks::get(static_cast<block::BlockId>(block)).fluid)
            return fluidTexturePath(block, face);
        return "minecraft/textures/block/stone.png";
    }
    // Fluids pick their texture by state like Java's FluidRenderer
    // (sprites[0]=still, sprites[1]=flow): the base id is the still
    // source; level/falling variants get the flowing texture.
    {
        const block::BlockDefinition& def =
            block::Blocks::fromRawId(material);
        if (def.fluid) {
            const bool still = block::Blocks::stateKeyOf(
                static_cast<block::BlockId>(material)).empty();
            const std::string suffix = still ? "still" : "flow";
            if (def.name.find("lava") != std::string::npos)
                return "minecraft/textures/block/lava_" + suffix + ".png";
            return "minecraft/textures/block/water_" + suffix + ".png";
        }
    }
    if (const render::BlockModelTextures* entry = modelEntryFor(material)) {
        if (!entry->primary.empty()) {
            return entry->primary;
        }
    }
    if (material == static_cast<std::uint16_t>(block::BlockId::WATER)) {
        return "minecraft/textures/block/water_still.png";
    }
    if (material == static_cast<std::uint16_t>(block::BlockId::SNOW_BLOCK)) {
        return "minecraft/textures/block/snow.png";
    }
    if (material == static_cast<std::uint16_t>(block::BlockId::MYCELIUM)) {
        return "minecraft/textures/block/mycelium_top.png";
    }
    if (material == static_cast<std::uint16_t>(block::BlockId::GLASS_PANE)) {
        return "minecraft/textures/block/glass_pane_top.png";
    }
    if (material == static_cast<std::uint16_t>(block::BlockId::DOOR)) {
        return "minecraft/textures/block/oak_door_bottom.png";
    }
    const std::string resourceName = block::Blocks::get(static_cast<block::BlockId>(material)).name;
    const std::size_t separator = resourceName.find(':');
    const std::string name = separator == std::string::npos ? resourceName : resourceName.substr(separator + 1);
    // Blocks without a same-named texture use a dedicated face/stage texture.
    static const std::unordered_map<std::string, std::string> textureOverrides = {
        {"wheat", "wheat_stage7"}, {"carrots", "carrots_stage3"},
        {"potatoes", "potatoes_stage3"}, {"beetroots", "beetroots_stage3"},
        {"sweet_berry_bush", "sweet_berry_bush_stage3"},
        {"dropper", "dropper_front"}, {"jukebox", "jukebox_side"}, {"tnt", "tnt_side"},
        {"daylight_detector", "daylight_detector_top"}, {"comparator", "comparator_on"},
        {"furnace", "furnace_front"}, {"smoker", "smoker_front"},
        {"blast_furnace", "blast_furnace_front"}, {"crafting_table", "crafting_table_top"},
        {"enchanting_table", "enchanting_table_top"}, {"hopper", "hopper_outside"},
        {"cartography_table", "cartography_table_top"}, {"fletching_table", "fletching_table_front"},
        {"loom", "loom_front"}, {"stonecutter", "stonecutter_top"},
        {"grindstone", "grindstone_side"}, {"composter", "composter_side"},
        {"cauldron", "cauldron_side"}, {"barrel", "barrel_side"}, {"bell", "bell_side"},
        {"end_portal_frame", "end_portal_frame_top"},
        {"sunflower", "sunflower_top"}, {"peony", "peony_top"},
    };
    if (const auto it = textureOverrides.find(name); it != textureOverrides.end()) {
        return "minecraft/textures/block/" + it->second + ".png";
    }
    return "minecraft/textures/block/" + name + ".png";
}

bool isTranslucentMaterial(std::uint16_t material) {
    const std::uint16_t block = blockIdFromMaterial(material);
    if (block == static_cast<std::uint16_t>(block::BlockId::GLASS_PANE)) return true;
    const std::string& name = block::Blocks::get(static_cast<block::BlockId>(block)).name;
    // Water level variants share the "minecraft:water" name; lava stays
    // opaque like Java (it is not a translucent fluid). The nether portal
    // renders in Java's RenderLayer.TRANSLUCENT too.
    return name.find("glass") != std::string::npos || name == "minecraft:ice" ||
           name == "minecraft:water" || name == "minecraft:flowing_water" ||
           name == "minecraft:nether_portal" || name == "minecraft:end_portal";
}

float opacityForMaterial(std::uint16_t material) {
    const std::string& name =
        block::Blocks::get(static_cast<block::BlockId>(blockIdFromMaterial(material))).name;
    // Java FluidRenderer emits alpha=1.0 for water — the fluid renders in the
    // translucent layer but is effectively opaque. Only truly see-through
    // blocks (glass, ice) get reduced opacity.
    if (name == "minecraft:water") return 1.0f;
    if (name == "minecraft:ice") return 0.62f;
    if (name == "minecraft:nether_portal") return 0.6f;
    if (name == "minecraft:end_portal") return 0.6f;
    return 0.48f;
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

void appendBoxQuads(std::vector<float>& vertices, float x0, float y0, float z0,
                    float x1, float y1, float z1, const Vec3& tint, bool includeBottom) {
    appendQuad(vertices, {{{x0, y1, z0}, {x0, y1, z1}, {x1, y1, z1}, {x1, y1, z0}}}, tint);
    if (includeBottom) {
        appendQuad(vertices, {{{x0, y0, z1}, {x0, y0, z0}, {x1, y0, z0}, {x1, y0, z1}}}, tint);
    }
    appendQuad(vertices, {{{x0, y0, z1}, {x1, y0, z1}, {x1, y1, z1}, {x0, y1, z1}}}, tint);
    appendQuad(vertices, {{{x1, y0, z0}, {x0, y0, z0}, {x0, y1, z0}, {x1, y1, z0}}}, tint);
    appendQuad(vertices, {{{x1, y0, z1}, {x1, y0, z0}, {x1, y1, z0}, {x1, y1, z1}}}, tint);
    appendQuad(vertices, {{{x0, y0, z0}, {x0, y0, z1}, {x0, y1, z1}, {x0, y1, z0}}}, tint);
}

// UV axis mapping per direction (kDirections order: up,down,west,east,north,south).
// uAxis/vAxis are 0=x,1=y,2=z; sign -1 flips the texture direction so it reads
// correctly from outside the face, like Java's FaceBakery.
struct FaceUvAxes { int uAxis, vAxis; float uSign, vSign; };
constexpr FaceUvAxes kFaceUvAxes[6] = {
    {0, 2,  1.0f,  1.0f},  // up:    u=+x, v=+z
    {0, 2,  1.0f, -1.0f},  // down:  u=+x, v=-z
    {2, 1,  1.0f,  1.0f},  // west:  u=+z, v=+y
    {2, 1, -1.0f,  1.0f},  // east:  u=-z, v=+y
    {0, 1, -1.0f,  1.0f},  // north: u=-x, v=+y
    {0, 1,  1.0f,  1.0f},  // south: u=+x, v=+y
};

// Corner order mirrors the full-cube faces[] arrays in buildChunkMesh.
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

void appendElementQuad(std::vector<float>& vertices, const std::array<Vec3, 4>& corners,
                       const std::array<std::array<float, 2>, 4>& uvs, const Vec3& tint) {
    const int order[6] = {0, 1, 2, 0, 2, 3};
    for (const int i : order) {
        appendVertex(vertices, corners[i], uvs[i][0], uvs[i][1], tint);
    }
}

// Emits one model element's faces for a solid block. Returns quantized
// (axis, planeCoord, dir) keys so callers can drop coplanar duplicates.
struct EmittedPlane { int axis, coord, dir; };

float axisParam(float value, float lo, float hi, float sign) {
    if (hi - lo < 1e-6f) return 0.0f;
    const float t = (value - lo) / (hi - lo);
    return sign < 0.0f ? 1.0f - t : t;
}

bool isCrossPlantName(const std::string& name) {
    static const char* tokens[] = {
        "grass", "fern", "flower", "bush", "wheat", "carrot", "potato",
        "beetroot", "sapling", "seagrass", "kelp", "lily", "mushroom",
        "dead_bush", "sweet_berry", "melon_stem", "pumpkin_stem", "cocoa",
        "sugar_cane", "bamboo", "vine", "roots", "sprouts", "blossom",
        "dripleaf", "pitcher", "torchflower", "dandelion", "poppy",
        "orchid", "allium", "azure_bluet", "tulip", "oxeye_daisy",
        "cornflower", "wither_rose", "cobweb"
    };
    for (const char* token : tokens) {
        if (name.find(token) != std::string::npos) return true;
    }
    return false;
}

bool isFlatDecorName(const std::string& name) {
    return name == "rail" ||
           (name.size() > 5 && name.compare(name.size() - 5, 5, "_rail") == 0) ||
           name.find("pressure_plate") != std::string::npos ||
           name.find("carpet") != std::string::npos ||
           name == "lily_pad" || name.find("snow_layer") != std::string::npos;
}

// Non-solid blocks (plants, torches, rails, ...) render as Java-style
// decorative geometry instead of a full cube: crossed quads for plants,
// a thin plate for flat blocks, and a small centered box otherwise.
void appendNonSolidBlock(std::map<std::uint16_t, std::vector<float>>& materialVertices,
                         std::uint16_t block, int chunkX, int chunkZ, int x, int y, int z,
                         const Vec3& tint) {
    const std::string fullName = block::Blocks::get(static_cast<block::BlockId>(block)).name;
    const std::string name = fullName.substr(fullName.find(':') + 1);
    auto& vertices = materialVertices[block];
    const float minX = static_cast<float>(chunkX * 16 + x - 1);
    const float minY = static_cast<float>(y);
    const float minZ = static_cast<float>(chunkZ * 16 + z - 1);
    const float maxX = minX + 1.0f;
    const float maxY = minY + 1.0f;
    const float maxZ = minZ + 1.0f;

    if (isCrossPlantName(name)) {
        appendQuad(vertices, {{{minX, minY, minZ}, {maxX, minY, maxZ},
                               {maxX, maxY, maxZ}, {minX, maxY, minZ}}}, tint);
        appendQuad(vertices, {{{maxX, minY, minZ}, {minX, minY, maxZ},
                               {minX, maxY, maxZ}, {maxX, maxY, minZ}}}, tint);
    } else if (isFlatDecorName(name)) {
        appendBoxQuads(vertices, minX, minY, minZ, maxX, minY + 0.125f, maxZ, tint, false);
    } else {
        const bool torchLike = name.find("torch") != std::string::npos;
        const float inset = torchLike ? 0.4375f : 0.3125f;
        const float top = torchLike ? 0.75f : 0.625f;
        appendBoxQuads(vertices, minX + inset, minY, minZ + inset,
                       maxX - inset, minY + top, maxZ - inset, tint, false);
    }
}

std::uint32_t colorFromImage(const png_image& image, const std::vector<png_byte>& pixels, int x, int y) {
    const std::size_t index = (static_cast<std::size_t>(y) * image.width + x) * 4;
    return (static_cast<std::uint32_t>(pixels[index]) << 16) |
           (static_cast<std::uint32_t>(pixels[index + 1]) << 8) |
           static_cast<std::uint32_t>(pixels[index + 2]);
}

std::array<float, 3> colorComponents(std::uint32_t color) {
    constexpr float scale = 1.0f / 255.0f;
    return {static_cast<float>((color >> 16) & 0xff) * scale,
            static_cast<float>((color >> 8) & 0xff) * scale,
            static_cast<float>(color & 0xff) * scale};
}

// Java's BiomeColors.getGrassColor/getFoliageColor: sample the 256x256
// colormap at ((1-temp)*255, (1-rainfall*temp)*255) per biome.
void loadColormap(const std::filesystem::path& path,
                  std::array<std::uint32_t, 256>& out) {
    out.fill(0xFFFFFFu);
    png_image image{};
    image.version = PNG_IMAGE_VERSION;
    if (!png_image_begin_read_from_file(&image, path.string().c_str())) return;
    image.format = PNG_FORMAT_RGBA;
    std::vector<png_byte> pixels(PNG_IMAGE_SIZE(image));
    if (image.width == 256 && image.height == 256 &&
        png_image_finish_read(&image, nullptr, pixels.data(), 0, nullptr)) {
        for (const world::gen::BiomeDefinition& biome : world::gen::BiomeRegistry::all()) {
            const double temperature = std::clamp(static_cast<double>(biome.temperature), 0.0, 1.0);
            const double downfall = std::clamp(static_cast<double>(biome.rainfall), 0.0, 1.0);
            const int x = static_cast<int>((1.0 - temperature) * 255.0);
            const int y = static_cast<int>((1.0 - downfall * temperature) * 255.0);
            out[biome.id] = colorFromImage(image, pixels, x, y);
        }
    }
    png_image_free(&image);
}

// Port of Java's BlockColors.create() registrations: which dynamic color a
// tintindexed face gets. Returns white when the block has no provider
// (Java returns -1 -> face renders untinted).
Vec3 tintColorFor(const std::string& name, std::uint8_t biomeId,
                  const std::array<std::uint32_t, 256>& foliageColors,
                  const std::array<std::uint32_t, 256>& grassColors) {
    const std::string shortName = name.substr(name.find(':') + 1);
    if (shortName == "spruce_leaves") return colorComponents(0x619961);
    if (shortName == "birch_leaves") return colorComponents(8431445);
    if (shortName == "vine" || shortName == "oak_leaves" ||
        shortName == "jungle_leaves" || shortName == "acacia_leaves" ||
        shortName == "dark_oak_leaves")
        return colorComponents(foliageColors[biomeId]);
    if (shortName == "grass_block" || shortName == "fern" ||
        shortName == "grass" || shortName == "potted_fern" ||
        shortName == "tall_grass" || shortName == "large_fern" ||
        shortName == "sugar_cane")
        return colorComponents(grassColors[biomeId]);
    if (shortName == "lily_pad") return colorComponents(2129968);
    if (shortName == "attached_melon_stem" || shortName == "attached_pumpkin_stem")
        return colorComponents(14731036);
    if (shortName == "melon_stem" || shortName == "pumpkin_stem")
        return colorComponents(0x00FF00); // StemBlock.AGE=0 default
    return {1.0f, 1.0f, 1.0f};
}

}

BlockRenderer::BlockRenderer() = default;
BlockRenderer::~BlockRenderer() { shutdown(); }

void BlockRenderer::initialize(const std::filesystem::path& assetRoot) {
    if (initialized_) return;
    assetRoot_ = assetRoot;
    g_animAssetRoot = assetRoot;
    textures_ = std::make_unique<TextureManager>(assetRoot);
    program_ = std::make_unique<ShaderProgram>(BLOCK_VERTEX_SHADER, BLOCK_FRAGMENT_SHADER);
    skyProgram_ = std::make_unique<ShaderProgram>(SKY_VERTEX_SHADER, SKY_FRAGMENT_SHADER);
    foliageColors_.fill(4764952);
    grassColors_.fill(0x91BD59u);
    loadColormap(assetRoot_ / "minecraft/textures/colormap/foliage.png", foliageColors_);
    loadColormap(assetRoot_ / "minecraft/textures/colormap/grass.png", grassColors_);
    glGenVertexArrays(1, &vertexArray_);
    glBindVertexArray(vertexArray_);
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
    for (int stage = 0; stage < 10; ++stage) {
        textures_->loadTexture("minecraft/textures/block/destroy_stage_" + std::to_string(stage) + ".png");
    }
    glGenVertexArrays(1, &breakingVertexArray_);
    glGenBuffers(1, &breakingVertexBuffer_);
    // Resolve every registered block's textures from the Java-style
    // blockstates/models JSON assets (same paths as the reference assets).
    render::BlockModelResolver::initialize(assetRoot_);
    g_blockModels.assign(block::Blocks::count(), {});
    for (const block::BlockDefinition& definition : block::Blocks::all()) {
        const auto raw = static_cast<std::uint16_t>(definition.id);
        if (raw >= g_blockModels.size()) continue;
        // State-variant entries share the base block's name but carry a
        // non-empty state key; they must resolve per-state through
        // modelEntryFor's forBlockState path, not the default forBlock
        // model (otherwise e.g. eye-filled portal frames render unfilled).
        if (!block::Blocks::stateKeyOf(
                static_cast<block::BlockId>(raw)).empty())
            continue;
        g_blockModels[raw] = render::BlockModelResolver::forBlock(definition.name);
    }
    // Fluid textures are animation strips; record frame geometry and
    // timing (from the sibling .mcmeta, like Java's Sprite animation).
    g_fluidAnim.clear();
    for (const block::BlockDefinition& definition : block::Blocks::all()) {
        if (!definition.fluid) continue;
        const bool lava = definition.name.find("lava") != std::string::npos;
        const std::string base = lava ? "lava" : "water";
        for (const char* suffix : {"still", "flow"}) {
            const std::string path = "minecraft/textures/block/" + base + "_" +
                                     suffix + ".png";
            if (!textures_->getTexture(path)) textures_->loadTexture(path);
            g_fluidAnim[path] = loadFluidAnim(textures_.get(), assetRoot_, path);
        }
    }
    initialized_ = true;
}

void BlockRenderer::markChunkDirty(int chunkX, int chunkZ) {
    dirtyChunks_.insert({chunkX, chunkZ});
    priorityChunkMeshes_.insert({chunkX, chunkZ});
}

void BlockRenderer::refreshAllChunks() {
    for (auto& [key, mesh] : chunkMeshes_) {
        if (mesh.vertexBuffer != 0) glDeleteBuffers(1, &mesh.vertexBuffer);
    }
    chunkMeshes_.clear();
    requestedChunkMeshes_.clear();
    dirtyChunks_.clear();
    priorityChunkMeshes_.clear();
    // In-flight builds keep running; their results are dropped on upload
    // because requestedChunkMeshes_ no longer contains their keys.
}

void BlockRenderer::setBreakingOverlay(int x, int y, int z, int stage) {
    breakingX_ = x;
    breakingY_ = y;
    breakingZ_ = z;
    breakingStage_ = std::clamp(stage, -1, 9);
}

BlockRenderer::ChunkMeshData BlockRenderer::buildChunkMesh(
    int chunkX, int chunkZ, std::vector<std::uint16_t> blocks,
    std::vector<std::uint8_t> biomes, std::array<std::uint32_t, 256> foliageColors,
    std::array<std::uint32_t, 256> grassColors) {
    ChunkMeshData mesh;
    mesh.chunkX = chunkX;
    mesh.chunkZ = chunkZ;
    std::map<std::uint16_t, std::vector<float>> materialVertices;
    auto pos = [chunkX, chunkZ](int x, float y, int z) -> Vec3 {
        return {static_cast<float>(chunkX * 16 + x), static_cast<float>(y),
            static_cast<float>(chunkZ * 16 + z)};
    };

    auto blockAt = [&blocks](int x, int y, int z) -> std::uint16_t {
        if (x < 0 || x >= 18 || y < 0 || y >= 256 || z < 0 || z >= 18) return 0;
        return blocks[(static_cast<std::size_t>(y) * 18 + z) * 18 + x];
    };
    // ---- Fluid state decoding (Java FluidState.getLevel/getHeight) ----
    // Fluid level variants are block-state ids whose props live in
    // Blocks::stateKeyOf ("falling=false;level=7"). The base id is the
    // still source. kind: 1=water, 2=lava (matchesType groups still and
    // flowing variants of the same fluid together, like Java).
    struct FluidRenderInfo {
        int kind = 0;
        int level = 8;   // Java getLevel(): still 8, flowing 1..8, falling 9
        bool falling = false;
    };
    std::unordered_map<std::uint16_t, FluidRenderInfo> fluidInfoCache;
    auto fluidInfoFor = [&](std::uint16_t id) -> const FluidRenderInfo& {
        if (const auto it = fluidInfoCache.find(id); it != fluidInfoCache.end())
            return it->second;
        FluidRenderInfo info;
        const block::BlockDefinition& def = block::Blocks::fromRawId(id);
        if (def.fluid) {
            const std::string& n = def.name;
            info.kind = n.find("lava") != std::string::npos ? 2
                      : n.find("water") != std::string::npos ? 1 : 0;
            if (info.kind != 0) {
                const std::string key = block::Blocks::stateKeyOf(
                    static_cast<block::BlockId>(id));
                if (key.find("falling=true") != std::string::npos)
                    info.falling = true;
                if (const auto p = key.find("level=");
                    p != std::string::npos)
                    info.level = std::atoi(key.c_str() + p + 6);
                if (info.falling) info.level = 9;
            }
        } else {
            // Java Waterloggable.getFluidState: blocks containing water
            // (sea_pickle waterlogged=true, and the always-submerged
            // seagrass/kelp family — fluidCanEnter excludes them) report a
            // water fluid state, so adjacent fluid faces are culled like
            // same-fluid neighbours instead of leaving a visible wall.
            const std::string& n = def.name;
            const std::string key = block::Blocks::stateKeyOf(
                static_cast<block::BlockId>(id));
            if (key.find("waterlogged=true") != std::string::npos ||
                n.find("seagrass") != std::string::npos ||
                (n.find("kelp") != std::string::npos &&
                 n.find("dried_kelp") == std::string::npos)) {
                info.kind = 1;
                info.level = 8;
            }
        }
        return fluidInfoCache.emplace(id, info).first->second;
    };
    // Per-chunk lookup caches: the face loop calls these for every block and
    // every face-neighbour (tens of thousands of times per mesh), and each
    // uncached call takes a mutex'd global registry/model lookup. Local
    // unordered_maps turn those into plain hash hits — the single biggest
    // mesh-build speedup, which also shortens block-edit rebuild latency.
    std::unordered_map<std::uint16_t, const block::BlockDefinition*> defCache;
    auto defFor = [&](std::uint16_t id) -> const block::BlockDefinition& {
        if (const auto it = defCache.find(id); it != defCache.end()) return *it->second;
        const block::BlockDefinition& def = block::Blocks::fromRawId(id);
        defCache.emplace(id, &def);
        return def;
    };
    std::unordered_map<std::uint16_t, bool> translucentCache;
    auto translucent = [&](std::uint16_t m) {
        if (const auto it = translucentCache.find(m); it != translucentCache.end())
            return it->second;
        const bool v = isTranslucentMaterial(m);
        translucentCache.emplace(m, v);
        return v;
    };
    std::unordered_map<std::uint16_t, const render::BlockModelTextures*> modelCache;
    auto modelFor = [&](std::uint16_t b) -> const render::BlockModelTextures* {
        if (const auto it = modelCache.find(b); it != modelCache.end()) return it->second;
        const render::BlockModelTextures* e = modelEntryFor(b);
        modelCache.emplace(b, e);
        return e;
    };
    auto solidAt = [&](int x, int y, int z) {
        const auto& d = defFor(blockAt(x, y, z));
        return d.solid && d.name != "minecraft:cave_air" &&
            d.name != "minecraft:void_air";
    };
    // A neighbor only occludes a face when it is an opaque full cube (like
    // Java's isOpaque). Thin/partial blocks (torches, plants, snow layers,
    // fences, stairs, ...) must not cull the faces behind them, otherwise you
    // can see straight through terrain. Result depends only on the neighbor
    // id, so memoize it — terrain chunks repeat the same handful of ids.
    std::unordered_map<std::uint16_t, bool> occludeCache;
    auto occludes = [&](std::uint16_t n) -> bool {
        if (const auto it = occludeCache.find(n); it != occludeCache.end())
            return it->second;
        bool result = false;
        const auto& ndef = defFor(n);
        // cave_air/void_air are registered solid=1 but have no geometry —
        // without this they'd occlude every face touching them, which is
        // exactly what stronghold interiors (cave_air fills) exposed.
        const bool airFamily = ndef.name == "minecraft:cave_air" ||
            ndef.name == "minecraft:void_air";
        if (n != 0 && !airFamily && !translucent(n) && ndef.solid) {
            result = true;
            if (const render::BlockModelTextures* e = modelFor(n)) {
                if (!e->elements.empty()) {
                    for (const render::BlockModelElement& el : e->elements) {
                        if (el.x0 > 0.001f || el.y0 > 0.001f || el.z0 > 0.001f ||
                            el.x1 < 0.999f || el.y1 < 0.999f || el.z1 < 0.999f) {
                            result = false;
                            break;
                        }
                    }
                }
            }
        }
        occludeCache.emplace(n, result);
        return result;
    };
    // Fluid faces resolve their texture path + anim frame per emitted quad;
    // both are constant per material id within a chunk.
    std::unordered_map<std::uint16_t, float> fluidFrameVCache;
    for (int y = 0; y < 256; ++y) {
        for (int z = 1; z <= 16; ++z) {
            for (int x = 1; x <= 16; ++x) {
                const std::uint16_t block = blockAt(x, y, z);
                if (block == 0) continue;
                // cave_air/void_air are air too — without this they fall
                // into the non-solid decor path and render a box per cell,
                // filling structure interiors with fake geometry.
                {
                    const std::string& airName = defFor(block).name;
                    if (airName == "minecraft:cave_air" ||
                        airName == "minecraft:void_air")
                        continue;
                }
                const bool isGlassPane = block == static_cast<std::uint16_t>(block::BlockId::GLASS_PANE);
                const bool isDoor = block == static_cast<std::uint16_t>(block::BlockId::DOOR);
                const render::BlockModelTextures* resolvedEntry = modelFor(block);
                const render::BlockModelTextures* modelEntry =
                    (resolvedEntry && !resolvedEntry->elements.empty())
                        ? resolvedEntry : nullptr;
                const bool hasModelGeometry = modelEntry != nullptr;
                // Fluids (water/lava and their level variants) have element-
                // less models in Java and render as full translucent cubes.
                const bool isFluidBlock = defFor(block).fluid;
                if (!isFluidBlock && !isGlassPane && !isDoor &&
                    !hasModelGeometry &&
                    !defFor(block).solid) {
                    // Cross plants & other non-solids: the model's tintindex
                    // faces (tinted_cross etc.) ask for the biome grass tint.
                    const std::string& decorName =
                        defFor(block).name;
                    const std::uint8_t decorBiome =
                        biomes.size() == 18 * 18 ? biomes[z * 18 + x] : 1;
                    const Vec3 decorTint =
                        (resolvedEntry && resolvedEntry->hasTint)
                            ? tintColorFor(decorName, decorBiome,
                                           foliageColors, grassColors)
                            : Vec3{1.0f, 1.0f, 1.0f};
                    appendNonSolidBlock(materialVertices, block, chunkX, chunkZ,
                                        x, y, z, decorTint);
                    continue;
                }

                if (isGlassPane || isDoor) {
                    const float minX = static_cast<float>(chunkX * 16 + x - 1);
                    const float minY = static_cast<float>(y);
                    const float minZ = static_cast<float>(chunkZ * 16 + z - 1);
                    const float maxX = minX + 1.0f;
                    float maxY = minY + 1.0f;
                    const float maxZ = minZ + 1.0f;
                    const float halfThickness = isGlassPane ? 0.0625f : 0.03125f;
                    const std::uint16_t material = block;
                    auto& vertices = materialVertices[material];
                    const Vec3 tint{0.9f, 0.95f, 1.0f};
                    if (isGlassPane) {
                        const float centerX = (minX + maxX) * 0.5f;
                        const float centerZ = (minZ + maxZ) * 0.5f;
                        appendQuad(vertices, {{{minX, minY, centerZ - halfThickness},
                                               {maxX, minY, centerZ - halfThickness},
                                               {maxX, maxY, centerZ - halfThickness},
                                               {minX, maxY, centerZ - halfThickness}}}, tint);
                        appendQuad(vertices, {{{maxX, minY, centerZ + halfThickness},
                                               {minX, minY, centerZ + halfThickness},
                                               {minX, maxY, centerZ + halfThickness},
                                               {maxX, maxY, centerZ + halfThickness}}}, tint);
                        appendQuad(vertices, {{{centerX - halfThickness, minY, maxZ},
                                               {centerX - halfThickness, minY, minZ},
                                               {centerX - halfThickness, maxY, minZ},
                                               {centerX - halfThickness, maxY, maxZ}}}, tint);
                        appendQuad(vertices, {{{centerX + halfThickness, minY, minZ},
                                               {centerX + halfThickness, minY, maxZ},
                                               {centerX + halfThickness, maxY, maxZ},
                                               {centerX + halfThickness, maxY, minZ}}}, tint);
                    } else {
                        if (blockAt(x, y - 1, z) == block) continue;
                        if (blockAt(x, y + 1, z) == block) maxY += 1.0f;
                        const float centerZ = (minZ + maxZ) * 0.5f;
                        appendQuad(vertices, {{{minX, minY, centerZ - halfThickness},
                                               {maxX, minY, centerZ - halfThickness},
                                               {maxX, maxY, centerZ - halfThickness},
                                               {minX, maxY, centerZ - halfThickness}}}, {1.0f, 1.0f, 1.0f});
                        appendQuad(vertices, {{{maxX, minY, centerZ + halfThickness},
                                               {minX, minY, centerZ + halfThickness},
                                               {minX, maxY, centerZ + halfThickness},
                                               {maxX, maxY, centerZ + halfThickness}}}, {1.0f, 1.0f, 1.0f});
                    }
                    continue;
                }
                const bool currentIsTranslucent = translucent(block);
                const std::array<std::uint16_t, 6> neighbors = {
                    blockAt(x, y + 1, z), blockAt(x, y - 1, z),
                    blockAt(x - 1, y, z), blockAt(x + 1, y, z),
                    blockAt(x, y, z - 1), blockAt(x, y, z + 1)
                };
                const std::array<std::array<Vec3, 4>, 6> faces = {{
                    {{pos(x-1,y+1,z-1), pos(x-1,y+1,z), pos(x,y+1,z), pos(x,y+1,z-1)}},
                    {{pos(x-1,y,z), pos(x-1,y,z-1), pos(x,y,z-1), pos(x,y,z)}},
                    {{pos(x-1,y,z-1), pos(x-1,y,z), pos(x-1,y+1,z), pos(x-1,y+1,z-1)}},
                    {{pos(x,y,z), pos(x,y,z-1), pos(x,y+1,z-1), pos(x,y+1,z)}},
                    {{pos(x,y,z-1), pos(x-1,y,z-1), pos(x-1,y+1,z-1), pos(x,y+1,z-1)}},
                    {{pos(x-1,y,z), pos(x,y,z), pos(x,y+1,z), pos(x-1,y+1,z)}}
                }};
                const std::array<Vec3, 6> shade = {{{1.0f,1.0f,1.0f}, {0.55f,0.55f,0.55f},
                                                     {0.78f,0.78f,0.78f}, {0.72f,0.72f,0.72f},
                                                     {0.86f,0.86f,0.86f}, {0.82f,0.82f,0.82f}}};
                const std::string& blockName = defFor(block).name;
                const bool isSpruceLeaves = blockName == "minecraft:spruce_leaves";
                const bool isBirchLeaves = blockName == "minecraft:birch_leaves";
                const bool isBiomeTintedLeaves = blockName == "minecraft:oak_leaves" ||
                    blockName == "minecraft:jungle_leaves" || blockName == "minecraft:acacia_leaves" ||
                    blockName == "minecraft:dark_oak_leaves";
                const std::uint8_t biomeId = biomes.size() == 18 * 18 ? biomes[z * 18 + x] : 1;
                const Vec3 foliageTint = isSpruceLeaves ? colorComponents(0x619961) :
                    isBirchLeaves ? colorComponents(8431445) :
                    colorComponents(foliageColors[biomeId]);
                // Java tints the grayscale water texture with the biome's
                // water color (Biome.getWaterColor); all water level
                // variants share the "minecraft:water" name.
                const bool isWaterBlock = blockName == "minecraft:water" ||
                                          blockName == "minecraft:flowing_water";
                const Vec3 waterTint = isWaterBlock
                    ? colorComponents(::world::gen::BiomeRegistry::waterColorFor(biomeId))
                    : Vec3{1.0f, 1.0f, 1.0f};
                if (modelEntry) {
                    // Render the block's model elements (slabs, stairs, fences,
                    // panes, ...) instead of a plain cube, like Java's baked model.
                    const float bx = static_cast<float>(chunkX * 16 + x - 1);
                    const float by = static_cast<float>(y);
                    const float bz = static_cast<float>(chunkZ * 16 + z - 1);
                    std::vector<EmittedPlane> emitted;
                    for (const render::BlockModelElement& element : modelEntry->elements) {
                        const float bounds[3][2] = {
                            {bx + element.x0, bx + element.x1},
                            {by + element.y0, by + element.y1},
                            {bz + element.z0, bz + element.z1}};
                        if (element.rotAxis >= 0) {
                            // Flat quad with an arbitrary axis rotation
                            // (fire's tilted flame sheets): emit its single
                            // face as a rotated quad rather than box faces.
                            const float lo[3] = {element.x0, element.y0, element.z0};
                            const float hi[3] = {element.x1, element.y1, element.z1};
                            int degen = -1;
                            for (int a = 0; a < 3; ++a) {
                                if (std::fabs(lo[a] - hi[a]) < 1e-5f) { degen = a; break; }
                            }
                            // Flat quads emit their single face; thin or
                            // solid rotated elements (wall torches, x/z-
                            // rotated variants) emit every present face.
                            int rdirs[6];
                            int nrdirs = 0;
                            if (degen >= 0) {
                                static const int kAxisDirs[3][2] = {{2, 3}, {0, 1}, {4, 5}};
                                for (const int d : kAxisDirs[degen]) {
                                    if (element.faces[d]) { rdirs[nrdirs++] = d; break; }
                                }
                            } else {
                                for (int d = 0; d < 6; ++d)
                                    if (element.faces[d]) rdirs[nrdirs++] = d;
                            }
                            if (nrdirs == 0) continue;
                            for (int ri = 0; ri < nrdirs; ++ri) {
                            const int rdir = rdirs[ri];
                            const auto& rface = element.faces[rdir];
                            // Java culls a quad only against the neighbour
                            // in its cullface direction; faces without one
                            // (portal, fire) always render.
                            if ((rface->cullDir == rdir && occludes(neighbors[rdir])) ||
                                (currentIsTranslucent && neighbors[rdir] == block)) continue;
                            auto rcorners = elementFaceCorners(
                                bounds[0][0], bounds[1][0], bounds[2][0],
                                bounds[0][1], bounds[1][1], bounds[2][1], rdir);
                            const FaceUvAxes& raxes = kFaceUvAxes[rdir];
                            std::array<std::array<float, 2>, 4> ruvs;
                            for (int c = 0; c < 4; ++c) {
                                const float pv[3] = {rcorners[c][0], rcorners[c][1], rcorners[c][2]};
                                const float tU = axisParam(pv[raxes.uAxis],
                                                           bounds[raxes.uAxis][0],
                                                           bounds[raxes.uAxis][1], raxes.uSign);
                                const float tV = axisParam(pv[raxes.vAxis],
                                                           bounds[raxes.vAxis][0],
                                                           bounds[raxes.vAxis][1], raxes.vSign);
                                ruvs[c] = {rface->u0 + tU * (rface->u1 - rface->u0),
                                           rface->v0 + tV * (rface->v1 - rface->v0)};
                            }
                            scaleUvsForTextureAnim(ruvs, rface->texture);
                            const Vec3 rotOrigin{bx + element.rotOrigin[0],
                                                 by + element.rotOrigin[1],
                                                 bz + element.rotOrigin[2]};
                            const float rad = element.rotAngleDeg * 0.0174532925f;
                            const float cs = std::cos(rad), sn = std::sin(rad);
                            auto rotatePoint = [&](float px, float py, float pz,
                                                    float& ox, float& oy, float& oz) {
                                const float vx = px - rotOrigin[0];
                                const float vy = py - rotOrigin[1];
                                const float vz = pz - rotOrigin[2];
                                if (element.rotAxis == 0) {
                                    oy = vy * cs - vz * sn;
                                    oz = vy * sn + vz * cs;
                                    ox = vx;
                                } else if (element.rotAxis == 1) {
                                    ox = vz * sn + vx * cs;
                                    oy = vy;
                                    oz = vz * cs - vx * sn;
                                } else {
                                    ox = vx * cs - vy * sn;
                                    oy = vx * sn + vy * cs;
                                    oz = vz;
                                }
                                ox += rotOrigin[0]; oy += rotOrigin[1]; oz += rotOrigin[2];
                            };
                            for (auto& c : rcorners) {
                                float ox, oy, oz;
                                rotatePoint(c[0], c[1], c[2], ox, oy, oz);
                                c = {ox, oy, oz};
                            }
                            // fire_floor0/fire_floor1 share identical geometry
                            // (two flame frames); without the canonical-texture
                            // nudge they z-fight into a shimmering cut-out.
                            const bool rCanonicalTex =
                                !rface->texture.empty() &&
                                rface->texture == modelEntry->faces[rdir];
                            if (!rCanonicalTex) {
                                static const float kFaceNormal[6][3] = {
                                    {0,1,0}, {0,-1,0}, {-1,0,0},
                                    {1,0,0}, {0,0,-1}, {0,0,1}};
                                float nx, ny, nz;
                                rotatePoint(rotOrigin[0] + kFaceNormal[rdir][0],
                                            rotOrigin[1] + kFaceNormal[rdir][1],
                                            rotOrigin[2] + kFaceNormal[rdir][2],
                                            nx, ny, nz);
                                const float nd[3] = {nx - rotOrigin[0],
                                                     ny - rotOrigin[1],
                                                     nz - rotOrigin[2]};
                                for (auto& c : rcorners) {
                                    c[0] += nd[0] * 0.001f;
                                    c[1] += nd[1] * 0.001f;
                                    c[2] += nd[2] * 0.001f;
                                }
                            }
                            Vec3 rtint = element.unshaded
                                ? Vec3{1.0f, 1.0f, 1.0f} : shade[rdir];
                            if (rface->tintIndex >= 0) {
                                const Vec3 dyn = tintColorFor(
                                    blockName, biomeId, foliageColors, grassColors);
                                rtint = {rtint[0] * dyn[0], rtint[1] * dyn[1],
                                         rtint[2] * dyn[2]};
                            }
                            appendElementQuad(materialVertices[
                                materialForElementFace(block, rdir, rface->texture, modelEntry)],
                                rcorners, ruvs, rtint);
                            }
                            continue;
                        }
                        for (int dir = 0; dir < 6; ++dir) {
                            const auto& face = element.faces[dir];
                            if (!face) continue;
                            // Java culls a quad only against the neighbour
                            // in its cullface direction; faces without one
                            // (portal, plants, ...) always render.
                            if ((face->cullDir == dir && occludes(neighbors[dir])) ||
                                (currentIsTranslucent && neighbors[dir] == block)) continue;
                            // Skip faces coplanar with an opposite face already
                            // emitted for this block (hidden interior walls).
                            const int planeAxis = dir < 2 ? 1 : (dir < 4 ? 0 : 2);
                            const float planeCoord = bounds[planeAxis][(dir & 1) == 0 ? 1 : 0];
                            const int quantized = static_cast<int>(std::lround(planeCoord * 16.0f));
                            bool duplicate = false;
                            for (const EmittedPlane& plane : emitted) {
                                if (plane.axis == planeAxis && plane.coord == quantized &&
                                    plane.dir == (dir ^ 1)) {
                                    duplicate = true;
                                    break;
                                }
                            }
                            if (duplicate) continue;
                            emitted.push_back({planeAxis, quantized, dir});

                            Vec3 tint = element.unshaded
                                ? Vec3{1.0f, 1.0f, 1.0f} : shade[dir];
                            if (block == 4 && dir == 0) tint = {0.60f, 0.82f, 0.48f};
                            if (isWaterBlock) tint = {tint[0] * waterTint[0],
                            tint[1] * waterTint[1], tint[2] * waterTint[2]};
                            // JSON "tintindex" marks faces needing the dynamic
                            // biome color (Java BlockColors provider lookup).
                            if (face->tintIndex >= 0) {
                                const Vec3 dyn = tintColorFor(
                                    blockName, biomeId, foliageColors, grassColors);
                                tint = {tint[0] * dyn[0], tint[1] * dyn[1],
                                        tint[2] * dyn[2]};
                            }
                            auto corners = elementFaceCorners(
                                bounds[0][0], bounds[1][0], bounds[2][0],
                                bounds[0][1], bounds[1][1], bounds[2][1], dir);
                            // Faces using a non-canonical texture (e.g. the
                            // grass side_overlay element) are coplanar with
                            // the base face; nudge them outward so they win
                            // the depth tie regardless of batch order.
                            const bool canonicalTex =
                                dir < 6 && !face->texture.empty() &&
                                face->texture == modelEntry->faces[dir];
                            if (!canonicalTex) {
                                static const float kFaceNormal[6][3] = {
                                    {0,1,0}, {0,-1,0}, {-1,0,0},
                                    {1,0,0}, {0,0,-1}, {0,0,1}};
                                for (auto& c : corners) {
                                    c[0] += kFaceNormal[dir][0] * 0.001f;
                                    c[1] += kFaceNormal[dir][1] * 0.001f;
                                    c[2] += kFaceNormal[dir][2] * 0.001f;
                                }
                            }
                            const FaceUvAxes& axes = kFaceUvAxes[dir];
                            // Java's FaceBakery maps the face's uv rect across
                            // the element's own bounds on the two varying axes,
                            // so thin elements (torch sticks, panes) still show
                            // the full texture region instead of a strip.
                            std::array<std::array<float, 2>, 4> uvs;
                            for (int c = 0; c < 4; ++c) {
                                const float pv[3] = {corners[c][0], corners[c][1], corners[c][2]};
                                const float tU = axisParam(pv[axes.uAxis],
                                                           bounds[axes.uAxis][0],
                                                           bounds[axes.uAxis][1], axes.uSign);
                                const float tV = axisParam(pv[axes.vAxis],
                                                           bounds[axes.vAxis][0],
                                                           bounds[axes.vAxis][1], axes.vSign);
                                uvs[c] = {face->u0 + tU * (face->u1 - face->u0),
                                          face->v0 + tV * (face->v1 - face->v0)};
                            }
                            scaleUvsForTextureAnim(uvs, face->texture);
                            appendElementQuad(materialVertices[
                                materialForElementFace(block, dir, face->texture, modelEntry)],
                                corners, uvs, tint);
                        }
                    }
                } else if (isFluidBlock && fluidInfoFor(block).kind != 0) {
                    // Java FluidRenderer.tesselate: the top surface height is
                    // averaged over the four columns touching each corner
                    // (getNorthWestCornerFluidHeight), side faces run from the
                    // cell bottom up to those corner heights, and faces are
                    // culled against same-fluid neighbours and opaque blocks.
                    const int fluidKind = fluidInfoFor(block).kind;
                    auto sameFluidAt = [&](int x2, int y2, int z2) {
                        return fluidInfoFor(blockAt(x2, y2, z2)).kind == fluidKind;
                    };
                    auto cornerHeight = [&](int cx, int cz) -> float {
                        float f = 0.0f;
                        int i = 0;
                        for (int j = 0; j < 4; ++j) {
                            const int sx = cx - (j & 1);
                            const int sz = cz - ((j >> 1) & 1);
                            if (sameFluidAt(sx, y + 1, sz)) return 1.0f;
                            const FluidRenderInfo& fi = fluidInfoFor(blockAt(sx, y, sz));
                            if (fi.kind == fluidKind) {
                                const float h = fi.falling ? 1.0f : fi.level / 9.0f;
                                if (h >= 0.8f) { f += h * 10.0f; i += 10; }
                                else { f += h; ++i; }
                            } else if (!solidAt(sx, y, sz)) {
                                ++i;
                            }
                        }
                        return i != 0 ? f / static_cast<float>(i) : 0.0f;
                    };
                    // Corner heights: h00=(minX,minZ) h01=(minX,maxZ)
                    //                  h11=(maxX,maxZ) h10=(maxX,minZ)
                    const float h00 = cornerHeight(x, z);
                    const float h01 = cornerHeight(x, z + 1);
                    const float h11 = cornerHeight(x + 1, z + 1);
                    const float h10 = cornerHeight(x + 1, z);
                    const float top = static_cast<float>(y);
                    const float eps = 0.001f;
                    auto fluidTint = [&](int dir) {
                        // Java FluidRenderer brightness: top 1.0, bottom 0.5,
                        // east/west sides 0.6, north/south sides 0.8
                        // (face order: 0 up, 1 down, 2 west, 3 east, 4 north, 5 south).
                        static const float kFluidShade[6] =
                            {1.0f, 0.5f, 0.6f, 0.6f, 0.8f, 0.8f};
                        const float s = kFluidShade[dir];
                        Vec3 tint{s, s, s};
                        if (isWaterBlock) tint = {tint[0] * waterTint[0],
                            tint[1] * waterTint[1], tint[2] * waterTint[2]};
                        return tint;
                    };
                    auto emitFluid = [&](int dir, const std::array<Vec3, 4>& c) {
                        const std::uint16_t material = fluidMaterialFor(block, dir);
                        float frameV;
                        if (const auto cached = fluidFrameVCache.find(material);
                            cached != fluidFrameVCache.end()) {
                            frameV = cached->second;
                        } else {
                            frameV = 1.0f;
                            if (const auto it = g_fluidAnim.find(textureForMaterial(material));
                                it != g_fluidAnim.end())
                                frameV = it->second.frameV;
                            fluidFrameVCache.emplace(material, frameV);
                        }
                        const std::array<std::array<float, 2>, 4> uvs = {{
                            {0.0f, 0.0f}, {1.0f, 0.0f},
                            {1.0f, frameV}, {0.0f, frameV}}};
                        appendElementQuad(materialVertices[material], c, uvs,
                                          fluidTint(dir));
                    };
                    // Top face — only when no same fluid sits above and the
                    // block above does not occlude it (Java method_3344).
                    if (!sameFluidAt(x, y + 1, z) && !occludes(neighbors[0])) {
                        emitFluid(0, {pos(x-1, top+h00-eps, z-1),
                                      pos(x-1, top+h01-eps, z),
                                      pos(x,   top+h11-eps, z),
                                      pos(x,   top+h10-eps, z-1)});
                    }
                    // Bottom face — visible from below when the cell under is
                    // not the same fluid and does not occlude the underside.
                    if (!sameFluidAt(x, y - 1, z) && !occludes(neighbors[1])) {
                        emitFluid(1, faces[1]);
                    }
                    // Side faces — skip same-fluid neighbours and opaque
                    // blocks; the top edge follows the two corner heights.
                    if (!sameFluidAt(x - 1, y, z) && !occludes(neighbors[2])) {
                        emitFluid(2, {pos(x-1, top, z-1), pos(x-1, top, z),
                                      pos(x-1, top+h01, z),
                                      pos(x-1, top+h00, z-1)});
                    }
                    if (!sameFluidAt(x + 1, y, z) && !occludes(neighbors[3])) {
                        emitFluid(3, {pos(x, top, z), pos(x, top, z-1),
                                      pos(x, top+h10, z-1),
                                      pos(x, top+h11, z)});
                    }
                    if (!sameFluidAt(x, y, z - 1) && !occludes(neighbors[4])) {
                        emitFluid(4, {pos(x, top, z-1), pos(x-1, top, z-1),
                                      pos(x-1, top+h00, z-1),
                                      pos(x, top+h10, z-1)});
                    }
                    if (!sameFluidAt(x, y, z + 1) && !occludes(neighbors[5])) {
                        emitFluid(5, {pos(x-1, top, z), pos(x, top, z),
                                      pos(x, top+h11, z),
                                      pos(x-1, top+h01, z)});
                    }
                } else {
                    for (int face = 0; face < 6; ++face) {
                        if (occludes(neighbors[face]) ||
                            (currentIsTranslucent && neighbors[face] == block)) continue;
                        Vec3 tint = shade[face];
                        if (block == 4 && face == 0) tint = {0.60f, 0.82f, 0.48f};
                        if (isWaterBlock) tint = {tint[0] * waterTint[0],
                            tint[1] * waterTint[1], tint[2] * waterTint[2]};
                        if (isSpruceLeaves || isBirchLeaves || isBiomeTintedLeaves) {
                            tint = {tint[0] * foliageTint[0], tint[1] * foliageTint[1],
                                    tint[2] * foliageTint[2]};
                        } else if (resolvedEntry && resolvedEntry->hasTint) {
                            const Vec3 dyn = tintColorFor(
                                blockName, biomeId, foliageColors, grassColors);
                            tint = {tint[0] * dyn[0], tint[1] * dyn[1],
                                    tint[2] * dyn[2]};
                        }
                        appendQuad(materialVertices[materialFor(block, face)], faces[face], tint);
                    }
                }
            }
        }
    }

    std::size_t totalFloats = 0;
    for (const auto& entry : materialVertices) totalFloats += entry.second.size();
    mesh.vertices.reserve(totalFloats);
    int firstVertex = 0;
    for (const auto& [material, vertices] : materialVertices) {
        mesh.batches.push_back({material, firstVertex, static_cast<int>(vertices.size() / 8)});
        firstVertex += mesh.batches.back().vertexCount;
        mesh.vertices.insert(mesh.vertices.end(), vertices.begin(), vertices.end());
    }
    return mesh;
}

bool BlockRenderer::isChunkLoaded(const network::WorldSnapshot& world, int chunkX, int chunkZ) const {
    if (world.loadedChunks.empty()) return false;
    const int localChunkX = chunkX - world.originX / 16;
    const int localChunkZ = chunkZ - world.originZ / 16;
    const int columns = world.width / 16;
    const int rows = world.depth / 16;
    if (localChunkX < 0 || localChunkX >= columns || localChunkZ < 0 || localChunkZ >= rows) return false;
    return world.loadedChunks[static_cast<std::size_t>(localChunkZ) * columns + localChunkX] != 0;
}

void BlockRenderer::uploadCompletedChunkMesh(
        const std::shared_ptr<const network::WorldSnapshot>& worldSnapshot) {
    for (auto it = pendingChunkMeshes_.begin(); it != pendingChunkMeshes_.end();) {
        if (it->wait_for(std::chrono::seconds(0)) != std::future_status::ready) {
            ++it;
            continue;
        }
        ChunkMeshData mesh = it->get();
        it = pendingChunkMeshes_.erase(it);
        const std::pair<int, int> key{mesh.chunkX, mesh.chunkZ};
        if (requestedChunkMeshes_.count(key) == 0) continue;
        // Built against a snapshot that has since been replaced (view
        // recenter): its block reads used the old origin, so the mesh is
        // wrong. Drop it and un-request so it rebuilds against the current
        // snapshot instead of leaving an invisible chunk behind.
        if (!mesh.snapshot || mesh.snapshot != worldSnapshot) {
            if (chunkMeshTraceEnabled()) {
                ::util::Logger::debug("ChunkNet",
                    "MESH dropped stale-snapshot build " +
                    std::to_string(key.first) + "," + std::to_string(key.second));
            }
            requestedChunkMeshes_.erase(key);
            continue;
        }
        ChunkGpuMesh gpuMesh;
        if (!mesh.vertices.empty()) {
            glGenBuffers(1, &gpuMesh.vertexBuffer);
            glBindBuffer(GL_ARRAY_BUFFER, gpuMesh.vertexBuffer);
            glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(mesh.vertices.size() * sizeof(float)),
                         mesh.vertices.data(), GL_STATIC_DRAW);
        }
        gpuMesh.batches = std::move(mesh.batches);
        auto existing = chunkMeshes_.find(key);
        if (existing != chunkMeshes_.end() && existing->second.vertexBuffer != 0) {
            glDeleteBuffers(1, &existing->second.vertexBuffer);
        }
        chunkMeshes_[key] = std::move(gpuMesh);
        if (chunkMeshTraceEnabled()) {
            ::util::Logger::debug("ChunkNet",
                "MESH gpu-upload " + std::to_string(key.first) + "," +
                std::to_string(key.second));
        }
    }
}

void BlockRenderer::requestNextChunkMesh(
        std::shared_ptr<const network::WorldSnapshot> worldSnapshot) {
    if (!worldSnapshot) return;
    const network::WorldSnapshot& world = *worldSnapshot;
    const int columns = world.width / 16;
    const int rows = world.depth / 16;
    const int centerX = static_cast<int>(std::floor(world.width * 0.5 / 16.0));
    const int centerZ = static_cast<int>(std::floor(world.depth * 0.5 / 16.0));
    auto chunkDistance = [&](int chunkX, int chunkZ) {
        const int localX = chunkX - world.originX / 16;
        const int localZ = chunkZ - world.originZ / 16;
        const int offsetX = localX - centerX;
        const int offsetZ = localZ - centerZ;
        return static_cast<std::int64_t>(offsetX) * offsetX +
               static_cast<std::int64_t>(offsetZ) * offsetZ;
    };

    // Fill the in-flight pool: several chunk meshes build concurrently on
    // worker threads instead of one-at-a-time, which was the main reason
    // freshly streamed terrain took seconds to appear.
    while (pendingChunkMeshes_.size() < kMaxPendingChunkMeshes) {
    int selectedX = 0;
    int selectedZ = 0;
    std::int64_t selectedDistance = std::numeric_limits<std::int64_t>::max();
    // Block edits jump the queue: rebuild dirtied chunks (nearest first)
    // before any initial world-load meshes.
    for (auto it = priorityChunkMeshes_.begin(); it != priorityChunkMeshes_.end();) {
        const std::pair<int, int> key = *it;
        if (!isChunkLoaded(world, key.first, key.second) ||
            requestedChunkMeshes_.count(key) != 0) {
            it = priorityChunkMeshes_.erase(it);
            continue;
        }
        const std::int64_t distance = chunkDistance(key.first, key.second);
        if (distance < selectedDistance) {
            selectedDistance = distance;
            selectedX = key.first;
            selectedZ = key.second;
        }
        ++it;
    }
    if (selectedDistance != std::numeric_limits<std::int64_t>::max()) {
        priorityChunkMeshes_.erase({selectedX, selectedZ});
    } else {
    // Java only meshes a chunk once its edge neighbours have arrived —
    // meshing earlier wastes a full rebuild every time an adjacent chunk
    // lands, which dominated chunk-load time during streaming. Neighbours
    // outside the snapshot can never load, so they count as ready; chunks
    // whose neighbours never arrive (view-edge holes) fall back below.
    auto neighborsReady = [&](int chunkX, int chunkZ) {
        const int localX = chunkX - world.originX / 16;
        const int localZ = chunkZ - world.originZ / 16;
        static const int offsets[4][2] = {{-1, 0}, {1, 0}, {0, -1}, {0, 1}};
        for (const auto& o : offsets) {
            const int nx = localX + o[0];
            const int nz = localZ + o[1];
            if (nx < 0 || nx >= columns || nz < 0 || nz >= rows) continue;
            if (!world.loadedChunks[static_cast<std::size_t>(nz) * columns + nx])
                return false;
        }
        return true;
    };
    std::int64_t fallbackDistance = std::numeric_limits<std::int64_t>::max();
    int fallbackX = 0;
    int fallbackZ = 0;
    for (int localZ = 0; localZ < rows; ++localZ) {
        for (int localX = 0; localX < columns; ++localX) {
            const int chunkX = world.originX / 16 + localX;
            const int chunkZ = world.originZ / 16 + localZ;
            const std::pair<int, int> key{chunkX, chunkZ};
            if (!isChunkLoaded(world, chunkX, chunkZ) || requestedChunkMeshes_.count(key) != 0) continue;
            const int offsetX = localX - centerX;
            const int offsetZ = localZ - centerZ;
            const std::int64_t distance = static_cast<std::int64_t>(offsetX) * offsetX +
                                          static_cast<std::int64_t>(offsetZ) * offsetZ;
            if (neighborsReady(chunkX, chunkZ)) {
                if (distance < selectedDistance) {
                    selectedDistance = distance;
                    selectedX = chunkX;
                    selectedZ = chunkZ;
                }
            } else if (distance < fallbackDistance) {
                fallbackDistance = distance;
                fallbackX = chunkX;
                fallbackZ = chunkZ;
            }
        }
    }
    if (selectedDistance == std::numeric_limits<std::int64_t>::max() &&
        fallbackDistance != std::numeric_limits<std::int64_t>::max()) {
        selectedDistance = fallbackDistance;
        selectedX = fallbackX;
        selectedZ = fallbackZ;
    }
    }
    if (selectedDistance == std::numeric_limits<std::int64_t>::max()) break;

    requestedChunkMeshes_.insert({selectedX, selectedZ});
    if (chunkMeshTraceEnabled()) {
        ::util::Logger::debug("ChunkNet",
            "MESH build-request " + std::to_string(selectedX) + "," +
            std::to_string(selectedZ));
    }
    // The 18x18x256 block/biome extraction (~83k lookups) runs inside the
    // async task so the render thread only submits work, never scans.
    pendingChunkMeshes_.push_back(std::async(std::launch::async,
        [worldSnapshot, selectedX, selectedZ,
         foliageColors = foliageColors_, grassColors = grassColors_]() {
            const network::WorldSnapshot& world = *worldSnapshot;
            std::vector<std::uint16_t> blocks(18 * 18 * 256);
            std::vector<std::uint8_t> biomes(18 * 18, 1);
            const int localX = selectedX * 16 - world.originX;
            const int localZ = selectedZ * 16 - world.originZ;
            // The main thread mutates snapshot->blocks for block/chunk updates
            // while this runs; snapshot the 18x18x256 volume under the lock so
            // the mesh is built from one consistent state.
            {
                std::lock_guard<std::mutex> lock(*world.blocksMutex);
                for (int y = 0; y < 256; ++y) {
                    for (int z = 0; z < 18; ++z) {
                        const std::size_t destination = (static_cast<std::size_t>(y) * 18 + z) * 18;
                        for (int x = 0; x < 18; ++x) {
                            blocks[destination + x] =
                                world.getBlock(localX + x - 1, y, localZ + z - 1);
                        }
                    }
                }
            }
            for (int z = 0; z < 18; ++z) {
                for (int x = 0; x < 18; ++x) {
                    const int sampleX = localX + x - 1;
                    const int sampleZ = localZ + z - 1;
                    if (sampleX >= 0 && sampleX < world.width &&
                        sampleZ >= 0 && sampleZ < world.depth &&
                        !world.biomes.empty()) {
                        biomes[z * 18 + x] = world.biomes[
                            static_cast<std::size_t>(sampleZ) * world.width + sampleX];
                    }
                }
            }
            auto mesh = BlockRenderer::buildChunkMesh(
                selectedX, selectedZ, std::move(blocks), std::move(biomes),
                foliageColors, grassColors);
            mesh.snapshot = worldSnapshot;
            return mesh;
        }));
    }
}

void BlockRenderer::render(std::shared_ptr<const network::WorldSnapshot> worldSnapshot, int width, int height,
                           float cameraPitch, const Camera::Matrix4& viewProjection) {
    if (!initialized_ || !worldSnapshot || !worldSnapshot->isValid() || width <= 0 || height <= 0) return;
    const network::WorldSnapshot& world = *worldSnapshot;
    for (const auto& key : dirtyChunks_) {
        requestedChunkMeshes_.erase(key);
    }
    dirtyChunks_.clear();
    uploadCompletedChunkMesh(worldSnapshot);
    requestNextChunkMesh(worldSnapshot);

    for (auto iterator = chunkMeshes_.begin(); iterator != chunkMeshes_.end();) {
        if (!isChunkLoaded(world, iterator->first.first, iterator->first.second)) {
            if (iterator->second.vertexBuffer != 0) glDeleteBuffers(1, &iterator->second.vertexBuffer);
            requestedChunkMeshes_.erase(iterator->first);
            iterator = chunkMeshes_.erase(iterator);
        } else {
            ++iterator;
        }
    }

    glViewport(0, 0, width, height);
    glDisable(GL_DEPTH_TEST);
    skyProgram_->use();
    constexpr float pi = 3.14159265358979323846f;
    skyProgram_->setUniform("cameraPitch", cameraPitch * pi / 180.0f);
    glBindVertexArray(vertexArray_);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    glBindVertexArray(0);
    ShaderProgram::stopUsing();

    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LEQUAL);
    program_->use();
    program_->setUniform("blockTexture", 0);
    program_->setUniformMatrix4("viewProjection", viewProjection.data());
    glBindVertexArray(vertexArray_);
    glActiveTexture(GL_TEXTURE0);
    constexpr GLsizei stride = static_cast<GLsizei>(8 * sizeof(float));
    std::string boundTexture;
    float lastUOffset = -1.0f, lastVOffset = -1.0f;
    static const std::chrono::steady_clock::time_point animStart =
        std::chrono::steady_clock::now();
    const auto frameNow = std::chrono::steady_clock::now();
    for (int transparentPass = 0; transparentPass < 2; ++transparentPass) {
        const bool drawTransparent = transparentPass != 0;
        if (drawTransparent) {
            glEnable(GL_BLEND);
            glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
            glDepthMask(GL_FALSE);
        } else {
            glDisable(GL_BLEND);
            glDepthMask(GL_TRUE);
        }

        for (auto& [chunkPos, gpuMesh] : chunkMeshes_) {
            if (gpuMesh.vertexBuffer == 0 || !isChunkVisible(viewProjection, chunkPos.first, chunkPos.second)) continue;
            glBindBuffer(GL_ARRAY_BUFFER, gpuMesh.vertexBuffer);
            glEnableVertexAttribArray(0);
            glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, stride, nullptr);
            glEnableVertexAttribArray(1);
            glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, stride,
                                  reinterpret_cast<const void*>(3 * sizeof(float)));
            glEnableVertexAttribArray(2);
            glVertexAttribPointer(2, 3, GL_FLOAT, GL_FALSE, stride,
                                  reinterpret_cast<const void*>(5 * sizeof(float)));
            for (const ChunkMeshData::Batch& batch : gpuMesh.batches) {
                if (batch.vertexCount == 0 || isTranslucentMaterial(batch.material) != drawTransparent) continue;
                auto texture = materialTextures_.find(batch.material);
                if (texture == materialTextures_.end()) {
                    std::string path = textureForMaterial(batch.material);
                    if (!std::filesystem::exists(assetRoot_ / path)) {
                        path = "minecraft/textures/block/stone.png";
                    }
                    if (!textures_->getTexture(path)) textures_->loadTexture(path);
                    texture = materialTextures_.emplace(batch.material, std::move(path)).first;
                }
                if (boundTexture != texture->second) {
                    textures_->bindTexture(texture->second);
                    boundTexture = texture->second;
                }
                // Fluid + animated block textures (fire, nether_portal, ...):
                // advance the frame like Java's Sprite.tickAnimation
                // (frametime in 20tps ticks).
                float uOffset = 0.0f, vOffset = 0.0f;
                const FluidAnim* anim = nullptr;
                if (const auto animIt = g_fluidAnim.find(texture->second);
                    animIt != g_fluidAnim.end()) {
                    anim = &animIt->second;
                } else {
                    anim = blockAnimForTexture(texture->second);
                }
                if (anim && anim->frameCount > 1) {
                    const double elapsedSec =
                        std::chrono::duration<double>(
                            frameNow - animStart).count();
                    const long long tick =
                        static_cast<long long>(elapsedSec * 20.0);
                    const long long step = anim->ticksPerFrame > 0
                        ? tick / anim->ticksPerFrame : tick;
                    int frameNo;
                    if (!anim->frameList.empty()) {
                        frameNo = anim->frameList[static_cast<std::size_t>(
                            step % static_cast<long long>(anim->frameList.size()))];
                    } else {
                        frameNo = static_cast<int>(
                            step % anim->frameCount);
                    }
                    const int col = frameNo % anim->framesPerRow;
                    const int row = frameNo / anim->framesPerRow;
                    uOffset = col * anim->frameU;
                    vOffset = row * anim->frameV;
                }
                if (uOffset != lastUOffset || vOffset != lastVOffset) {
                    program_->setUniform2("uvOffset", uOffset, vOffset);
                    lastUOffset = uOffset;
                    lastVOffset = vOffset;
                }
                program_->setUniform("materialOpacity",
                                     drawTransparent ? opacityForMaterial(batch.material) : 1.0f);
                glDrawArrays(GL_TRIANGLES, batch.firstVertex, batch.vertexCount);
            }
        }
    }
    glDepthMask(GL_TRUE);
    glDisable(GL_BLEND);
    glBindVertexArray(0);
    ShaderProgram::stopUsing();
    glDisable(GL_DEPTH_TEST);
    renderBreakingOverlay(viewProjection);
}

void BlockRenderer::renderBreakingOverlay(const Camera::Matrix4& viewProjection) {
    if (breakingStage_ < 0 || !textures_ || !program_) return;
    constexpr float expansion = 0.0025f;
    const float x0 = static_cast<float>(breakingX_) - expansion;
    const float y0 = static_cast<float>(breakingY_) - expansion;
    const float z0 = static_cast<float>(breakingZ_) - expansion;
    const float x1 = static_cast<float>(breakingX_ + 1) + expansion;
    const float y1 = static_cast<float>(breakingY_ + 1) + expansion;
    const float z1 = static_cast<float>(breakingZ_ + 1) + expansion;
    const Vec3 tint{1.0f, 1.0f, 1.0f};
    std::vector<float> vertices;
    vertices.reserve(36 * 8);
    appendQuad(vertices, {{{x0,y0,z1},{x1,y0,z1},{x1,y1,z1},{x0,y1,z1}}}, tint);
    appendQuad(vertices, {{{x1,y0,z0},{x0,y0,z0},{x0,y1,z0},{x1,y1,z0}}}, tint);
    appendQuad(vertices, {{{x1,y0,z1},{x1,y0,z0},{x1,y1,z0},{x1,y1,z1}}}, tint);
    appendQuad(vertices, {{{x0,y0,z0},{x0,y0,z1},{x0,y1,z1},{x0,y1,z0}}}, tint);
    appendQuad(vertices, {{{x0,y1,z1},{x1,y1,z1},{x1,y1,z0},{x0,y1,z0}}}, tint);
    appendQuad(vertices, {{{x0,y0,z0},{x1,y0,z0},{x1,y0,z1},{x0,y0,z1}}}, tint);

    const std::string texture = "minecraft/textures/block/destroy_stage_" +
                                std::to_string(breakingStage_) + ".png";
    textures_->bindTexture(texture);
    program_->use();
    program_->setUniform("blockTexture", 0);
    program_->setUniform("materialOpacity", 1.0f);
    program_->setUniform2("uvOffset", 0.0f, 0.0f);
    program_->setUniformMatrix4("viewProjection", viewProjection.data());
    glBindVertexArray(breakingVertexArray_);
    glBindBuffer(GL_ARRAY_BUFFER, breakingVertexBuffer_);
    glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(vertices.size() * sizeof(float)),
                 vertices.data(), GL_STREAM_DRAW);
    constexpr GLsizei stride = 8 * sizeof(float);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, stride, nullptr);
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, stride,
                          reinterpret_cast<const void*>(3 * sizeof(float)));
    glEnableVertexAttribArray(2);
    glVertexAttribPointer(2, 3, GL_FLOAT, GL_FALSE, stride,
                          reinterpret_cast<const void*>(5 * sizeof(float)));
    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LEQUAL);
    glDepthMask(GL_FALSE);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glDrawArrays(GL_TRIANGLES, 0, static_cast<GLsizei>(vertices.size() / 8));
    glDepthMask(GL_TRUE);
    glDisable(GL_BLEND);
    glBindVertexArray(0);
    ShaderProgram::stopUsing();
    glDisable(GL_DEPTH_TEST);
}

bool BlockRenderer::isMeshPending() const {
    for (const auto& future : pendingChunkMeshes_) {
        if (future.wait_for(std::chrono::seconds(0)) != std::future_status::ready)
            return true;
    }
    return false;
}

void BlockRenderer::shutdown() {
    for (auto& [position, mesh] : chunkMeshes_) {
        (void)position;
        if (mesh.vertexBuffer != 0) glDeleteBuffers(1, &mesh.vertexBuffer);
    }
    if (vertexArray_ != 0) glDeleteVertexArrays(1, &vertexArray_);
    if (breakingVertexBuffer_ != 0) glDeleteBuffers(1, &breakingVertexBuffer_);
    if (breakingVertexArray_ != 0) glDeleteVertexArrays(1, &breakingVertexArray_);
    vertexArray_ = 0;
    breakingVertexBuffer_ = 0;
    breakingVertexArray_ = 0;
    textures_.reset();
    program_.reset();
    skyProgram_.reset();
    chunkMeshes_.clear();
    requestedChunkMeshes_.clear();
    dirtyChunks_.clear();
    priorityChunkMeshes_.clear();
    pendingChunkMeshes_.clear();
    materialTextures_.clear();
    initialized_ = false;
}

}