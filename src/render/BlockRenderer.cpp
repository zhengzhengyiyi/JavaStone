#include "render/BlockRenderer.h"

#include "block/Blocks.h"
#include "render/BlockModelResolver.h"
#include "render/Camera.h"
#include "render/ShaderProgram.h"
#include "render/TextureManager.h"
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
#include <cmath>
#include <cstdint>
#include <limits>
#include <map>
#include <string>
#include <unordered_map>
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

std::uint16_t blockIdFromMaterial(std::uint16_t material) {
    return (material & MATERIAL_FACE_BIT) != 0
               ? static_cast<std::uint16_t>((material & ~MATERIAL_FACE_BIT) / 8u)
               : material;
}

std::uint16_t materialFor(std::uint16_t block, int face) {
    if (block < g_blockModels.size()) {
        const render::BlockModelTextures& entry = g_blockModels[block];
        if (entry.resolved) {
            if (entry.uniform) return block;
            return static_cast<std::uint16_t>(
                MATERIAL_FACE_BIT | (block * 8u + static_cast<std::uint16_t>(face)));
        }
    }
    return block;
}

std::string textureForMaterial(std::uint16_t material) {
    if ((material & MATERIAL_FACE_BIT) != 0) {
        const std::uint16_t raw = material & ~MATERIAL_FACE_BIT;
        const std::uint16_t block = static_cast<std::uint16_t>(raw / 8u);
        const int face = raw % 8u;
        if (block < g_blockModels.size() && g_blockModels[block].resolved &&
            face < 6 && !g_blockModels[block].faces[face].empty()) {
            return g_blockModels[block].faces[face];
        }
        return "minecraft/textures/block/stone.png";
    }
    if (material < g_blockModels.size() && g_blockModels[material].resolved &&
        !g_blockModels[material].primary.empty()) {
        return g_blockModels[material].primary;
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
    if (block == static_cast<std::uint16_t>(block::BlockId::WATER) ||
        block == static_cast<std::uint16_t>(block::BlockId::GLASS_PANE)) return true;
    const std::string& name = block::Blocks::get(static_cast<block::BlockId>(block)).name;
    return name.find("glass") != std::string::npos || name == "minecraft:ice";
}

float opacityForMaterial(std::uint16_t material) {
    const std::string& name =
        block::Blocks::get(static_cast<block::BlockId>(blockIdFromMaterial(material))).name;
    if (name == "minecraft:water") return 0.42f;
    if (name == "minecraft:ice") return 0.62f;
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
        "cornflower", "wither_rose"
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
                         std::uint16_t block, int chunkX, int chunkZ, int x, int y, int z) {
    const std::string fullName = block::Blocks::get(static_cast<block::BlockId>(block)).name;
    const std::string name = fullName.substr(fullName.find(':') + 1);
    auto& vertices = materialVertices[block];
    const Vec3 tint{1.0f, 1.0f, 1.0f};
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

}

BlockRenderer::BlockRenderer() = default;
BlockRenderer::~BlockRenderer() { shutdown(); }

void BlockRenderer::initialize(const std::filesystem::path& assetRoot) {
    if (initialized_) return;
    assetRoot_ = assetRoot;
    textures_ = std::make_unique<TextureManager>(assetRoot);
    program_ = std::make_unique<ShaderProgram>(BLOCK_VERTEX_SHADER, BLOCK_FRAGMENT_SHADER);
    skyProgram_ = std::make_unique<ShaderProgram>(SKY_VERTEX_SHADER, SKY_FRAGMENT_SHADER);
    foliageColors_.fill(4764952);
    const std::filesystem::path foliagePath = assetRoot_ / "minecraft/textures/colormap/foliage.png";
    png_image foliageImage{};
    foliageImage.version = PNG_IMAGE_VERSION;
    if (png_image_begin_read_from_file(&foliageImage, foliagePath.string().c_str())) {
        foliageImage.format = PNG_FORMAT_RGBA;
        std::vector<png_byte> pixels(PNG_IMAGE_SIZE(foliageImage));
        if (foliageImage.width == 256 && foliageImage.height == 256 &&
            png_image_finish_read(&foliageImage, nullptr, pixels.data(), 0, nullptr)) {
            for (const world::gen::BiomeDefinition& biome : world::gen::BiomeRegistry::all()) {
                const double temperature = std::clamp(static_cast<double>(biome.temperature), 0.0, 1.0);
                const double downfall = std::clamp(static_cast<double>(biome.rainfall), 0.0, 1.0);
                const int x = static_cast<int>((1.0 - temperature) * 255.0);
                const int y = static_cast<int>((1.0 - downfall * temperature) * 255.0);
                foliageColors_[biome.id] = colorFromImage(foliageImage, pixels, x, y);
            }
        }
        png_image_free(&foliageImage);
    }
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
        if (raw < g_blockModels.size()) {
            g_blockModels[raw] = render::BlockModelResolver::forBlock(definition.name);
        }
    }
    initialized_ = true;
}

void BlockRenderer::markChunkDirty(int chunkX, int chunkZ) {
    dirtyChunks_.insert({chunkX, chunkZ});
}

void BlockRenderer::setBreakingOverlay(int x, int y, int z, int stage) {
    breakingX_ = x;
    breakingY_ = y;
    breakingZ_ = z;
    breakingStage_ = std::clamp(stage, -1, 9);
}

BlockRenderer::ChunkMeshData BlockRenderer::buildChunkMesh(
    int chunkX, int chunkZ, std::vector<std::uint16_t> blocks,
    std::vector<std::uint8_t> biomes, std::array<std::uint32_t, 256> foliageColors) {
    ChunkMeshData mesh;
    mesh.chunkX = chunkX;
    mesh.chunkZ = chunkZ;
    std::map<std::uint16_t, std::vector<float>> materialVertices;
    auto pos = [chunkX, chunkZ](int x, int y, int z) -> Vec3 {
        return {static_cast<float>(chunkX * 16 + x), static_cast<float>(y),
            static_cast<float>(chunkZ * 16 + z)};
    };

    auto blockAt = [&blocks](int x, int y, int z) -> std::uint16_t {
        if (x < 0 || x >= 18 || y < 0 || y >= 256 || z < 0 || z >= 18) return 0;
        return blocks[(static_cast<std::size_t>(y) * 18 + z) * 18 + x];
    };
    // A neighbor only occludes a face when it is an opaque full cube (like
    // Java's isOpaque). Thin/partial blocks (torches, plants, snow layers,
    // fences, stairs, ...) must not cull the faces behind them, otherwise you
    // can see straight through terrain.
    auto occludes = [](std::uint16_t n) {
        if (n == 0 || isTranslucentMaterial(n)) return false;
        if (!block::Blocks::get(static_cast<block::BlockId>(n)).solid) return false;
        if (n < g_blockModels.size()) {
            const render::BlockModelTextures& e = g_blockModels[n];
            if (e.resolved && !e.elements.empty()) {
                for (const render::BlockModelElement& el : e.elements) {
                    if (el.x0 > 0.001f || el.y0 > 0.001f || el.z0 > 0.001f ||
                        el.x1 < 0.999f || el.y1 < 0.999f || el.z1 < 0.999f)
                        return false;
                }
            }
        }
        return true;
    };
    for (int y = 0; y < 256; ++y) {
        for (int z = 1; z <= 16; ++z) {
            for (int x = 1; x <= 16; ++x) {
                const std::uint16_t block = blockAt(x, y, z);
                if (block == 0) continue;
                const bool isGlassPane = block == static_cast<std::uint16_t>(block::BlockId::GLASS_PANE);
                const bool isDoor = block == static_cast<std::uint16_t>(block::BlockId::DOOR);
                const render::BlockModelTextures* modelEntry = nullptr;
                if (block < g_blockModels.size()) {
                    const render::BlockModelTextures& entry = g_blockModels[block];
                    if (entry.resolved && !entry.elements.empty()) modelEntry = &entry;
                }
                const bool hasModelGeometry = modelEntry != nullptr;
                if (block != static_cast<std::uint16_t>(block::BlockId::WATER) && !isGlassPane && !isDoor &&
                    !hasModelGeometry &&
                    !block::Blocks::get(static_cast<block::BlockId>(block)).solid) {
                    appendNonSolidBlock(materialVertices, block, chunkX, chunkZ, x, y, z);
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
                const bool currentIsTranslucent = isTranslucentMaterial(block);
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
                const auto blockName = block::Blocks::get(static_cast<block::BlockId>(block)).name;
                const bool isSpruceLeaves = blockName == "minecraft:spruce_leaves";
                const bool isBirchLeaves = blockName == "minecraft:birch_leaves";
                const bool isBiomeTintedLeaves = blockName == "minecraft:oak_leaves" ||
                    blockName == "minecraft:jungle_leaves" || blockName == "minecraft:acacia_leaves" ||
                    blockName == "minecraft:dark_oak_leaves";
                const std::uint8_t biomeId = biomes.size() == 18 * 18 ? biomes[z * 18 + x] : 1;
                const Vec3 foliageTint = isSpruceLeaves ? colorComponents(0x619961) :
                    isBirchLeaves ? colorComponents(8431445) :
                    colorComponents(foliageColors[biomeId]);
                if (modelEntry) {
                    // Render the block's model elements (slabs, stairs, fences,
                    // panes, ...) instead of a plain cube, like Java's baked model.
                    const float bx = static_cast<float>(chunkX * 16 + x - 1);
                    const float by = static_cast<float>(y);
                    const float bz = static_cast<float>(chunkZ * 16 + z - 1);
                    const float blockOrigin[3] = {bx, by, bz};
                    std::vector<EmittedPlane> emitted;
                    for (const render::BlockModelElement& element : modelEntry->elements) {
                        const float bounds[3][2] = {
                            {bx + element.x0, bx + element.x1},
                            {by + element.y0, by + element.y1},
                            {bz + element.z0, bz + element.z1}};
                        for (int dir = 0; dir < 6; ++dir) {
                            const auto& face = element.faces[dir];
                            if (!face) continue;
                            if (occludes(neighbors[dir]) ||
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

                            Vec3 tint = shade[dir];
                            if (block == 4 && dir == 0) tint = {0.60f, 0.82f, 0.48f};
                            if (block == 5) tint = {0.66f, 0.82f, 1.0f};
                            if (isSpruceLeaves || isBirchLeaves || isBiomeTintedLeaves) {
                                tint = {tint[0] * foliageTint[0], tint[1] * foliageTint[1],
                                        tint[2] * foliageTint[2]};
                            }
                            const auto corners = elementFaceCorners(
                                bounds[0][0], bounds[1][0], bounds[2][0],
                                bounds[0][1], bounds[1][1], bounds[2][1], dir);
                            const FaceUvAxes& axes = kFaceUvAxes[dir];
                            // Java's FaceBakery maps UVs in block space: a
                            // vertex at block coord c samples texel c*16 of the
                            // face's uv rect, so partial elements keep their
                            // correct texel region instead of stretching.
                            std::array<std::array<float, 2>, 4> uvs;
                            for (int c = 0; c < 4; ++c) {
                                const float pv[3] = {corners[c][0], corners[c][1], corners[c][2]};
                                const float tU = axisParam(pv[axes.uAxis] - blockOrigin[axes.uAxis],
                                                           0.0f, 1.0f, axes.uSign);
                                const float tV = axisParam(pv[axes.vAxis] - blockOrigin[axes.vAxis],
                                                           0.0f, 1.0f, axes.vSign);
                                uvs[c] = {face->u0 + tU * (face->u1 - face->u0),
                                          face->v0 + tV * (face->v1 - face->v0)};
                            }
                            appendElementQuad(materialVertices[materialFor(block, dir)],
                                              corners, uvs, tint);
                        }
                    }
                } else {
                    for (int face = 0; face < 6; ++face) {
                        if (occludes(neighbors[face]) ||
                            (currentIsTranslucent && neighbors[face] == block)) continue;
                        Vec3 tint = shade[face];
                        if (block == 4 && face == 0) tint = {0.60f, 0.82f, 0.48f};
                        if (block == 5) tint = {0.66f, 0.82f, 1.0f};
                        if (isSpruceLeaves || isBirchLeaves || isBiomeTintedLeaves) {
                            tint = {tint[0] * foliageTint[0], tint[1] * foliageTint[1],
                                    tint[2] * foliageTint[2]};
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

void BlockRenderer::uploadCompletedChunkMesh() {
    if (!pendingChunkMesh_.valid() ||
        pendingChunkMesh_.wait_for(std::chrono::seconds(0)) != std::future_status::ready) return;
    ChunkMeshData mesh = pendingChunkMesh_.get();
    const std::pair<int, int> key{mesh.chunkX, mesh.chunkZ};
    if (requestedChunkMeshes_.count(key) == 0) return;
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
}

void BlockRenderer::requestNextChunkMesh(const network::WorldSnapshot& world) {
    if (pendingChunkMesh_.valid()) return;
    int selectedX = 0;
    int selectedZ = 0;
    std::int64_t selectedDistance = std::numeric_limits<std::int64_t>::max();
    const int columns = world.width / 16;
    const int rows = world.depth / 16;
    const int centerX = static_cast<int>(std::floor(world.width * 0.5 / 16.0));
    const int centerZ = static_cast<int>(std::floor(world.depth * 0.5 / 16.0));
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
            if (distance < selectedDistance) {
                selectedDistance = distance;
                selectedX = chunkX;
                selectedZ = chunkZ;
            }
        }
    }
    if (selectedDistance == std::numeric_limits<std::int64_t>::max()) return;

    std::vector<std::uint16_t> blocks(18 * 18 * 256);
    std::vector<std::uint8_t> biomes(18 * 18, 1);
    const int localX = selectedX * 16 - world.originX;
    const int localZ = selectedZ * 16 - world.originZ;
    for (int y = 0; y < 256; ++y) {
        for (int z = 0; z < 18; ++z) {
            const std::size_t destination = (static_cast<std::size_t>(y) * 18 + z) * 18;
            for (int x = 0; x < 18; ++x) {
                blocks[destination + x] = world.getBlock(localX + x - 1, y, localZ + z - 1);
            }
        }
    }
    for (int z = 0; z < 18; ++z) {
        for (int x = 0; x < 18; ++x) {
            const int sampleX = localX + x - 1;
            const int sampleZ = localZ + z - 1;
            if (sampleX >= 0 && sampleX < world.width && sampleZ >= 0 && sampleZ < world.depth &&
                !world.biomes.empty()) {
                biomes[z * 18 + x] = world.biomes[static_cast<std::size_t>(sampleZ) * world.width + sampleX];
            }
        }
    }
    requestedChunkMeshes_.insert({selectedX, selectedZ});
    pendingChunkMesh_ = std::async(std::launch::async, &BlockRenderer::buildChunkMesh,
                                   selectedX, selectedZ, std::move(blocks), std::move(biomes), foliageColors_);
}

void BlockRenderer::render(std::shared_ptr<const network::WorldSnapshot> worldSnapshot, int width, int height,
                           float cameraPitch, const Camera::Matrix4& viewProjection) {
    if (!initialized_ || !worldSnapshot || !worldSnapshot->isValid() || width <= 0 || height <= 0) return;
    const network::WorldSnapshot& world = *worldSnapshot;
    for (const auto& key : dirtyChunks_) {
        requestedChunkMeshes_.erase(key);
    }
    dirtyChunks_.clear();
    uploadCompletedChunkMesh();
    requestNextChunkMesh(world);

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
    return pendingChunkMesh_.valid() &&
           pendingChunkMesh_.wait_for(std::chrono::seconds(0)) != std::future_status::ready;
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
    materialTextures_.clear();
    initialized_ = false;
}

}