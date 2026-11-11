#pragma once

#include <array>
#include <filesystem>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

namespace render {

// Face order matches BlockRenderer's neighbor/face arrays:
// 0=up(+y) 1=down(-y) 2=west(-x) 3=east(+x) 4=north(-z) 5=south(+z)
struct BlockModelElementFace {
    std::string texture;                    // resolved "minecraft/textures/..." path
    float u0 = 0.0f, v0 = 0.0f, u1 = 1.0f, v1 = 1.0f; // normalized UV rect
    int tintIndex = -1;                     // JSON "tintindex"; -1 = untinted
    // JSON "cullface" as a direction index (0=up 1=down 2=west 3=east
    // 4=north 5=south); -1 = no cullface. Like Java, a face is only
    // neighbor-culled when it declares one — portal/fire quads have none
    // and must render even against opaque neighbours.
    int cullDir = -1;
};

struct BlockModelElement {
    float x0 = 0, y0 = 0, z0 = 0, x1 = 0, y1 = 0, z1 = 0; // 0..1 block space
    std::array<std::optional<BlockModelElementFace>, 6> faces;
    // Arbitrary axis rotation for flat-quad elements (fire's tilted flame
    // sheets rotate ±22.5° about x/z). rotAxis: 0=x, 1=y, 2=z; -1 = none.
    // rotOrigin is block-local in 0..1 space, rotAngleDeg in degrees.
    int rotAxis = -1;
    float rotAngleDeg = 0.0f;
    float rotOrigin[3] = {0.0f, 0.0f, 0.0f};
    bool unshaded = false; // JSON "shade": false — skip face shading
};

struct BlockModelTextures {
    bool resolved = false;
    bool uniform = false;               // all six faces share one texture
    bool hasTint = false;               // any face declared a tintindex
    std::array<std::string, 6> faces;   // "minecraft/textures/..." asset paths
    std::string primary;                // sprite/particle texture for flat icons
    std::vector<BlockModelElement> elements; // model geometry; empty -> cube fallback
};

/**
 * BlockModelResolver mirrors Java's BlockStatesLoader + ModelLoader/BakedModel:
 * it resolves assets/minecraft/blockstates/<name>.json to a model under
 * assets/minecraft/models/block/, walks the parent chain merging texture
 * variables, and reads per-face "#texture" references out of the elements.
 * Client-side only; entries stay unresolved until initialize() is called.
 */
class BlockModelResolver {
public:
    static void initialize(const std::filesystem::path& assetRoot);
    // namespaced block name, e.g. "minecraft:dirt". Returns a cached,
    // possibly unresolved entry when no usable model JSON exists.
    static const BlockModelTextures& forBlock(const std::string& namespacedName);
    // Resolves the model for a specific block state. canonicalStateKey is
    // the "k=v;k=v" form produced by block::BlockClass::stateKey (see
    // Blocks::stateKeyOf). Empty key behaves like forBlock.
    static const BlockModelTextures& forBlockState(
        const std::string& namespacedName, const std::string& canonicalStateKey);
};

} // namespace render
