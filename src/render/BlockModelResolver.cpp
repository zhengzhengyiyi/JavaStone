#include "render/BlockModelResolver.h"

#include "util/text/JsonValue.h"

#include <algorithm>
#include <cmath>
#include <fstream>
#include <initializer_list>
#include <limits>
#include <map>
#include <mutex>
#include <sstream>

namespace render {
namespace {

constexpr std::size_t kMaxParentDepth = 16;

std::filesystem::path g_assetRoot;
std::unordered_map<std::string, BlockModelTextures> g_cache;
// "name|k=v;k=v" -> resolved state-variant model
std::unordered_map<std::string, BlockModelTextures> g_stateCache;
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
    int tintIndex = -1;                  // JSON "tintindex"; -1 = untinted
    int cullDir = -1;                    // JSON "cullface" direction index; -1 = none
};

struct ModelElementData {
    float from[3] = {0, 0, 0};
    float to[3] = {16, 16, 16};
    std::array<std::optional<ModelElementFace>, 6> faces;
    // Element/apply rotations: y-axis quarter turns bake into bounds;
    // arbitrary axes are kept as rotAxis/rotAngleDeg and emitted as
    // rotated per-face quads at render time.
    bool rotateY = false;
    int quarterTurns = 0;
    float origin[3] = {8, 8, 8};
    // Arbitrary axis rotation kept for flat-quad elements (one degenerate
    // axis) like fire's tilted sheets; rotAxis -1 = none.
    int rotAxis = -1;
    float rotAngleDeg = 0.0f;
    float rotOrigin[3] = {0.0f, 0.0f, 0.0f};
    bool unshaded = false;
    bool unsupportedRotation = false;
};

// Merged result of one model file plus its parent chain.
struct ModelData {
    std::unordered_map<std::string, std::string> textures;   // var name -> texture ref
    std::unordered_map<std::string, std::string> faceRefs;   // direction -> "#var"/literal
    std::vector<ModelElementData> elements;                  // nearest ancestor's elements
    bool hasTint = false;                                    // any face declared tintindex
};

std::unordered_map<std::string, ModelData> g_modelCache;

// Defined below; used by the stateless multipart fallback to evaluate
// "when" clauses against Java's default (all-false) connection state.
bool whenSatisfiedByState(const Texts::JsonValue& when,
                          const std::unordered_map<std::string, std::string>& props);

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
    data.hasTint = parentData.hasTint;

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
        data.hasTint = false; // own elements replace the parent's entirely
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
                    // Non-y-axis or non-quarter rotations can't be baked
                    // into box bounds — emit them at render time as
                    // per-face quads rotated about the element origin
                    // (fire sheets, wall torches, x/z-rotated variants).
                    int axis = -1;
                    if (rotation.contains("axis") && rotation.at("axis").isString()) {
                        const std::string& a = rotation.at("axis").asString();
                        if (a == "x") axis = 0;
                        else if (a == "y") axis = 1;
                        else if (a == "z") axis = 2;
                    }
                    if (axis >= 0) {
                        parsed.rotAxis = axis;
                        parsed.rotAngleDeg = static_cast<float>(angle);
                        if (rotation.contains("origin") && rotation.at("origin").isArray()) {
                            const auto& origin = rotation.at("origin").asArray();
                            for (int i = 0; i < 3 && i < static_cast<int>(origin.size()); ++i) {
                                if (origin[i].isNumber())
                                    parsed.rotOrigin[i] = static_cast<float>(origin[i].asNumber()) / 16.0f;
                            }
                        }
                    } else {
                        parsed.unsupportedRotation = true;
                    }
                }
            }
            // Java "shade": false marks fullbright elements (fire, lantern
            // flames, ...) that skip directional face shading.
            if (element.contains("shade") && element.at("shade").isBool() &&
                !element.at("shade").asBool())
                parsed.unshaded = true;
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
                    if (face.contains("tintindex") && face.at("tintindex").isNumber()) {
                        elementFace.tintIndex =
                            static_cast<int>(face.at("tintindex").asNumber());
                        data.hasTint = true;
                    }
                    if (face.contains("cullface") && face.at("cullface").isString()) {
                        elementFace.cullDir =
                            directionIndex(face.at("cullface").asString());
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
        if (key == "OR" || key == "AND") {
            if (!value.isArray()) return false;
            bool any = false, all = true;
            for (const auto& sub : value.asArray()) {
                const bool satisfied = whenClauseSatisfied(sub);
                any = any || satisfied;
                all = all && satisfied;
            }
            if ((key == "OR" && !any) || (key == "AND" && !all)) return false;
            continue;
        }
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
    int quarterTurnsX = 0;   // apply-level "x" rotation (only 180 is supported)
    int rotAxis = -1;        // apply-level x/z rotation emitted per-face
    float rotAngleDeg = 0.0f;
    bool unsupported = false; // rotations we cannot represent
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
        if (apply.contains("x") && apply.at("x").isNumber()) {
            const double angle = apply.at("x").asNumber();
            const double turnsExact = angle / 90.0;
            const int turns = static_cast<int>(std::lround(turnsExact)) & 3;
            // 180° about x is an exact y/z flip (top-half stairs/slabs);
            // other angles become a per-face rotation about the block
            // centre at emit time (wall buttons, ...).
            if (turns == 2 && std::fabs(turnsExact - 2.0) < 1e-6)
                result.quarterTurnsX = 2;
            else if (std::fabs(angle) > 1e-6) {
                result.rotAxis = 0;
                result.rotAngleDeg = static_cast<float>(angle);
            }
        }
        if (apply.contains("z") && apply.at("z").isNumber() &&
            std::fabs(apply.at("z").asNumber()) > 1e-6) {
            if (result.rotAxis >= 0) {
                result.unsupported = true; // combined x+z rotation: rare
            } else {
                result.rotAxis = 2;
                result.rotAngleDeg = static_cast<float>(apply.at("z").asNumber());
            }
        }
    }
    return result;
}

// A "variants" value may be a model string, an apply object carrying
// x/y/z rotation, or a list of applies — like Java's variant -> models.
std::vector<ModelApply> appliesFromVariantValue(const Texts::JsonValue& variant) {
    std::vector<ModelApply> out;
    if (variant.isArray()) {
        for (const auto& item : variant.asArray()) {
            if (item.isString()) {
                out.push_back(ModelApply{item.asString()});
                continue;
            }
            ModelApply a = applyModel(item);
            if (!a.ref.empty()) out.push_back(a);
        }
        return out;
    }
    if (variant.isString()) return {ModelApply{variant.asString()}};
    ModelApply a = applyModel(variant);
    if (!a.ref.empty()) out.push_back(a);
    return out;
}

// "variants" arrays are Java WeightedUnbakedModel alternatives: one model is
// picked per block at render time, not merged. Our baked-model cache is
// per-block-id, so keep the first (unrotated) alternative instead of stacking
// every rotation — stacking is what made netherrack/grass render wrong.
std::vector<ModelApply> appliesFromVariantValuePick(const Texts::JsonValue& variant) {
    if (variant.isArray()) {
        for (const auto& item : variant.asArray()) {
            if (item.isString()) return {ModelApply{item.asString()}};
            ModelApply a = applyModel(item);
            if (!a.ref.empty()) return {a};
        }
        return {};
    }
    return appliesFromVariantValue(variant);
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
            auto applies = appliesFromVariantValuePick(emptyIt->second);
            if (!applies.empty()) return applies;
        }
        // Snow layers have no sensible default: pick a mid-height layer so
        // village roofs don't render as a 2px film or a full cube.
        if (shortName == "snow") {
            const auto midIt = variants.find("layers=4");
            if (midIt != variants.end()) {
                auto applies = appliesFromVariantValuePick(midIt->second);
                if (!applies.empty()) return applies;
            }
        }
        const Texts::JsonValue* best = nullptr;
        const Texts::JsonValue* bottom = nullptr;
        const Texts::JsonValue* axisY = nullptr;
        for (const auto& [key, value] : variants) {
            if (key.find("true") != std::string::npos) continue;
            best = &value;
            if (key.find("bottom") != std::string::npos) bottom = &value;
            // Java's default pillar state is axis=y; without this the
            // last-sorted variant (axis=z) wins and every unrotated log
            // renders with its end caps on the wrong faces.
            if (key.find("axis=y") != std::string::npos) axisY = &value;
        }
        if (!best && !variants.empty()) best = &variants.begin()->second;
        if (bottom) best = bottom;
        if (axisY) best = axisY;
        if (best) return appliesFromVariantValuePick(*best);
        return {};
    }
    if (blockstate.contains("multipart") && blockstate.at("multipart").isArray()) {
        // Prefer the block's default state (every connection false) — that
        // is what Java's unmodified state looks like (floor fire, unconnected
        // fence post). Only if nothing matches do we fall back to the
        // "treat every connection as present" heuristic for fences/walls.
        // MushroomBlock is the exception: its Java default state sets all
        // six exposure booleans true (isolated block = outer texture on
        // every face); false means "same mushroom block next door" -> the
        // mushroom_block_inside skin, which an unmodified block never uses.
        const bool mushroomBlock =
            shortName == "brown_mushroom_block" ||
            shortName == "red_mushroom_block" ||
            shortName == "mushroom_stem";
        const char* defaultValue = mushroomBlock ? "true" : "false";
        std::unordered_map<std::string, std::string> defaultProps;
        for (const char* dir : {"north", "east", "south", "west", "up", "down"})
            defaultProps[dir] = defaultValue;
        std::vector<ModelApply> defaultApplies;
        for (const auto& part : blockstate.at("multipart").asArray()) {
            if (!part.isObject() || !part.contains("apply")) continue;
            const bool hasWhen = part.contains("when");
            if (!hasWhen || whenSatisfiedByState(part.at("when"), defaultProps)) {
                auto partApplies = appliesFromVariantValue(part.at("apply"));
                defaultApplies.insert(defaultApplies.end(),
                                      std::make_move_iterator(partApplies.begin()),
                                      std::make_move_iterator(partApplies.end()));
            }
        }
        if (!defaultApplies.empty()) return defaultApplies;
        std::vector<ModelApply> applies;
        for (const auto& part : blockstate.at("multipart").asArray()) {
            if (!part.isObject() || !part.contains("apply")) continue;
            // "apply" may be a list of models (fire's floor/side sets) —
            // expand it like a variant value so none are dropped.
            std::vector<ModelApply> partApplies =
                appliesFromVariantValue(part.at("apply"));
            if (partApplies.empty()) continue;
            const bool hasWhen = part.contains("when");
            if (!hasWhen || whenClauseSatisfied(part.at("when")))
                applies.insert(applies.end(),
                               std::make_move_iterator(partApplies.begin()),
                               std::make_move_iterator(partApplies.end()));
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

// ============================================================
// State-aware resolution (Java block states)
// ============================================================

// Canonicalizes a blockstate variant key ("facing=east,half=bottom")
// into the same "k=v;k=v" sorted form BlockClass::stateKey produces.
std::string canonicalVariantKey(const std::string& variantKey) {
    if (variantKey.empty()) return {};
    std::map<std::string, std::string> props;
    std::size_t start = 0;
    while (start <= variantKey.size()) {
        const std::size_t comma = variantKey.find(',', start);
        const std::string token = variantKey.substr(
            start, comma == std::string::npos ? std::string::npos : comma - start);
        const std::size_t eq = token.find('=');
        if (eq != std::string::npos)
            props[token.substr(0, eq)] = token.substr(eq + 1);
        if (comma == std::string::npos) break;
        start = comma + 1;
    }
    std::string key;
    for (const auto& [k, v] : props) {
        if (!key.empty()) key += ';';
        key += k;
        key += '=';
        key += v;
    }
    return key;
}

// Inverse of canonicalVariantKey: "k=v;k=v" -> property map.
std::unordered_map<std::string, std::string>
statePropsFromKey(const std::string& canonicalKey) {
    std::unordered_map<std::string, std::string> props;
    std::size_t start = 0;
    while (start <= canonicalKey.size()) {
        const std::size_t sep = canonicalKey.find(';', start);
        const std::string token = canonicalKey.substr(
            start, sep == std::string::npos ? std::string::npos : sep - start);
        const std::size_t eq = token.find('=');
        if (eq != std::string::npos)
            props[token.substr(0, eq)] = token.substr(eq + 1);
        if (sep == std::string::npos) break;
        start = sep + 1;
    }
    return props;
}

// Multipart "when" evaluated against an actual state property map
// (all conditions must hold, like Java's AndClause).
bool whenSatisfiedByState(const Texts::JsonValue& when,
                          const std::unordered_map<std::string, std::string>& props) {
    if (!when.isObject()) return true;
    for (const auto& [key, value] : when.asObject()) {
        // Java's conditional clauses: "OR"/"AND" hold a list of sub-clauses.
        if (key == "OR" || key == "AND") {
            if (!value.isArray()) return false;
            bool any = false, all = true;
            for (const auto& sub : value.asArray()) {
                const bool satisfied = whenSatisfiedByState(sub, props);
                any = any || satisfied;
                all = all && satisfied;
            }
            if ((key == "OR" && !any) || (key == "AND" && !all)) return false;
            continue;
        }
        std::string expected;
        if (value.isBool()) expected = value.asBool() ? "true" : "false";
        else if (value.isString()) expected = value.asString();
        else return false;
        const auto it = props.find(key);
        if (it == props.end() || it->second != expected) return false;
    }
    return true;
}

// State-aware variant of modelAppliesFromBlockstate: picks the exact
// "variants" entry matching the canonical state key, or evaluates
// "multipart" when-clauses against the state's properties.
std::vector<ModelApply>
modelAppliesFromBlockstateState(const Texts::JsonValue& blockstate,
                                const std::string& canonicalKey) {
    if (!blockstate.isObject()) return {};
    if (blockstate.contains("variants") && blockstate.at("variants").isObject()) {
        const auto& variants = blockstate.at("variants").asObject();
        // Java states are complete, but our runtime state keys are sparse
        // (callers only pass the props they care about). Treat the key as
        // a partial state: a variant matches when every key prop agrees,
        // and the variant with the fewest extra props wins — an exact
        // match is just the zero-extra case.
        const auto want = statePropsFromKey(canonicalKey);
        const Texts::JsonValue* best = nullptr;
        std::size_t bestExtras = std::numeric_limits<std::size_t>::max();
        for (const auto& [key, value] : variants) {
            const auto have = statePropsFromKey(canonicalVariantKey(key));
            bool match = true;
            for (const auto& [k, v] : want) {
                const auto it = have.find(k);
                if (it == have.end() || it->second != v) { match = false; break; }
            }
            if (!match) continue;
            const std::size_t extras = have.size() - want.size();
            if (extras < bestExtras) {
                bestExtras = extras;
                best = &value;
            }
        }
        if (best) return appliesFromVariantValuePick(*best);
        return {};
    }
    if (blockstate.contains("multipart") && blockstate.at("multipart").isArray()) {
        const auto props = statePropsFromKey(canonicalKey);
        std::vector<ModelApply> applies;
        for (const auto& part : blockstate.at("multipart").asArray()) {
            if (!part.isObject() || !part.contains("apply")) continue;
            std::vector<ModelApply> partApplies =
                appliesFromVariantValue(part.at("apply"));
            if (partApplies.empty()) continue;
            const bool hasWhen = part.contains("when");
            if (!hasWhen || whenSatisfiedByState(part.at("when"), props))
                applies.insert(applies.end(),
                               std::make_move_iterator(partApplies.begin()),
                               std::make_move_iterator(partApplies.end()));
        }
        return applies;
    }
    return {};
}

// Rotates an x/z box footprint by quarter turns about the y axis at (ox, oz),
// like Java's element/apply y-rotation (fence/wall/bar side pieces).
// Java's positive y angle rotates clockwise seen from above (+x -> +z for
// y=90); negate the turn count to match — the raw formula below turns the
// other way, which mirrored every rotated stair/fence variant.
void rotateXZBounds(float& x0, float& x1, float& z0, float& z1, float ox, float oz, int turns) {
    turns = (-turns) & 3;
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

// Remap face normals for a y-axis quarter turn, matching rotateXZBounds:
// one turn cycles west->south->east->north->west; up/down unchanged.
void rotateFacesYawQuarter(ModelElementData& element, int turns) {
    static const int kYawCycle[6] = {0, 1, 5, 4, 2, 3}; // newDir[oldDir]
    // Same inversion as rotateXZBounds: Java y angles run clockwise from
    // above, so the face cycle must be applied (-turns) times to stay in
    // sync with the bounds rotation.
    const int steps = (-turns) & 3;
    for (int turn = 0; turn < steps; ++turn) {
        std::array<std::optional<ModelElementFace>, 6> next;
        for (int d = 0; d < 6; ++d) {
            next[kYawCycle[d]] = element.faces[d];
            // The cullface direction rotates with the model, like Java.
            if (next[kYawCycle[d]] && next[kYawCycle[d]]->cullDir >= 0)
                next[kYawCycle[d]]->cullDir = kYawCycle[next[kYawCycle[d]]->cullDir];
        }
        element.faces = next;
    }
}

void applyYawRotation(ModelElementData& element) {
    if (!element.rotateY) return;
    rotateXZBounds(element.from[0], element.to[0], element.from[2], element.to[2],
                   element.origin[0], element.origin[2], element.quarterTurns);
    // Face normals rotate with the bounds: a quad that faced north/south
    // (fire's side sheets) must face east/west after a 90° turn, otherwise
    // the emitter produces zero-area geometry on the wrong plane.
    rotateFacesYawQuarter(element, element.quarterTurns);
}

// 180° rotation about the x axis (apply-level "x": 180 — top-half
// stairs/slabs): flips y and z bounds, swaps up<->down and
// north<->south faces, and rotates every face's UVs by 180°.
void rotateElementX180(ModelElementData& e) {
    for (int axis = 1; axis < 3; ++axis) {
        const float lo = e.from[axis], hi = e.to[axis];
        e.from[axis] = 16.0f - hi;
        e.to[axis] = 16.0f - lo;
    }
    std::array<std::optional<ModelElementFace>, 6> old;
    for (int i = 0; i < 6; ++i) old[i] = e.faces[i];
    auto flipUV = [](ModelElementFace& f) {
        const float u0 = f.u0, v0 = f.v0;
        f.u0 = 16.0f - f.u1; f.u1 = 16.0f - u0;
        f.v0 = 16.0f - f.v1; f.v1 = 16.0f - v0;
    };
    auto put = [&](int dst, int src) {
        if (!old[src]) return;
        ModelElementFace f = *old[src];
        flipUV(f);
        // The cullface direction flips with the face normal: up<->down,
        // north<->south, west/east unchanged.
        if (f.cullDir == 0) f.cullDir = 1;
        else if (f.cullDir == 1) f.cullDir = 0;
        else if (f.cullDir == 4) f.cullDir = 5;
        else if (f.cullDir == 5) f.cullDir = 4;
        e.faces[dst] = f;
    };
    for (int i = 0; i < 6; ++i) e.faces[i].reset();
    put(1, 0); // up -> down
    put(0, 1); // down -> up
    put(4, 5); // south -> north
    put(5, 4); // north -> south
    put(2, 2); // west stays (rotated in-plane)
    put(3, 3); // east stays
}

// Face table mirrors BlockRenderer's kFaceUvAxes (dirs: up,down,west,
// east,north,south). Used to bake apply-level x/z quarter-turn rotations
// into model geometry like Java's BlockModel deserializer does.
struct FaceAxesDef { int uAxis, vAxis; float uSign, vSign; };
constexpr FaceAxesDef kFaceAxesDefs[6] = {
    {0, 2,  1.0f,  1.0f},  // up
    {0, 2,  1.0f, -1.0f},  // down
    {2, 1,  1.0f,  1.0f},  // west
    {2, 1, -1.0f,  1.0f},  // east
    {0, 1, -1.0f,  1.0f},  // north
    {0, 1,  1.0f,  1.0f},  // south
};
constexpr int kDirNormals[6][3] = {
    {0, 1, 0}, {0, -1, 0}, {-1, 0, 0}, {1, 0, 0}, {0, 0, -1}, {0, 0, 1}};

int dirForNormal(const int n[3]) {
    for (int d = 0; d < 6; ++d) {
        if (kDirNormals[d][0] == n[0] && kDirNormals[d][1] == n[1] &&
            kDirNormals[d][2] == n[2]) return d;
    }
    return -1;
}

// Signed axis unit vector: axis 0=x,1=y,2=z.
void axisVec(int axis, float sign, float out[3]) {
    out[0] = out[1] = out[2] = 0.0f;
    out[axis] = sign;
}

// Linear part of a quarter turn about x (axis 0) or z (axis 2).
// turns is 1..3; matches BlockRenderer's rotatePoint convention:
// x+90: (x,y,z)->(x,-z,y);  z+90: (x,y,z)->(-y,x,z).
void rotateVecQuarter(int axis, int turns, const float in[3], float out[3]) {
    float v[3] = {in[0], in[1], in[2]};
    for (int i = 0; i < turns; ++i) {
        if (axis == 0) {
            const float y = v[1], z = v[2];
            v[1] = -z; v[2] = y;
        } else {
            const float x = v[0], y = v[1];
            v[0] = -y; v[1] = x;
        }
    }
    out[0] = v[0]; out[1] = v[1]; out[2] = v[2];
}

// Point map including the 0..16 -> 0..16 flip about the center (8,8,8).
void rotatePointQuarter(int axis, int turns, const float in[3], float out[3]) {
    // Translate to centered coords, rotate, translate back.
    float v[3] = {in[0] - 8.0f, in[1] - 8.0f, in[2] - 8.0f};
    rotateVecQuarter(axis, turns, v, v);
    out[0] = v[0] + 8.0f; out[1] = v[1] + 8.0f; out[2] = v[2] + 8.0f;
}

// Bakes an apply-level quarter-turn rotation (Java BlockModel x/z apply
// of 90/180/270 degrees) into element bounds and the per-face table:
// bounds rotate about the block center, each face moves to its rotated
// direction with UVs transposed/flipped so the texture stays glued to the
// quad, and cullface directions rotate with their normals.
void rotateElementQuarter(ModelElementData& e, int axis, int turns) {
    turns &= 3;
    if (turns == 0 || e.rotAxis >= 0) return;

    // Bounds: rotate all 8 corners and take the componentwise hull.
    float newFrom[3] = {16.0f, 16.0f, 16.0f};
    float newTo[3] = {0.0f, 0.0f, 0.0f};
    for (int cx = 0; cx < 2; ++cx)
        for (int cy = 0; cy < 2; ++cy)
            for (int cz = 0; cz < 2; ++cz) {
                const float p[3] = {cx ? e.to[0] : e.from[0],
                                    cy ? e.to[1] : e.from[1],
                                    cz ? e.to[2] : e.from[2]};
                float q[3];
                rotatePointQuarter(axis, turns, p, q);
                for (int a = 0; a < 3; ++a) {
                    newFrom[a] = std::min(newFrom[a], q[a]);
                    newTo[a] = std::max(newTo[a], q[a]);
                }
            }
    for (int a = 0; a < 3; ++a) { e.from[a] = newFrom[a]; e.to[a] = newTo[a]; }

    std::array<std::optional<ModelElementFace>, 6> rotated;
    for (int d = 0; d < 6; ++d) {
        if (!e.faces[d]) continue;
        const ModelElementFace& f = *e.faces[d];
        // Rotated face normal -> destination direction.
        const float n[3] = {static_cast<float>(kDirNormals[d][0]),
                            static_cast<float>(kDirNormals[d][1]),
                            static_cast<float>(kDirNormals[d][2])};
        float nr[3];
        rotateVecQuarter(axis, turns, n, nr);
        const int nd[3] = {static_cast<int>(std::lround(nr[0])),
                           static_cast<int>(std::lround(nr[1])),
                           static_cast<int>(std::lround(nr[2]))};
        const int dst = dirForNormal(nd);
        if (dst < 0) continue;

        // Texture axes: old u/v directions rotated into world space.
        const FaceAxesDef& od = kFaceAxesDefs[d];
        const FaceAxesDef& ndDef = kFaceAxesDefs[dst];
        float uo[3], vo[3], un[3], vn[3];
        axisVec(od.uAxis, od.uSign, uo);
        axisVec(od.vAxis, od.vSign, vo);
        axisVec(ndDef.uAxis, ndDef.uSign, un);
        axisVec(ndDef.vAxis, ndDef.vSign, vn);
        float uoR[3], voR[3];
        rotateVecQuarter(axis, turns, uo, uoR);
        rotateVecQuarter(axis, turns, vo, voR);
        // s' = alpha*s + beta*t ; t' = gamma*s + delta*t
        const float alpha = uoR[0]*un[0] + uoR[1]*un[1] + uoR[2]*un[2];
        const float beta  = voR[0]*un[0] + voR[1]*un[1] + voR[2]*un[2];
        const float gamma = uoR[0]*vn[0] + uoR[1]*vn[1] + uoR[2]*vn[2];
        const float delta = voR[0]*vn[0] + voR[1]*vn[1] + voR[2]*vn[2];

        ModelElementFace nf = f;
        // A negative direction cosine means the new param axis runs opposite
        // the old one (s' = 1 - s): swap the UV endpoints so the texture
        // stays glued. Multiplying by the sign instead yields negative UVs
        // ([-1,0]) that sample outside the atlas — mushroom blocks lost
        // their top/bottom faces this way.
        auto remapAxis = [](float lo, float hi, float dir) {
            return dir < 0.0f ? std::pair<float, float>{hi, lo}
                              : std::pair<float, float>{lo, hi};
        };
        if (std::fabs(beta) > 0.5f || std::fabs(gamma) > 0.5f) {
            // Transposed: new u comes from old v, new v from old u.
            const auto bu = remapAxis(f.v0, f.v1, beta);
            const auto gv = remapAxis(f.u0, f.u1, gamma);
            nf.u0 = bu.first;  nf.u1 = bu.second;
            nf.v0 = gv.first;  nf.v1 = gv.second;
        } else {
            const auto au = remapAxis(f.u0, f.u1, alpha);
            const auto dv = remapAxis(f.v0, f.v1, delta);
            nf.u0 = au.first;  nf.u1 = au.second;
            nf.v0 = dv.first;  nf.v1 = dv.second;
        }
        // cullface rotates with the face normal.
        if (f.cullDir >= 0 && f.cullDir < 6) {
            const float cn[3] = {static_cast<float>(kDirNormals[f.cullDir][0]),
                                 static_cast<float>(kDirNormals[f.cullDir][1]),
                                 static_cast<float>(kDirNormals[f.cullDir][2])};
            float cnr[3];
            rotateVecQuarter(axis, turns, cn, cnr);
            const int cnd[3] = {static_cast<int>(std::lround(cnr[0])),
                                static_cast<int>(std::lround(cnr[1])),
                                static_cast<int>(std::lround(cnr[2]))};
            nf.cullDir = dirForNormal(cnd);
        }
        rotated[dst] = std::move(nf);
    }
    e.faces = std::move(rotated);
}

BlockModelTextures resolveBlock(const std::string& namespacedName,
                                const std::string& stateKey = {}) {
    BlockModelTextures result;
    const std::string shortName = namespacedName.substr(namespacedName.find(':') + 1);

    const auto blockstate = parseJsonFile(
        g_assetRoot / "minecraft" / "blockstates" / (shortName + ".json"));
    std::vector<ModelApply> applies;
    if (!stateKey.empty()) {
        applies = modelAppliesFromBlockstateState(blockstate, stateKey);
        // Unknown/incomplete state -> fall back to the default variant so
        // the block still renders something sensible.
        if (applies.empty())
            applies = modelAppliesFromBlockstate(blockstate, shortName);
    } else {
        applies = modelAppliesFromBlockstate(blockstate, shortName);
    }
    if (applies.empty()) return result;

    // Multipart blocks bake several models at once; merge their texture
    // variables (first wins) and concatenate their elements, applying each
    // apply's y-rotation to that model's element bounds.
    ModelData data;
    for (const ModelApply& apply : applies) {
        ModelData part = resolveModel(modelPathForRef(apply.ref), 0);
        for (auto& element : part.elements) {
            if (apply.unsupported) element.unsupportedRotation = true;
            // Apply-level x/z rotations that are exact quarter turns bake
            // into bounds + face table like Java's model rotation; other
            // angles stay as runtime rotAxis quads (fire sheets, ...).
            bool bakedQuarter = false;
            if (apply.rotAxis >= 0 && element.rotAxis < 0) {
                const double turnsExact = apply.rotAngleDeg / 90.0;
                const int tq = static_cast<int>(std::lround(turnsExact)) & 3;
                if (tq != 0 && std::fabs(turnsExact - tq) < 1e-6) {
                    rotateElementQuarter(element, apply.rotAxis, tq);
                    bakedQuarter = true;
                }
            }
            if (!bakedQuarter && apply.rotAxis >= 0) {
                element.rotAxis = apply.rotAxis;
                element.rotAngleDeg = apply.rotAngleDeg;
                element.rotOrigin[0] = element.rotOrigin[1] =
                    element.rotOrigin[2] = 0.5f;
            }
            if (apply.quarterTurnsX == 2) rotateElementX180(element);
            rotateXZBounds(element.from[0], element.to[0], element.from[2], element.to[2],
                           8.0f, 8.0f, apply.quarterTurnsY);
            rotateFacesYawQuarter(element, apply.quarterTurnsY);
        }
        for (const auto& [key, value] : part.textures) data.textures.emplace(key, value);
        for (const auto& [key, value] : part.faceRefs) data.faceRefs.emplace(key, value);
        data.hasTint = data.hasTint || part.hasTint;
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
    result.hasTint = data.hasTint;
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
        if (source.rotAxis >= 0) {
            element.rotAxis = source.rotAxis;
            element.rotAngleDeg = source.rotAngleDeg;
            for (int i = 0; i < 3; ++i) element.rotOrigin[i] = source.rotOrigin[i];
        }
        element.unshaded = source.unshaded;
        bool hasFace = false;
        for (std::size_t dir = 0; dir < kDirections.size(); ++dir) {
            const auto& sourceFace = source.faces[dir];
            if (!sourceFace) continue;
            const std::string path = texturePathForRef(sourceFace->texRef, data);
            if (path.empty()) continue;
            BlockModelElementFace face;
            face.texture = path;
            face.u0 = sourceFace->u0 / 16.0f;
            // Authored uv v is measured from the texture's top edge (Java
            // convention), but our atlas/GUI textures are stored bottom-up,
            // so v must be flipped into bottom-up space here. Symmetric
            // [0,1] rects are unaffected; asymmetric ones (end portal frame
            // sides skip the top 3 transparent texels) would otherwise sample
            // the wrong rows.
            face.v0 = 1.0f - sourceFace->v1 / 16.0f;
            face.u1 = sourceFace->u1 / 16.0f;
            face.v1 = 1.0f - sourceFace->v0 / 16.0f;
            face.tintIndex = sourceFace->tintIndex;
            face.cullDir = sourceFace->cullDir;
            element.faces[dir] = face;
            hasFace = true;
        }
        if (hasFace) result.elements.push_back(std::move(element));
    }
    return result;
}

bool nameIsBed(const std::string& namespacedName) {
    return namespacedName.size() > 4 &&
           namespacedName.compare(namespacedName.size() - 4, 4, "_bed") == 0;
}

std::string bedColorName(const std::string& namespacedName) {
    std::string color = namespacedName;
    const auto colon = color.find(':');
    if (colon != std::string::npos) color = color.substr(colon + 1);
    if (color.size() > 4 && color.compare(color.size() - 4, 4, "_bed") == 0)
        color.resize(color.size() - 4);
    return color;
}

std::string bedStateValue(const std::string& key, const std::string& wanted) {
    std::size_t pos = 0;
    while (pos <= key.size()) {
        const auto semi = key.find(';', pos);
        const std::string kv = key.substr(
            pos, semi == std::string::npos ? std::string::npos : semi - pos);
        const auto eq = kv.find('=');
        if (eq != std::string::npos && kv.substr(0, eq) == wanted)
            return kv.substr(eq + 1);
        if (semi == std::string::npos) break;
        pos = semi + 1;
    }
    return {};
}

void bedFaceUV(BlockModelElementFace& face, float u0, float v0,
               float u1, float v1) {
    // Entity textures are 64x64. Authored v is top-origin; our faces store
    // bottom-up normalized UVs (same flip as model JSON loading).
    face.u0 = u0 / 64.0f;
    face.u1 = u1 / 64.0f;
    face.v0 = 1.0f - v1 / 64.0f;
    face.v1 = 1.0f - v0 / 64.0f;
}

// UV layout mirrors Java's Cuboid/ModelPart box mapping: the top/bottom
// faces sample the X-by-Z skin rect, sides sample Z-by-Y or X-by-Y.
void appendBedCuboid(BlockModelTextures& out, float a0, float a1,
                     float b0, float b1, float y0, float y1,
                     const std::string& facing, float base,
                     float texU, float texV, float sizeX, float sizeY,
                     float sizeZ, const std::string& texture,
                     bool flipHeadUV, float lengthScale = 1.0f) {
    float alo = std::min(a0, a1) * lengthScale;
    float ahi = std::max(a0, a1) * lengthScale;
    const float blo = std::min(b0, b1), bhi = std::max(b0, b1);
    BlockModelElement e;
    e.y0 = y0;
    e.y1 = y1;
    const bool alongX = facing == "east" || facing == "west";
    if (alongX) {
        const float x0 = facing == "east" ? base + alo : base + 1.0f - ahi;
        const float x1 = facing == "east" ? base + ahi : base + 1.0f - alo;
        e.x0 = x0; e.x1 = x1; e.z0 = blo; e.z1 = bhi;
    } else {
        e.x0 = blo; e.x1 = bhi;
        const float z0 = facing == "south" ? base + alo : base + 1.0f - ahi;
        const float z1 = facing == "south" ? base + ahi : base + 1.0f - alo;
        e.z0 = z0; e.z1 = z1;
    }

    const float U = texU, V = texV, X = sizeX, Y = sizeY, Z = sizeZ;
    auto setFace = [&](int dir, float u0, float v0, float u1, float v1) {
        BlockModelElementFace f;
        f.texture = texture;
        bedFaceUV(f, u0, v0, u1, v1);
        e.faces[dir] = f;
    };
    setFace(0, U + Z + X, V,       U + Z + 2.0f * X, V + Z);       // up
    setFace(1, U + Z,     V,       U + Z + X,       V + Z);       // down
    setFace(2, U,         V + Z,   U + Z,           V + Z + Y);   // west
    setFace(3, U + Z + X, V + Z,   U + Z + X + Z,   V + Z + Y);   // east
    setFace(4, U + Z,     V + Z,   U + Z + X,       V + Z + Y);   // north
    setFace(5, U + Z + X + Z, V + Z, U + Z + X + Z + X, V + Z + Y); // south
    if (flipHeadUV && e.faces[0]) {
        // The pillow is authored toward +a. For facings whose head points
        // toward -x/-z, mirror the top-face UV so it still lands on the
        // head end of the half.
        const bool mirrorU = facing == "west";
        const bool mirrorV = facing == "north";
        auto& f = *e.faces[0];
        if (mirrorU) std::swap(f.u0, f.u1);
        if (mirrorV) std::swap(f.v0, f.v1);
    }
    out.elements.push_back(std::move(e));
}

// The bed mattress is Java's 16x16x6 cuboid, but the renderer's rotateX(90)
// makes the cuboid's Z axis (thickness) vertical and its X/Y axes the two
// 16px horizontal directions. The sleeping surface is therefore the cuboid's
// zMin face (u=6..22, v=V+6..V+22), not the yMax end cap the generic box UV
// table would produce. Side/end faces keep the matching Java Box strips.
void appendBedMattress(BlockModelTextures& out, const std::string& texture,
                       const std::string& facing, float base, float texV,
                       float lengthScale) {
    // Each bed half is a full block; only the sampled skin rows (head pillow
    // vs foot) and the leg corners differ by part. Geometry is authored
    // south-facing and the element rotation orients it, so the entity-skin
    // UVs stay glued to the correct head-ward end for every facing.
    const float y0 = 3.0f / 16.0f, y1 = 9.0f / 16.0f;
    const float alo = 0.0f, ahi = 1.0f * lengthScale;
    const float blo = 0.0f, bhi = 1.0f;

    BlockModelElement e;
    e.y0 = y0;
    e.y1 = y1;
    e.x0 = blo; e.x1 = bhi;
    e.z0 = base + alo; e.z1 = base + ahi;

    const float V = texV;
    auto setFace = [&](int dir, float u0, float v0, float u1, float v1) {
        BlockModelElementFace f;
        f.texture = texture;
        bedFaceUV(f, u0, v0, u1, v1);
        e.faces[dir] = f;
    };
    // Sleeping surface (cuboid zMin) and underside (zMax): 16x16 skin rects.
    setFace(0, 6.0f,  V + 6.0f,  22.0f, V + 22.0f);  // up
    setFace(1, 28.0f, V + 6.0f,  44.0f, V + 22.0f);  // down
    // Foot-ward end cap (cuboid yMin, north/-z) and head-ward end cap
    // (yMax, south/+z): 16x6 strips.
    setFace(4, 6.0f,  V,       22.0f, V + 6.0f);
    setFace(5, 22.0f, V,       38.0f, V + 6.0f);
    // Long sides (cuboid xMin/xMax): 6x16 wood strips on west/east.
    setFace(2, 0.0f,  V + 6.0f, 6.0f,  V + 22.0f);  // west
    setFace(3, 22.0f, V + 6.0f, 28.0f, V + 22.0f);  // east
    // Orient the south-authored mattress to the block's facing. The chunk
    // mesher rotates element corners while keeping per-corner UVs, so the
    // pillow stays on the head-ward end for north/east/west too.
    const float angle = facing == "east" ? 90.0f
                     : facing == "north" ? 180.0f
                     : facing == "west" ? 270.0f : 0.0f;
    if (angle != 0.0f) {
        e.rotAxis = 1;
        e.rotAngleDeg = angle;
        e.rotOrigin[0] = 0.5f; e.rotOrigin[1] = 0.5f; e.rotOrigin[2] = 0.5f;
    }
    out.elements.push_back(std::move(e));
}

void appendBedHalf(BlockModelTextures& out, const std::string& texture,
                   const std::string& facing, const std::string& part,
                   float base, float lengthScale = 1.0f) {
    const bool head = part == "head";
    const float leg = 3.0f / 16.0f;
    const float inset = 13.0f / 16.0f;

    // Mattress: Java's 16x16x6 bed cuboid. Head half samples the pillow
    // rows at v=0; foot half samples v=22 of the same 64px entity skin.
    appendBedMattress(out, texture, facing, base, head ? 0.0f : 22.0f,
                      lengthScale);

    // Two 3px legs per half on the outer corners. Foot legs use skin rows
    // 0/12; head legs use rows 6/18 (Java BedEntityModel leg order).
    const float a0 = head ? inset : 0.0f;
    const float a1 = head ? 1.0f : leg;
    const float vLow = head ? 6.0f : 0.0f;
    const float vHigh = head ? 18.0f : 12.0f;
    for (const float b : {0.0f, inset}) {
        appendBedCuboid(out, a0, a1, b, b + leg, 0.0f, leg,
                        facing, base, 50.0f, b == 0.0f ? vLow : vHigh,
                        3.0f, 3.0f, 3.0f, texture, false, lengthScale);
    }
}

// Beds have no block model in the assets (Java renders them through a
// block-entity renderer). Build geometry from the 64x64 entity skin used by
// BedBlockEntityRenderer: mattress rows plus the four corner legs.
BlockModelTextures bedModelFor(const std::string& namespacedName,
                               const std::string& canonicalStateKey) {
    const std::string color = bedColorName(namespacedName);
    const std::string texture =
        "minecraft/textures/entity/bed/" + color + ".png";
    const std::string facing = bedStateValue(canonicalStateKey, "facing");
    const std::string part = bedStateValue(canonicalStateKey, "part");

    BlockModelTextures out;
    out.resolved = true;
    out.uniform = true;
    out.primary = texture;
    for (int i = 0; i < 6; ++i) out.faces[i] = texture;

    if (canonicalStateKey.empty()) {
        // Inventory/held item: emit the complete bed as one 2:1 footprint.
        // Java's builtin/entity bed is two block-lengths long; we keep that
        // aspect by compressing each half to half a block along z and
        // halving the width around the centre, so the icon reads as a bed
        // instead of two square blocks.
        appendBedHalf(out, texture, "south", "foot", 0.0f, 0.5f);
        appendBedHalf(out, texture, "south", "head", 0.5f, 0.5f);
        for (auto& element : out.elements) {
            element.x0 = 0.25f + element.x0 * 0.5f;
            element.x1 = 0.25f + element.x1 * 0.5f;
        }
    } else {
        appendBedHalf(out, texture,
                      facing.empty() ? "south" : facing,
                      part.empty() ? "foot" : part, 0.0f);
    }
    return out;
}

} // namespace

void BlockModelResolver::initialize(const std::filesystem::path& assetRoot) {
    std::lock_guard<std::recursive_mutex> lock(g_mutex);
    if (g_assetRoot == assetRoot) return;
    g_assetRoot = assetRoot;
    g_cache.clear();
    g_stateCache.clear();
    g_modelCache.clear();
}

const BlockModelTextures& BlockModelResolver::forBlock(const std::string& namespacedName) {
    std::lock_guard<std::recursive_mutex> lock(g_mutex);
    if (const auto it = g_cache.find(namespacedName); it != g_cache.end()) return it->second;
    BlockModelTextures entry;
    if (!g_assetRoot.empty()) {
        entry = nameIsBed(namespacedName)
                    ? bedModelFor(namespacedName, "")
                    : resolveBlock(namespacedName);
    }
    return g_cache.emplace(namespacedName, std::move(entry)).first->second;
}

const BlockModelTextures& BlockModelResolver::forBlockState(
    const std::string& namespacedName, const std::string& canonicalStateKey) {
    std::lock_guard<std::recursive_mutex> lock(g_mutex);
    if (canonicalStateKey.empty()) return forBlock(namespacedName);
    const std::string cacheKey = namespacedName + "|" + canonicalStateKey;
    if (const auto it = g_stateCache.find(cacheKey); it != g_stateCache.end())
        return it->second;
    BlockModelTextures entry;
    if (!g_assetRoot.empty()) {
        entry = nameIsBed(namespacedName)
                    ? bedModelFor(namespacedName, canonicalStateKey)
                    : resolveBlock(namespacedName, canonicalStateKey);
    }
    return g_stateCache.emplace(cacheKey, std::move(entry)).first->second;
}

} // namespace render
