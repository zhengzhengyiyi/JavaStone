#include "render/BlockModelResolver.h"

#include "util/text/JsonValue.h"

#include <algorithm>
#include <cmath>
#include <fstream>
#include <initializer_list>
#include <mutex>
#include <sstream>

namespace render {
namespace {

constexpr std::size_t kMaxParentDepth = 16;

std::filesystem::path g_assetRoot;
std::unordered_map<std::string, BlockModelTextures> g_cache;
std::recursive_mutex g_mutex;

// Direction order matches BlockRenderer's neighbor/face arrays:
// up, down, west(-x), east(+x), north(-z), south(+z). Opposite faces are i^1.
constexpr std::array<const char*, 6> kDirections = {"up", "down", "west", "east", "north", "south"};

int directionIndex(const std::string& name) {
    for (std::size_t i = 0; i < kDirections.size(); ++i) {
        if (name == kDirections[i]) return static_cast<int>(i);
    }
    return -1;
}

struct ModelElementFace {
    std::string texRef;
    float u0 = 0, v0 = 0, u1 = 16, v1 = 16; // texels, as authored
};

struct ModelElementData {
    float from[3] = {0, 0, 0};
    float to[3] = {16, 16, 16};
    std::array<std::optional<ModelElementFace>, 6> faces;
    // Element rotation, kept only for y-axis quarter turns (fence/wall sides).
    // Other rotations (cross quads at 45°, wall torches, ...) are flagged and
    // the element is skipped rather than rendered with wrong geometry.
    bool rotateY = false;
    int quarterTurns = 0;
    float origin[3] = {8, 8, 8};
    bool unsupportedRotation = false;
};

// Merged result of one model file plus its parent chain.
struct ModelData {
    std::unordered_map<std::string, std::string> textures;   // var name -> texture ref
    std::unordered_map<std::string, std::string> faceRefs;   // direction -> "#var"/literal
    std::vector<ModelElementData> elements;                  // nearest ancestor's elements
};

std::unordered_map<std::string, ModelData> g_modelCache;

std::string readFile(const std::filesystem::path& path) {
    std::ifstream in(path);
    if (!in) return {};
    std::ostringstream contents;
    contents << in.rdbuf();
    return contents.str();
}

Texts::JsonValue parseJsonFile(const std::filesystem::path& path) {
    const std::string text = readFile(path);
    if (text.empty()) return {};
    try {
        return Texts::JsonValue::parse(text);
    } catch (...) {
        return {};
    }
}

std::string stripNamespace(std::string value) {
    constexpr std::string_view prefix = "minecraft:";
    if (value.rfind(prefix, 0) == 0) value.erase(0, prefix.size());
    return value;
}

// "block/dirt" / "minecraft:block/dirt" / "dirt" -> models/-relative path.
std::string modelPathForRef(std::string ref) {
    ref = stripNamespace(std::move(ref));
    if (ref.rfind("block/", 0) != 0 && ref.rfind("item/", 0) != 0) ref = "block/" + ref;
    return ref;
}

ModelData resolveModel(const std::string& relPath, std::size_t depth) {
    if (depth > kMaxParentDepth) return {};
    if (const auto it = g_modelCache.find(relPath); it != g_modelCache.end()) return it->second;

    ModelData data;
    const auto jsonPath = g_assetRoot / "minecraft" / "models" / (relPath + ".json");
    const Texts::JsonValue model = parseJsonFile(jsonPath);
    if (!model.isObject()) {
        g_modelCache.emplace(relPath, data);
        return data;
    }

    ModelData parentData;
    if (model.contains("parent") && model.at("parent").isString()) {
        parentData = resolveModel(modelPathForRef(model.at("parent").asString()), depth + 1);
    }
    data.textures = parentData.textures;
    data.faceRefs = parentData.faceRefs;
    data.elements = parentData.elements;

    // Textures always merge; the child's entries win over the parent's.
    if (model.contains("textures") && model.at("textures").isObject()) {
        for (const auto& [key, value] : model.at("textures").asObject()) {
            if (value.isString()) data.textures[key] = value.asString();
        }
    }

    // Elements: a model with its own elements replaces the parent's entirely
    // (Java semantics); otherwise the nearest ancestor's elements are used.
    if (model.contains("elements") && model.at("elements").isArray() &&
        !model.at("elements").asArray().empty()) {
        data.faceRefs.clear();
        data.elements.clear();
        for (const auto& element : model.at("elements").asArray()) {
            if (!element.isObject()) continue;
            ModelElementData parsed;
            auto readBounds = [&element, &parsed](const char* key, float* out) {
                if (!element.contains(key) || !element.at(key).isArray()) return;
                const auto& values = element.at(key).asArray();
                for (int i = 0; i < 3 && i < static_cast<int>(values.size()); ++i) {
                    if (values[i].isNumber()) out[i] = static_cast<float>(values[i].asNumber());
                }
            };
            readBounds("from", parsed.from);
            readBounds("to", parsed.to);
            if (element.contains("rotation") && element.at("rotation").isObject()) {
                const auto& rotation = element.at("rotation");
                const bool isYAxis = rotation.contains("axis") &&
                    rotation.at("axis").isString() &&
                    rotation.at("axis").asString() == "y";
                const double angle = rotation.contains("angle") && rotation.at("angle").isNumber()
                    ? rotation.at("angle").asNumber() : 0.0;
                const double turnsExact = angle / 90.0;
                const int turns = static_cast<int>(std::lround(turnsExact)) & 3;
                if (isYAxis && std::fabs(turnsExact - std::lround(turnsExact)) < 1e-6 &&
                    std::fabs(angle) > 1e-6) {
                    parsed.rotateY = true;
                    parsed.quarterTurns = turns;
                    if (rotation.contains("origin") && rotation.at("origin").isArray()) {
                        const auto& origin = rotation.at("origin").asArray();
                        for (int i = 0; i < 3 && i < static_cast<int>(origin.size()); ++i) {
                            if (origin[i].isNumber()) {
                                parsed.origin[i] = static_cast<float>(origin[i].asNumber());
                            }
                        }
                    }
                } else if (std::fabs(angle) > 1e-6) {
                    parsed.unsupportedRotation = true;
                }
            }
            if (element.contains("faces") && element.at("faces").isObject()) {
                for (const auto& [direction, face] : element.at("faces").asObject()) {
                    const int dir = directionIndex(direction);
                    if (dir < 0 || !face.isObject()) continue;
                    ModelElementFace elementFace;
                    if (face.contains("texture") && face.at("texture").isString()) {
                        elementFace.texRef = face.at("texture").asString();
                    }
                    if (face.contains("uv") && face.at("uv").isArray()) {
                        const auto& uv = face.at("uv").asArray();
                        float* coords[4] = {&elementFace.u0, &elementFace.v0,
                                            &elementFace.u1, &elementFace.v1};
                        for (int i = 0; i < 4 && i < static_cast<int>(uv.size()); ++i) {
                            if (uv[i].isNumber()) *coords[i] = static_cast<float>(uv[i].asNumber());
                        }
                    }
                    if (!elementFace.texRef.empty()) parsed.faces[dir] = elementFace;
                    // faceRefs keeps the first texture reference per direction
                    // for the representative face textures.
                    if (!elementFace.texRef.empty()) {
                        data.faceRefs.emplace(direction, elementFace.texRef);
                    }
                }
            }
            data.elements.push_back(std::move(parsed));
        }
    }

    g_modelCache.emplace(relPath, data);
    return data;
}

// "#var" references chase through the merged texture map; literals become
// "minecraft/textures/<ref>.png". Returns "" when unresolvable or missing.
std::string texturePathForRef(const std::string& ref, const ModelData& data, int depth = 0) {
    if (ref.empty() || depth > 8) return {};
    if (ref.front() == '#') {
        const auto it = data.textures.find(ref.substr(1));
        if (it == data.textures.end()) return {};
        return texturePathForRef(it->second, data, depth + 1);
    }
    std::string value = stripNamespace(ref);
    if (value.find('/') == std::string::npos) value = "block/" + value;
    const std::string path = "minecraft/textures/" + value + ".png";
    if (!std::filesystem::exists(g_assetRoot / path)) return {};
    return path;
}

std::string textureForKeys(const std::initializer_list<const char*>& keys,
                           const ModelData& data) {
    for (const char* key : keys) {
        const auto it = data.textures.find(key);
        if (it == data.textures.end()) continue;
        if (std::string path = texturePathForRef(it->second, data); !path.empty()) return path;
    }
    return {};
}

// Fallback per-direction picks from the merged texture variables, mirroring
// the common builtin parents (cube_all, cube_column, cube_bottom_top,
// orientable, cross, crop, ...).
std::string faceTextureFallback(const char* direction, const ModelData& data) {
    const std::string dir(direction);
    if (std::string path = textureForKeys({direction}, data); !path.empty()) return path;
    if (dir == "up") return textureForKeys({"top", "end", "all", "particle"}, data);
    if (dir == "down") return textureForKeys({"bottom", "end", "all", "particle"}, data);
    if (dir == "north") return textureForKeys({"front", "side", "all", "particle"}, data);
    return textureForKeys({"side", "all", "particle"}, data); // south, east, west
}

// Sprite-ish texture variables used for non-solid blocks and flat item icons.
constexpr const char* kSpriteKeys[] = {
    "cross", "plant", "crop", "fan", "stem", "torch", "rail", "texture",
    "fire", "vine", "flowerpot", "pane", "inside", "edge", "platform",
    "stand", "line", "dirt", "wool", "wood", "lock", "overlay", "pattern",
    "unlit", "lit", "particle", "all", "side", "top", "bottom",
    "up", "down", "north", "south", "east", "west"
};

std::string primaryTextureFor(const ModelData& data) {
    for (const char* key : kSpriteKeys) {
        const auto it = data.textures.find(key);
        if (it == data.textures.end()) continue;
        if (std::string path = texturePathForRef(it->second, data); !path.empty()) return path;
    }
    return {};
}

// Extracts the model reference ("block/dirt") from a blockstate variant value,
// which may be a string, an object with "model", or an array of those.
std::string modelRefFromVariant(const Texts::JsonValue& variant) {
    const Texts::JsonValue* entry = &variant;
    if (entry->isArray() && !entry->asArray().empty()) entry = &entry->asArray().front();
    if (entry->isString()) return entry->asString();
    if (entry->isObject() && entry->contains("model") && entry->at("model").isString()) {
        return entry->at("model").asString();
    }
    return {};
}

// A multipart "when" clause only references connection states our blocks do
// not track; treat direction/up conditions set to true as satisfied so fences,
// walls and bars render their connected shape, and skip everything else.
bool whenClauseSatisfied(const Texts::JsonValue& when) {
    if (!when.isObject()) return true;
    for (const auto& [key, value] : when.asObject()) {
        if (key != "north" && key != "east" && key != "south" && key != "west" &&
            key != "up" && key != "down") return false;
        const bool truth = (value.isBool() && value.asBool()) ||
                           (value.isString() && value.asString() == "true");
        if (!truth) return false;
    }
    return true;
}

struct ModelApply {
    std::string ref;
    int quarterTurnsY = 0;   // apply-level "y" rotation, quarter turns about center
    bool unsupported = false; // apply-level x/z rotation we cannot represent
};

std::string applyModelRef(const Texts::JsonValue& apply) {
    if (apply.isObject() && apply.contains("model") && apply.at("model").isString()) {
        return apply.at("model").asString();
    }
    if (apply.isArray() && !apply.asArray().empty()) {
        const Texts::JsonValue& first = apply.asArray().front();
        if (first.isObject() && first.contains("model") && first.at("model").isString()) {
            return first.at("model").asString();
        }
        if (first.isString()) return first.asString();
    }
    return {};
}

ModelApply applyModel(const Texts::JsonValue& apply) {
    ModelApply result;
    result.ref = applyModelRef(apply);
    if (apply.isObject()) {
        if (apply.contains("y") && apply.at("y").isNumber()) {
            result.quarterTurnsY =
                static_cast<int>(std::lround(apply.at("y").asNumber() / 90.0)) & 3;
        }
        for (const char* axis : {"x", "z"}) {
            if (apply.contains(axis) && apply.at(axis).isNumber() &&
                std::fabs(apply.at(axis).asNumber()) > 1e-6) {
                result.unsupported = true;
            }
        }
    }
    return result;
}

// Returns every model a blockstate can bake: one for "variants" blocks, all
// satisfied applies for "multipart" blocks (fences, walls, panes, ...).
std::vector<ModelApply> modelAppliesFromBlockstate(const Texts::JsonValue& blockstate,
                                                   const std::string& shortName = {}) {
    if (!blockstate.isObject()) return {};
    if (blockstate.contains("variants") && blockstate.at("variants").isObject()) {
        const auto& variants = blockstate.at("variants").asObject();
        // Prefer the plain "" variant; then variants without boolean-true
        // states (lit=true, ...) and with "bottom" (bottom slabs/stairs).
        const auto emptyIt = variants.find("");
        if (emptyIt != variants.end()) {
            const std::string ref = modelRefFromVariant(emptyIt->second);
            if (ref.empty()) return {};
            return {ModelApply{ref, 0}};
        }
        // Snow layers have no sensible default: pick a mid-height layer so
        // village roofs don't render as a 2px film or a full cube.
        if (shortName == "snow") {
            const auto midIt = variants.find("layers=4");
            if (midIt != variants.end()) {
                const std::string ref = modelRefFromVariant(midIt->second);
                if (!ref.empty()) return {ModelApply{ref, 0}};
            }
        }
        const Texts::JsonValue* best = nullptr;
        const Texts::JsonValue* bottom = nullptr;
        for (const auto& [key, value] : variants) {
            if (key.find("true") != std::string::npos) continue;
            best = &value;
            if (key.find("bottom") != std::string::npos) bottom = &value;
        }
        if (!best && !variants.empty()) best = &variants.begin()->second;
        if (bottom) best = bottom;
        const std::string ref = best ? modelRefFromVariant(*best) : std::string();
        if (ref.empty()) return {};
        return {ModelApply{ref, 0}};
    }
    if (blockstate.contains("multipart") && blockstate.at("multipart").isArray()) {
        std::vector<ModelApply> applies;
        for (const auto& part : blockstate.at("multipart").asArray()) {
            if (!part.isObject() || !part.contains("apply")) continue;
            const ModelApply apply = applyModel(part.at("apply"));
            if (apply.ref.empty()) continue;
            const bool hasWhen = part.contains("when");
            if (!hasWhen || whenClauseSatisfied(part.at("when"))) applies.push_back(apply);
        }
        if (applies.empty()) {
            // Fall back to the first apply so blocks like walls still render.
            for (const auto& part : blockstate.at("multipart").asArray()) {
                if (!part.isObject() || !part.contains("apply")) continue;
                const ModelApply apply = applyModel(part.at("apply"));
                if (!apply.ref.empty()) {
                    applies.push_back(apply);
                    break;
                }
            }
        }
        return applies;
    }
    return {};
}

// Rotates an x/z box footprint by quarter turns about the y axis at (ox, oz),
// like Java's element/apply y-rotation (fence/wall/bar side pieces).
void rotateXZBounds(float& x0, float& x1, float& z0, float& z1, float ox, float oz, int turns) {
    turns &= 3;
    if (turns == 0) return;
    float xs[4], zs[4];
    int i = 0;
    for (int cx = 0; cx < 2; ++cx) {
        for (int cz = 0; cz < 2; ++cz) {
            const float dx = (cx ? x1 : x0) - ox;
            const float dz = (cz ? z1 : z0) - oz;
            float rx = 0, rz = 0;
            switch (turns) {
            case 1: rx = dz;  rz = -dx; break;
            case 2: rx = -dx; rz = -dz; break;
            default: rx = -dz; rz = dx; break;
            }
            xs[i] = ox + rx;
            zs[i] = oz + rz;
            ++i;
        }
    }
    x0 = *std::min_element(xs, xs + 4);
    x1 = *std::max_element(xs, xs + 4);
    z0 = *std::min_element(zs, zs + 4);
    z1 = *std::max_element(zs, zs + 4);
}

void applyYawRotation(ModelElementData& element) {
    if (!element.rotateY) return;
    rotateXZBounds(element.from[0], element.to[0], element.from[2], element.to[2],
                   element.origin[0], element.origin[2], element.quarterTurns);
}

BlockModelTextures resolveBlock(const std::string& namespacedName) {
    BlockModelTextures result;
    const std::string shortName = namespacedName.substr(namespacedName.find(':') + 1);

    const auto blockstate = parseJsonFile(
        g_assetRoot / "minecraft" / "blockstates" / (shortName + ".json"));
    const std::vector<ModelApply> applies =
        modelAppliesFromBlockstate(blockstate, shortName);
    if (applies.empty()) return result;

    // Multipart blocks bake several models at once; merge their texture
    // variables (first wins) and concatenate their elements, applying each
    // apply's y-rotation to that model's element bounds.
    ModelData data;
    for (const ModelApply& apply : applies) {
        ModelData part = resolveModel(modelPathForRef(apply.ref), 0);
        for (auto& element : part.elements) {
            if (apply.unsupported) element.unsupportedRotation = true;
            rotateXZBounds(element.from[0], element.to[0], element.from[2], element.to[2],
                           8.0f, 8.0f, apply.quarterTurnsY);
        }
        for (const auto& [key, value] : part.textures) data.textures.emplace(key, value);
        for (const auto& [key, value] : part.faceRefs) data.faceRefs.emplace(key, value);
        data.elements.insert(data.elements.end(), part.elements.begin(), part.elements.end());
    }
    if (data.textures.empty() && data.faceRefs.empty() && data.elements.empty()) return result;

    // Per-face textures: elements' "#var" references win, then the
    // direction-key fallbacks.
    bool allSame = true;
    std::string first;
    for (std::size_t i = 0; i < kDirections.size(); ++i) {
        std::string path;
        const auto refIt = data.faceRefs.find(kDirections[i]);
        if (refIt != data.faceRefs.end()) {
            path = texturePathForRef(refIt->second, data);
        }
        if (path.empty()) path = faceTextureFallback(kDirections[i], data);
        result.faces[i] = path;
        if (path.empty() || (!first.empty() && path != first)) allSame = false;
        if (first.empty()) first = path;
    }
    result.primary = primaryTextureFor(data);
    if (result.primary.empty()) result.primary = first;
    result.uniform = allSame && !first.empty();
    if (result.uniform) result.primary = first; // keep primary consistent with the faces
    // Faces the model does not cover (cross quads, panes, ...) reuse the
    // primary texture so cube-approximated rendering never hits missing art.
    for (std::string& face : result.faces) {
        if (face.empty()) face = result.primary;
    }
    result.resolved = !result.primary.empty() ||
                      std::any_of(result.faces.begin(), result.faces.end(),
                                  [](const std::string& p) { return !p.empty(); });

    // Resolve element geometry: bounds are authored in 0..16, faces carry
    // "#var" texture references and texel UVs.
    for (ModelElementData source : data.elements) {
        if (source.unsupportedRotation) continue;
        applyYawRotation(source);
        BlockModelElement element;
        element.x0 = source.from[0] / 16.0f;
        element.y0 = source.from[1] / 16.0f;
        element.z0 = source.from[2] / 16.0f;
        element.x1 = source.to[0] / 16.0f;
        element.y1 = source.to[1] / 16.0f;
        element.z1 = source.to[2] / 16.0f;
        bool hasFace = false;
        for (std::size_t dir = 0; dir < kDirections.size(); ++dir) {
            const auto& sourceFace = source.faces[dir];
            if (!sourceFace) continue;
            const std::string path = texturePathForRef(sourceFace->texRef, data);
            if (path.empty()) continue;
            BlockModelElementFace face;
            face.texture = path;
            face.u0 = sourceFace->u0 / 16.0f;
            face.v0 = sourceFace->v0 / 16.0f;
            face.u1 = sourceFace->u1 / 16.0f;
            face.v1 = sourceFace->v1 / 16.0f;
            element.faces[dir] = face;
            hasFace = true;
        }
        if (hasFace) result.elements.push_back(std::move(element));
    }
    return result;
}

} // namespace

void BlockModelResolver::initialize(const std::filesystem::path& assetRoot) {
    std::lock_guard<std::recursive_mutex> lock(g_mutex);
    if (g_assetRoot == assetRoot) return;
    g_assetRoot = assetRoot;
    g_cache.clear();
    g_modelCache.clear();
}

const BlockModelTextures& BlockModelResolver::forBlock(const std::string& namespacedName) {
    std::lock_guard<std::recursive_mutex> lock(g_mutex);
    if (const auto it = g_cache.find(namespacedName); it != g_cache.end()) return it->second;
    BlockModelTextures entry;
    if (!g_assetRoot.empty()) entry = resolveBlock(namespacedName);
    return g_cache.emplace(namespacedName, std::move(entry)).first->second;
}

} // namespace render
