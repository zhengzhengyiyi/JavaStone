#include "render/EntityModel.h"

#include "util/text/JsonValue.h"

#include <cmath>
#include <fstream>
#include <sstream>
#include <utility>

namespace Render {
namespace {

EntityModelPart part(float minX, float minY, float minZ,
                     float maxX, float maxY, float maxZ,
                     int u, int v, int w, int h, int d, int texture = 0,
                     float legPhase = -1.0f,
                     float pivotX = 0.0f, float pivotY = 0.0f, float pivotZ = 0.0f,
                     float rotX = 0.0f, float rotY = 0.0f, float rotZ = 0.0f) {
    EntityModelPart p;
    p.minX = minX; p.minY = minY; p.minZ = minZ;
    p.maxX = maxX; p.maxY = maxY; p.maxZ = maxZ;
    p.u = u; p.v = v; p.w = w; p.h = h; p.d = d;
    p.texture = texture;
    p.legPhase = legPhase;
    p.pivotX = pivotX; p.pivotY = pivotY; p.pivotZ = pivotZ;
    p.rotX = rotX; p.rotY = rotY; p.rotZ = rotZ;
    return p;
}

void add(EntityModel& model, float minX, float minY, float minZ,
         float maxX, float maxY, float maxZ, int u, int v,
         int w, int h, int d, int texture = 0,
         float legPhase = -1.0f,
         float pivotX = 0.0f, float pivotY = 0.0f, float pivotZ = 0.0f,
         float rotX = 0.0f, float rotY = 0.0f, float rotZ = 0.0f) {
    if (model.partsByTexture.size() <= static_cast<std::size_t>(texture)) {
        model.partsByTexture.resize(static_cast<std::size_t>(texture) + 1);
    }
    model.partsByTexture[texture].push_back(
        part(minX, minY, minZ, maxX, maxY, maxZ, u, v, w, h, d,
             texture, legPhase, pivotX, pivotY, pivotZ, rotX, rotY, rotZ));
}

// Diagonal leg pairs swing together (trot gait): front-left with
// back-right, front-right with back-left.
float legPhaseFor(double lx, double lz) {
    return ((lx > 0.0) == (lz > 0.0)) ? 0.0f : static_cast<float>(M_PI);
}

void finish(EntityModel& model) {
    model.partsByTexture.resize(model.textures.size());
}

// Java's VillagerResemblingModel.setAngles poses the whole arms part
// every frame: pivotY=3, pivotZ=-1 (px), pitch=-0.75 rad. That swings
// the crossed forearms out from inside the robe. Our flat part list
// cannot group-rotate, so the pose is baked onto the three arm cuboids
// (identified by texture offset) here: absolute box coords in our
// space, pivot (0,3,-1)px -> (0,1.3125,0.0625), pitch -> rotX -42.9718.
void poseVillagerArms(EntityModel& model) {
    for (auto& parts : model.partsByTexture) {
        for (auto& p : parts) {
            // Head-roll emote channel (Java sayNo headRollingTimeLeft):
            // legPhase >= 90 marks head geometry; the shader applies the
            // roll/pitch driven by the per-instance emote timer. Head
            // cuboids are the only parts above y=1.4 (head, overlay,
            // nose); pivot sits at the neck like Java's head pivot.
            if (p.minY >= 1.4f && p.legPhase < 0.0f) {
                p.legPhase = 100.0f;
                p.pivotX = 0.0f; p.pivotY = 1.4375f; p.pivotZ = 0.0f;
            }
            const bool sleeve = p.u == 44 && p.v == 22;
            const bool crossed = p.u == 40 && p.v == 38;
            if (!sleeve && !crossed) continue;
            p.pivotX = 0.0f; p.pivotY = 1.3125f; p.pivotZ = 0.0625f;
            p.rotX = -42.9718f;
            if (crossed) {
                p.minX = -0.25f; p.minY = 0.9375f; p.minZ = -0.0625f;
                p.maxX = 0.25f;  p.maxY = 1.1875f; p.maxZ = 0.1875f;
            } else if (p.minX < 0.0f) {
                p.minX = -0.5f; p.minY = 0.8125f; p.minZ = -0.0625f;
                p.maxX = -0.25f; p.maxY = 1.4375f; p.maxZ = 0.1875f;
            } else {
                p.minX = 0.25f; p.minY = 0.8125f; p.minZ = -0.0625f;
                p.maxX = 0.5f;  p.maxY = 1.4375f; p.maxZ = 0.1875f;
            }
        }
    }
}

} // namespace

std::filesystem::path EntityModels::assetRoot_;
std::unordered_map<std::string, EntityModel> EntityModels::cache_;

void EntityModels::initialize(const std::filesystem::path& assetRoot) {
    assetRoot_ = assetRoot;
    cache_.clear();
}

const EntityModel* EntityModels::forModelId(std::string_view modelId) {
    const std::string key(modelId);
    if (const auto it = cache_.find(key); it != cache_.end()) {
        return it->second.id.empty() ? nullptr : &it->second;
    }

    // 1. JSON override: assets/minecraft/entities/<name>.json
    std::string name = key;
    const auto colon = name.find(':');
    if (colon != std::string::npos) name = name.substr(colon + 1);
    EntityModel loaded;
    if (loadJson(name, loaded)) {
        auto [it, inserted] = cache_.emplace(key, std::move(loaded));
        (void)inserted;
        return &it->second;
    }
    // 2. Built-in procedural model.
    if (const EntityModel* builtinModel = builtin(key)) {
        auto [it, inserted] = cache_.emplace(key, *builtinModel);
        (void)inserted;
        return &it->second;
    }
    // Negative-cache misses too so unknown ids don't re-hit the disk.
    cache_.emplace(key, EntityModel{});
    return nullptr;
}

const EntityModel* EntityModels::forModelIdWithTexture(
    std::string_view modelId, const std::string& texturePath) {
    const std::string key = std::string(modelId) + "|" + texturePath;
    if (const auto it = cache_.find(key); it != cache_.end()) {
        return it->second.id.empty() ? nullptr : &it->second;
    }
    const EntityModel* base = forModelId(modelId);
    if (!base) {
        cache_.emplace(key, EntityModel{});
        return nullptr;
    }
    EntityModel variant = *base;
    variant.id = key;
    if (!variant.textures.empty()) variant.textures[0] = texturePath;
    auto [it, inserted] = cache_.emplace(key, std::move(variant));
    (void)inserted;
    return &it->second;
}

bool EntityModels::loadJson(const std::string& name, EntityModel& out) {
    if (assetRoot_.empty()) return false;
    const auto path = assetRoot_ / "minecraft" / "entities" / (name + ".json");
    std::ifstream in(path);
    if (!in) return false;
    std::stringstream buffer;
    buffer << in.rdbuf();
    Texts::JsonValue root;
    try {
        root = Texts::JsonValue::parse(buffer.str());
    } catch (...) {
        return false;
    }
    if (!root.isObject()) return false;

    EntityModel model;
    model.id = name;
    if (root.contains("textureWidth"))  model.textureWidth  = static_cast<int>(root.at("textureWidth").asNumber());
    if (root.contains("textureHeight")) model.textureHeight = static_cast<int>(root.at("textureHeight").asNumber());
    if (root.contains("boundsRadius"))  model.boundsRadius  = static_cast<float>(root.at("boundsRadius").asNumber());
    if (root.contains("textures") && root.at("textures").isArray()) {
        for (const auto& tex : root.at("textures").asArray()) {
            if (tex.isString()) model.textures.push_back(tex.asString());
        }
    }
    if (model.textures.empty() || !root.contains("parts") || !root.at("parts").isArray()) {
        return false;
    }
    model.partsByTexture.resize(model.textures.size());
    for (const auto& entry : root.at("parts").asArray()) {
        if (!entry.isObject()) continue;
        auto num = [&](const char* key, double fallback) -> double {
            return entry.contains(key) ? entry.at(key).asNumber() : fallback;
        };
        auto vec = [&](const char* key) -> std::vector<double> {
            std::vector<double> values;
            if (entry.contains(key) && entry.at(key).isArray()) {
                for (const auto& v : entry.at(key).asArray()) values.push_back(v.asNumber());
            }
            return values;
        };
        const auto box = vec("box");
        const auto uv = vec("uv");
        if (box.size() < 6 || uv.size() < 5) continue;
        EntityModelPart p;
        p.minX = static_cast<float>(box[0]); p.minY = static_cast<float>(box[1]); p.minZ = static_cast<float>(box[2]);
        p.maxX = static_cast<float>(box[3]); p.maxY = static_cast<float>(box[4]); p.maxZ = static_cast<float>(box[5]);
        p.u = static_cast<int>(uv[0]); p.v = static_cast<int>(uv[1]);
        p.w = static_cast<int>(uv[2]); p.h = static_cast<int>(uv[3]); p.d = static_cast<int>(uv[4]);
        p.texture = static_cast<int>(num("tex", 0));
        p.legPhase = static_cast<float>(num("swing", -1.0));
        const auto pivot = vec("pivot");
        if (pivot.size() >= 3) {
            p.pivotX = static_cast<float>(pivot[0]);
            p.pivotY = static_cast<float>(pivot[1]);
            p.pivotZ = static_cast<float>(pivot[2]);
        }
        const auto rot = vec("rot");
        if (rot.size() >= 3) {
            p.rotX = static_cast<float>(rot[0]);
            p.rotY = static_cast<float>(rot[1]);
            p.rotZ = static_cast<float>(rot[2]);
        }
        if (p.texture < 0 || p.texture >= static_cast<int>(model.textures.size())) p.texture = 0;
        model.partsByTexture[p.texture].push_back(p);
    }
    if (name == "villager") poseVillagerArms(model);
    out = std::move(model);
    return true;
}

EntityModel EntityModels::zombieModel() {
    EntityModel m;
    m.id = "minecraft:zombie";
    m.textures = {"minecraft/textures/entity/zombie/zombie.png"};
    m.textureWidth = 64;
    m.textureHeight = 64;
    m.boundsRadius = 0.7f;
    add(m, -0.25, 1.5, -0.25, 0.25, 2.0, 0.25, 0, 0, 8, 8, 8, 0, -1.0f, 0.0f, 1.5f, 0.0f);
    add(m, -0.28125, 1.46875, -0.28125, 0.28125, 2.03125, 0.28125, 32, 0, 9, 9, 9, 0, -1.0f, 0.0f, 1.5f, 0.0f);
    add(m, -0.25, 0.75, -0.125, 0.25, 1.5, 0.125, 16, 16, 8, 12, 4, 0, -1.0f, 0.0f, 1.5f, 0.0f);
    add(m, 0.25, 0.75, -0.125, 0.5, 1.5, 0.125, 40, 16, 4, 12, 4, 0, 3.141593f, 0.3125f, 1.375f, 0.0f);
    add(m, -0.5, 0.75, -0.125, -0.25, 1.5, 0.125, 40, 16, 4, 12, 4, 0, 0.000000f, -0.3125f, 1.375f, 0.0f);
    add(m, -0.00625, 0.0, -0.125, 0.24375, 0.75, 0.125, 0, 16, 4, 12, 4, 0, 0.000000f, 0.11875f, 0.75f, 0.0f);
    add(m, -0.24375, 0.0, -0.125, 0.00625, 0.75, 0.125, 0, 16, 4, 12, 4, 0, 3.141593f, -0.11875f, 0.75f, 0.0f);
    finish(m);
    return m;
}

EntityModel EntityModels::huskModel() {
    EntityModel m;
    m.id = "minecraft:husk";
    m.textures = {"minecraft/textures/entity/zombie/husk.png"};
    m.textureWidth = 64;
    m.textureHeight = 64;
    m.boundsRadius = 0.7f;
    add(m, -0.25, 1.5, -0.25, 0.25, 2.0, 0.25, 0, 0, 8, 8, 8, 0, -1.0f, 0.0f, 1.5f, 0.0f);
    add(m, -0.28125, 1.46875, -0.28125, 0.28125, 2.03125, 0.28125, 32, 0, 9, 9, 9, 0, -1.0f, 0.0f, 1.5f, 0.0f);
    add(m, -0.25, 0.75, -0.125, 0.25, 1.5, 0.125, 16, 16, 8, 12, 4, 0, -1.0f, 0.0f, 1.5f, 0.0f);
    add(m, 0.25, 0.75, -0.125, 0.5, 1.5, 0.125, 40, 16, 4, 12, 4, 0, 3.141593f, 0.3125f, 1.375f, 0.0f);
    add(m, -0.5, 0.75, -0.125, -0.25, 1.5, 0.125, 40, 16, 4, 12, 4, 0, 0.000000f, -0.3125f, 1.375f, 0.0f);
    add(m, -0.00625, 0.0, -0.125, 0.24375, 0.75, 0.125, 0, 16, 4, 12, 4, 0, 0.000000f, 0.11875f, 0.75f, 0.0f);
    add(m, -0.24375, 0.0, -0.125, 0.00625, 0.75, 0.125, 0, 16, 4, 12, 4, 0, 3.141593f, -0.11875f, 0.75f, 0.0f);
    finish(m);
    return m;
}

EntityModel EntityModels::drownedModel() {
    EntityModel m;
    m.id = "minecraft:drowned";
    m.textures = {"minecraft/textures/entity/zombie/drowned.png", "minecraft/textures/entity/zombie/drowned_outer_layer.png"};
    m.textureWidth = 64;
    m.textureHeight = 64;
    m.boundsRadius = 0.7f;
    add(m, -0.25, 1.5, -0.25, 0.25, 2.0, 0.25, 0, 0, 8, 8, 8, 0, -1.0f, 0.0f, 1.5f, 0.0f);
    add(m, -0.28125, 1.46875, -0.28125, 0.28125, 2.03125, 0.28125, 32, 0, 9, 9, 9, 0, -1.0f, 0.0f, 1.5f, 0.0f);
    add(m, -0.25, 0.75, -0.125, 0.25, 1.5, 0.125, 16, 16, 8, 12, 4, 0, -1.0f, 0.0f, 1.5f, 0.0f);
    add(m, 0.25, 0.75, -0.125, 0.5, 1.5, 0.125, 40, 16, 4, 12, 4, 0, 3.141593f, 0.3125f, 1.375f, 0.0f);
    add(m, -0.5, 0.75, -0.125, -0.25, 1.5, 0.125, 40, 16, 4, 12, 4, 0, 0.000000f, -0.3125f, 1.375f, 0.0f);
    add(m, -0.00625, 0.0, -0.125, 0.24375, 0.75, 0.125, 0, 16, 4, 12, 4, 0, 0.000000f, 0.11875f, 0.75f, 0.0f);
    add(m, -0.24375, 0.0, -0.125, 0.00625, 0.75, 0.125, 0, 16, 4, 12, 4, 0, 3.141593f, -0.11875f, 0.75f, 0.0f);
    finish(m);
    return m;
}

EntityModel EntityModels::skeletonModel() {
    EntityModel m;
    m.id = "minecraft:skeleton";
    m.textures = {"minecraft/textures/entity/skeleton/skeleton.png"};
    m.textureWidth = 64;
    m.textureHeight = 32;
    m.boundsRadius = 0.6f;
    add(m, -0.25, 1.5, -0.25, 0.25, 2.0, 0.25, 0, 0, 8, 8, 8, 0, -1.0f, 0.0f, 1.5f, 0.0f);
    add(m, -0.28125, 1.46875, -0.28125, 0.28125, 2.03125, 0.28125, 32, 0, 9, 9, 9, 0, -1.0f, 0.0f, 1.5f, 0.0f);
    add(m, -0.25, 0.75, -0.125, 0.25, 1.5, 0.125, 16, 16, 8, 12, 4, 0, -1.0f, 0.0f, 1.5f, 0.0f);
    add(m, 0.25, 0.75, -0.0625, 0.375, 1.5, 0.0625, 40, 16, 2, 12, 2, 0, 3.141593f, 0.3125f, 1.375f, 0.0f);
    add(m, -0.375, 0.75, -0.0625, -0.25, 1.5, 0.0625, 40, 16, 2, 12, 2, 0, 0.000000f, -0.3125f, 1.375f, 0.0f);
    add(m, 0.0625, 0.0, -0.0625, 0.1875, 0.75, 0.0625, 0, 16, 2, 12, 2, 0, 0.000000f, 0.125f, 0.75f, 0.0f);
    add(m, -0.1875, 0.0, -0.0625, -0.0625, 0.75, 0.0625, 0, 16, 2, 12, 2, 0, 3.141593f, -0.125f, 0.75f, 0.0f);
    finish(m);
    return m;
}

EntityModel EntityModels::witherSkeletonModel() {
    EntityModel m;
    m.id = "minecraft:wither_skeleton";
    m.textures = {"minecraft/textures/entity/skeleton/wither_skeleton.png"};
    m.textureWidth = 64;
    m.textureHeight = 32;
    m.boundsRadius = 0.6f;
    add(m, -0.25, 1.5, -0.25, 0.25, 2.0, 0.25, 0, 0, 8, 8, 8, 0, -1.0f, 0.0f, 1.5f, 0.0f);
    add(m, -0.28125, 1.46875, -0.28125, 0.28125, 2.03125, 0.28125, 32, 0, 9, 9, 9, 0, -1.0f, 0.0f, 1.5f, 0.0f);
    add(m, -0.25, 0.75, -0.125, 0.25, 1.5, 0.125, 16, 16, 8, 12, 4, 0, -1.0f, 0.0f, 1.5f, 0.0f);
    add(m, 0.25, 0.75, -0.0625, 0.375, 1.5, 0.0625, 40, 16, 2, 12, 2, 0, 3.141593f, 0.3125f, 1.375f, 0.0f);
    add(m, -0.375, 0.75, -0.0625, -0.25, 1.5, 0.0625, 40, 16, 2, 12, 2, 0, 0.000000f, -0.3125f, 1.375f, 0.0f);
    add(m, 0.0625, 0.0, -0.0625, 0.1875, 0.75, 0.0625, 0, 16, 2, 12, 2, 0, 0.000000f, 0.125f, 0.75f, 0.0f);
    add(m, -0.1875, 0.0, -0.0625, -0.0625, 0.75, 0.0625, 0, 16, 2, 12, 2, 0, 3.141593f, -0.125f, 0.75f, 0.0f);
    finish(m);
    return m;
}

EntityModel EntityModels::strayModel() {
    EntityModel m;
    m.id = "minecraft:stray";
    m.textures = {"minecraft/textures/entity/skeleton/stray.png", "minecraft/textures/entity/skeleton/stray_overlay.png"};
    m.textureWidth = 64;
    m.textureHeight = 32;
    m.boundsRadius = 0.6f;
    add(m, -0.25, 1.5, -0.25, 0.25, 2.0, 0.25, 0, 0, 8, 8, 8, 0, -1.0f, 0.0f, 1.5f, 0.0f);
    add(m, -0.28125, 1.46875, -0.28125, 0.28125, 2.03125, 0.28125, 32, 0, 9, 9, 9, 0, -1.0f, 0.0f, 1.5f, 0.0f);
    add(m, -0.25, 0.75, -0.125, 0.25, 1.5, 0.125, 16, 16, 8, 12, 4, 0, -1.0f, 0.0f, 1.5f, 0.0f);
    add(m, 0.25, 0.75, -0.0625, 0.375, 1.5, 0.0625, 40, 16, 2, 12, 2, 0, 3.141593f, 0.3125f, 1.375f, 0.0f);
    add(m, -0.375, 0.75, -0.0625, -0.25, 1.5, 0.0625, 40, 16, 2, 12, 2, 0, 0.000000f, -0.3125f, 1.375f, 0.0f);
    add(m, 0.0625, 0.0, -0.0625, 0.1875, 0.75, 0.0625, 0, 16, 2, 12, 2, 0, 0.000000f, 0.125f, 0.75f, 0.0f);
    add(m, -0.1875, 0.0, -0.0625, -0.0625, 0.75, 0.0625, 0, 16, 2, 12, 2, 0, 3.141593f, -0.125f, 0.75f, 0.0f);
    add(m, -0.275, 1.475, -0.275, 0.275, 2.025, 0.275, 0, 0, 9, 9, 9, 1, -1.0f, 0.0f, 1.5f, 0.0f);
    add(m, -0.275, 1.475, -0.275, 0.275, 2.025, 0.275, 32, 0, 9, 9, 9, 1, -1.0f, 0.0f, 1.5f, 0.0f);
    add(m, -0.275, 0.725, -0.15, 0.275, 1.525, 0.15, 16, 16, 9, 13, 5, 1, -1.0f, 0.0f, 1.5f, 0.0f);
    add(m, 0.225, 0.725, -0.0875, 0.4, 1.525, 0.0875, 40, 16, 3, 13, 3, 1, 3.141593f, 0.3125f, 1.375f, 0.0f);
    add(m, -0.4, 0.725, -0.0875, -0.225, 1.525, 0.0875, 40, 16, 3, 13, 3, 1, 0.000000f, -0.3125f, 1.375f, 0.0f);
    add(m, 0.0375, -0.025, -0.0875, 0.2125, 0.775, 0.0875, 0, 16, 3, 13, 3, 1, 0.000000f, 0.125f, 0.75f, 0.0f);
    add(m, -0.2125, -0.025, -0.0875, -0.0375, 0.775, 0.0875, 0, 16, 3, 13, 3, 1, 3.141593f, -0.125f, 0.75f, 0.0f);
    finish(m);
    return m;
}

EntityModel EntityModels::pillagerModel() {
    EntityModel m;
    m.id = "minecraft:pillager";
    m.textures = {"minecraft/textures/entity/illager/pillager.png"};
    m.textureWidth = 64;
    m.textureHeight = 64;
    m.boundsRadius = 0.8f;
    add(m, -0.25, 1.5, -0.25, 0.25, 2.125, 0.25, 0, 0, 8, 10, 8, 0, -1.0f, 0.0f, 1.5f, 0.0f);
    add(m, -0.28125, 1.34375, -0.28125, 0.28125, 2.15625, 0.28125, 32, 0, 9, 13, 9, 0, -1.0f, 0.0f, 1.5f, 0.0f);
    add(m, -0.0625, 1.4375, 0.25, 0.0625, 1.6875, 0.375, 24, 0, 2, 4, 2, 0, -1.0f, 0.0f, 1.625f, 0.0f);
    add(m, -0.25, 0.75, -0.1875, 0.25, 1.5, 0.1875, 16, 20, 8, 12, 6, 0, -1.0f, 0.0f, 1.5f, 0.0f);
    add(m, -0.28125, 0.34375, -0.21875, 0.28125, 1.53125, 0.21875, 0, 38, 9, 19, 7, 0, -1.0f, 0.0f, 1.5f, 0.0f);
    add(m, 0.25, 1.0, -0.125, 0.5, 1.5, 0.125, 44, 22, 4, 8, 4, 0, -1.0f, 0.0f, 1.375f, 0.0f);
    add(m, -0.5, 1.0, -0.125, -0.25, 1.5, 0.125, 44, 22, 4, 8, 4, 0, -1.0f, 0.0f, 1.375f, 0.0f);
    add(m, -0.25, 1.0, -0.125, 0.25, 1.25, 0.125, 40, 38, 8, 4, 4, 0, -1.0f, 0.0f, 1.375f, 0.0f);
    add(m, 0.25, 0.625, -0.125, 0.5, 1.375, 0.125, 40, 46, 4, 12, 4, 0, 3.141593f, 0.3125f, 1.25f, 0.0f);
    add(m, -0.5, 0.625, -0.125, -0.25, 1.375, 0.125, 40, 46, 4, 12, 4, 0, 0.000000f, -0.3125f, 1.25f, 0.0f);
    add(m, -0.0, 0.0, -0.125, 0.25, 0.75, 0.125, 0, 22, 4, 12, 4, 0, 0.000000f, 0.125f, 0.75f, 0.0f);
    add(m, -0.25, 0.0, -0.125, -0.0, 0.75, 0.125, 0, 22, 4, 12, 4, 0, 3.141593f, -0.125f, 0.75f, 0.0f);
    finish(m);
    return m;
}

EntityModel EntityModels::vindicatorModel() {
    EntityModel m;
    m.id = "minecraft:vindicator";
    m.textures = {"minecraft/textures/entity/illager/vindicator.png"};
    m.textureWidth = 64;
    m.textureHeight = 64;
    m.boundsRadius = 0.8f;
    add(m, -0.25, 1.5, -0.25, 0.25, 2.125, 0.25, 0, 0, 8, 10, 8, 0, -1.0f, 0.0f, 1.5f, 0.0f);
    add(m, -0.28125, 1.34375, -0.28125, 0.28125, 2.15625, 0.28125, 32, 0, 9, 13, 9, 0, -1.0f, 0.0f, 1.5f, 0.0f);
    add(m, -0.0625, 1.4375, 0.25, 0.0625, 1.6875, 0.375, 24, 0, 2, 4, 2, 0, -1.0f, 0.0f, 1.625f, 0.0f);
    add(m, -0.25, 0.75, -0.1875, 0.25, 1.5, 0.1875, 16, 20, 8, 12, 6, 0, -1.0f, 0.0f, 1.5f, 0.0f);
    add(m, -0.28125, 0.34375, -0.21875, 0.28125, 1.53125, 0.21875, 0, 38, 9, 19, 7, 0, -1.0f, 0.0f, 1.5f, 0.0f);
    add(m, 0.25, 1.0, -0.125, 0.5, 1.5, 0.125, 44, 22, 4, 8, 4, 0, -1.0f, 0.0f, 1.375f, 0.0f);
    add(m, -0.5, 1.0, -0.125, -0.25, 1.5, 0.125, 44, 22, 4, 8, 4, 0, -1.0f, 0.0f, 1.375f, 0.0f);
    add(m, -0.25, 1.0, -0.125, 0.25, 1.25, 0.125, 40, 38, 8, 4, 4, 0, -1.0f, 0.0f, 1.375f, 0.0f);
    add(m, 0.25, 0.625, -0.125, 0.5, 1.375, 0.125, 40, 46, 4, 12, 4, 0, 3.141593f, 0.3125f, 1.25f, 0.0f);
    add(m, -0.5, 0.625, -0.125, -0.25, 1.375, 0.125, 40, 46, 4, 12, 4, 0, 0.000000f, -0.3125f, 1.25f, 0.0f);
    add(m, -0.0, 0.0, -0.125, 0.25, 0.75, 0.125, 0, 22, 4, 12, 4, 0, 0.000000f, 0.125f, 0.75f, 0.0f);
    add(m, -0.25, 0.0, -0.125, -0.0, 0.75, 0.125, 0, 22, 4, 12, 4, 0, 3.141593f, -0.125f, 0.75f, 0.0f);
    finish(m);
    return m;
}

EntityModel EntityModels::evokerModel() {
    EntityModel m;
    m.id = "minecraft:evoker";
    m.textures = {"minecraft/textures/entity/illager/evoker.png"};
    m.textureWidth = 64;
    m.textureHeight = 64;
    m.boundsRadius = 0.8f;
    add(m, -0.25, 1.5, -0.25, 0.25, 2.125, 0.25, 0, 0, 8, 10, 8, 0, -1.0f, 0.0f, 1.5f, 0.0f);
    add(m, -0.28125, 1.34375, -0.28125, 0.28125, 2.15625, 0.28125, 32, 0, 9, 13, 9, 0, -1.0f, 0.0f, 1.5f, 0.0f);
    add(m, -0.0625, 1.4375, 0.25, 0.0625, 1.6875, 0.375, 24, 0, 2, 4, 2, 0, -1.0f, 0.0f, 1.625f, 0.0f);
    add(m, -0.25, 0.75, -0.1875, 0.25, 1.5, 0.1875, 16, 20, 8, 12, 6, 0, -1.0f, 0.0f, 1.5f, 0.0f);
    add(m, -0.28125, 0.34375, -0.21875, 0.28125, 1.53125, 0.21875, 0, 38, 9, 19, 7, 0, -1.0f, 0.0f, 1.5f, 0.0f);
    add(m, 0.25, 1.0, -0.125, 0.5, 1.5, 0.125, 44, 22, 4, 8, 4, 0, -1.0f, 0.0f, 1.375f, 0.0f);
    add(m, -0.5, 1.0, -0.125, -0.25, 1.5, 0.125, 44, 22, 4, 8, 4, 0, -1.0f, 0.0f, 1.375f, 0.0f);
    add(m, -0.25, 1.0, -0.125, 0.25, 1.25, 0.125, 40, 38, 8, 4, 4, 0, -1.0f, 0.0f, 1.375f, 0.0f);
    add(m, 0.25, 0.625, -0.125, 0.5, 1.375, 0.125, 40, 46, 4, 12, 4, 0, 3.141593f, 0.3125f, 1.25f, 0.0f);
    add(m, -0.5, 0.625, -0.125, -0.25, 1.375, 0.125, 40, 46, 4, 12, 4, 0, 0.000000f, -0.3125f, 1.25f, 0.0f);
    add(m, -0.0, 0.0, -0.125, 0.25, 0.75, 0.125, 0, 22, 4, 12, 4, 0, 0.000000f, 0.125f, 0.75f, 0.0f);
    add(m, -0.25, 0.0, -0.125, -0.0, 0.75, 0.125, 0, 22, 4, 12, 4, 0, 3.141593f, -0.125f, 0.75f, 0.0f);
    finish(m);
    return m;
}

EntityModel EntityModels::illusionerModel() {
    EntityModel m;
    m.id = "minecraft:illusioner";
    m.textures = {"minecraft/textures/entity/illager/illusioner.png"};
    m.textureWidth = 64;
    m.textureHeight = 64;
    m.boundsRadius = 0.8f;
    add(m, -0.25, 1.5, -0.25, 0.25, 2.125, 0.25, 0, 0, 8, 10, 8, 0, -1.0f, 0.0f, 1.5f, 0.0f);
    add(m, -0.28125, 1.34375, -0.28125, 0.28125, 2.15625, 0.28125, 32, 0, 9, 13, 9, 0, -1.0f, 0.0f, 1.5f, 0.0f);
    add(m, -0.0625, 1.4375, 0.25, 0.0625, 1.6875, 0.375, 24, 0, 2, 4, 2, 0, -1.0f, 0.0f, 1.625f, 0.0f);
    add(m, -0.25, 0.75, -0.1875, 0.25, 1.5, 0.1875, 16, 20, 8, 12, 6, 0, -1.0f, 0.0f, 1.5f, 0.0f);
    add(m, -0.28125, 0.34375, -0.21875, 0.28125, 1.53125, 0.21875, 0, 38, 9, 19, 7, 0, -1.0f, 0.0f, 1.5f, 0.0f);
    add(m, 0.25, 1.0, -0.125, 0.5, 1.5, 0.125, 44, 22, 4, 8, 4, 0, -1.0f, 0.0f, 1.375f, 0.0f);
    add(m, -0.5, 1.0, -0.125, -0.25, 1.5, 0.125, 44, 22, 4, 8, 4, 0, -1.0f, 0.0f, 1.375f, 0.0f);
    add(m, -0.25, 1.0, -0.125, 0.25, 1.25, 0.125, 40, 38, 8, 4, 4, 0, -1.0f, 0.0f, 1.375f, 0.0f);
    add(m, 0.25, 0.625, -0.125, 0.5, 1.375, 0.125, 40, 46, 4, 12, 4, 0, 3.141593f, 0.3125f, 1.25f, 0.0f);
    add(m, -0.5, 0.625, -0.125, -0.25, 1.375, 0.125, 40, 46, 4, 12, 4, 0, 0.000000f, -0.3125f, 1.25f, 0.0f);
    add(m, -0.0, 0.0, -0.125, 0.25, 0.75, 0.125, 0, 22, 4, 12, 4, 0, 0.000000f, 0.125f, 0.75f, 0.0f);
    add(m, -0.25, 0.0, -0.125, -0.0, 0.75, 0.125, 0, 22, 4, 12, 4, 0, 3.141593f, -0.125f, 0.75f, 0.0f);
    finish(m);
    return m;
}

EntityModel EntityModels::vexModel() {
    EntityModel m;
    m.id = "minecraft:vex";
    m.textures = {"minecraft/textures/entity/illager/vex.png"};
    m.textureWidth = 64;
    m.textureHeight = 64;
    m.boundsRadius = 0.8f;
    add(m, -0.25, 1.5, -0.25, 0.25, 2.0, 0.25, 0, 0, 8, 8, 8, 0, -1.0f, 0.0f, 1.5f, 0.0f);
    add(m, -0.25, 0.75, -0.125, 0.25, 1.5, 0.125, 16, 16, 8, 12, 4, 0, -1.0f, 0.0f, 1.5f, 0.0f);
    add(m, 0.25, 0.75, -0.125, 0.5, 1.5, 0.125, 40, 16, 4, 12, 4, 0, -1.0f, 0.3125f, 1.375f, 0.0f);
    add(m, -0.5, 0.75, -0.125, -0.25, 1.5, 0.125, 40, 16, 4, 12, 4, 0, -1.0f, -0.3125f, 1.375f, 0.0f);
    add(m, -0.19375, 0.1875, -0.125, 0.18125, 0.8125, 0.125, 32, 0, 6, 10, 4, 0, 0.000000f, 0.11875f, 0.75f, 0.0f);
    add(m, -0.43125, 0.1875, -0.125, -0.05625, 0.8125, 0.125, 32, 0, 6, 10, 4, 0, 3.141593f, -0.11875f, 0.75f, 0.0f);
    add(m, -0.0, 0.75, -0.0625, 1.25, 1.5, -0.0, 0, 32, 20, 12, 1, 0, -1.0f, 0.0f, 1.5f, 0.0f);
    add(m, -1.25, 0.75, -0.0625, -0.0, 1.5, -0.0, 0, 32, 20, 12, 1, 0, -1.0f, 0.0f, 1.5f, 0.0f);
    finish(m);
    return m;
}

EntityModel EntityModels::ravagerModel() {
    EntityModel m;
    m.id = "minecraft:ravager";
    m.textures = {"minecraft/textures/entity/illager/ravager.png"};
    m.textureWidth = 128;
    m.textureHeight = 128;
    m.boundsRadius = 1.6f;
    add(m, -0.3125, 1.375, 0.09375, 0.3125, 2.0, 1.21875, 68, 73, 10, 10, 18, 0, -1.0f, 0.0f, 1.9375f, 0.09375f);
    add(m, -0.5, 0.5, 0.9375, 0.5, 1.75, 1.9375, 0, 0, 16, 20, 16, 0, -1.0f, 0.0f, 0.5f, 1.0625f);
    add(m, -0.125, 0.375, 1.9375, 0.125, 0.875, 2.1875, 0, 0, 4, 8, 4, 0, -1.0f, 0.0f, 0.5f, 1.0625f);
    add(m, 0.5, 2.375, 0.375, 0.625, 3.25, 0.625, 74, 55, 2, 14, 4, 0, -1.0f, 0.625f, 2.375f, 0.5f);
    add(m, -0.625, 2.375, 0.375, -0.5, 3.25, 0.625, 74, 55, 2, 14, 4, 0, -1.0f, -0.5f, 2.375f, 0.5f);
    add(m, -0.5, 1.4375, -0.125, 0.5, 1.625, 0.875, 0, 36, 16, 3, 16, 0, -1.0f, 0.0f, 1.625f, -0.125f);
    add(m, -0.4375, 1.0, -1.0625, 0.4375, 2.0625, 0.3125, 0, 55, 14, 16, 20, 0, -1.0f, 0.0f, 1.4375f, -0.125f);
    add(m, -0.375, 0.1875, -0.9375, 0.375, 1.0625, 0.3125, 0, 91, 12, 13, 18, 0, -1.0f, 0.0f, 1.4375f, -0.125f);
    add(m, 0.25, 0.0, -1.625, 0.75, 2.3125, -0.875, 96, 0, 8, 37, 8, 0, 3.141593f, 0.5f, 2.3125f, -1.125f);
    add(m, -0.75, 0.0, -1.625, -0.25, 2.3125, -0.875, 96, 0, 8, 37, 8, 0, 0.000000f, -0.5f, 2.3125f, -1.125f);
    add(m, 0.25, 0.0, -0.1875, 0.75, 2.3125, 0.5625, 64, 0, 8, 37, 8, 0, 0.000000f, 0.5f, 2.3125f, 0.3125f);
    add(m, -0.75, 0.0, -0.1875, -0.25, 2.3125, 0.5625, 64, 0, 8, 37, 8, 0, 3.141593f, -0.5f, 2.3125f, 0.3125f);
    finish(m);
    return m;
}

EntityModel EntityModels::creeperModel() {
    EntityModel m;
    m.id = "minecraft:creeper";
    m.textures = {"minecraft/textures/entity/creeper/creeper.png"};
    m.textureWidth = 64;
    m.textureHeight = 32;
    m.boundsRadius = 0.7f;
    add(m, -0.25, 1.125, -0.25, 0.25, 1.625, 0.25, 0, 0, 8, 8, 8, 0, -1.0f, 0.0f, 1.125f, 0.0f);
    add(m, -0.28125, 1.09375, -0.28125, 0.28125, 1.65625, 0.28125, 32, 0, 9, 9, 9, 0, -1.0f, 0.0f, 1.125f, 0.0f);
    add(m, -0.25, 0.375, -0.125, 0.25, 1.125, 0.125, 16, 16, 8, 12, 4, 0, -1.0f, 0.0f, 1.125f, 0.0f);
    add(m, -0.0, 0.0, -0.375, 0.25, 0.375, -0.125, 0, 16, 4, 6, 4, 0, 0.000000f, 0.125f, 0.375f, -0.25f);
    add(m, -0.25, 0.0, -0.375, -0.0, 0.375, -0.125, 0, 16, 4, 6, 4, 0, 3.141593f, -0.125f, 0.375f, -0.25f);
    add(m, -0.0, 0.0, 0.125, 0.25, 0.375, 0.375, 0, 16, 4, 6, 4, 0, 3.141593f, 0.125f, 0.375f, 0.25f);
    add(m, -0.25, 0.0, 0.125, -0.0, 0.375, 0.375, 0, 16, 4, 6, 4, 0, 0.000000f, -0.125f, 0.375f, 0.25f);
    finish(m);
    return m;
}

EntityModel EntityModels::spiderModel() {
    EntityModel m;
    m.id = "minecraft:spider";
    m.textures = {"minecraft/textures/entity/spider/spider.png"};
    m.textureWidth = 64;
    m.textureHeight = 32;
    m.boundsRadius = 1.2f;
    add(m, -0.1875, 0.0625, -0.1875, 0.1875, 0.4375, 0.1875, 0, 0, 6, 6, 6, 0, -1.0f, 0.0f, 0.25f, 0.0f);
    add(m, -0.25, 0.0, 0.1875, 0.25, 0.5, 0.6875, 32, 4, 8, 8, 8, 0, -1.0f, 0.0f, 0.25f, 0.1875f);
    add(m, -0.3125, 0.0, -0.9375, 0.3125, 0.5, -0.1875, 0, 12, 10, 8, 12, 0, -1.0f, 0.0f, 0.25f, -0.5625f);
    add(m, 0.1875, 0.1875, -0.1875, 1.1875, 0.3125, -0.0625, 18, 0, 16, 2, 2, 0, 0.000000f, 0.25f, 0.25f, -0.125f, 0.0000f, -20.0000f, -40.0000f);
    add(m, -1.1875, 0.1875, -0.1875, -0.1875, 0.3125, -0.0625, 18, 0, 16, 2, 2, 0, 3.141593f, -0.25f, 0.25f, -0.125f, 0.0000f, 20.0000f, 40.0000f);
    add(m, 0.1875, 0.1875, -0.125, 1.1875, 0.3125, -0.0, 18, 0, 16, 2, 2, 0, 3.141593f, 0.25f, 0.25f, -0.0625f, 0.0000f, -10.0000f, -30.0000f);
    add(m, -1.1875, 0.1875, -0.125, -0.1875, 0.3125, -0.0, 18, 0, 16, 2, 2, 0, 6.283185f, -0.25f, 0.25f, -0.0625f, 0.0000f, 10.0000f, 30.0000f);
    add(m, 0.1875, 0.1875, -0.0625, 1.1875, 0.3125, 0.0625, 18, 0, 16, 2, 2, 0, 1.570796f, 0.25f, 0.25f, 0.0f, 0.0000f, 10.0000f, -30.0000f);
    add(m, -1.1875, 0.1875, -0.0625, -0.1875, 0.3125, 0.0625, 18, 0, 16, 2, 2, 0, 4.712389f, -0.25f, 0.25f, 0.0f, 0.0000f, -10.0000f, 30.0000f);
    add(m, 0.1875, 0.1875, -0.0, 1.1875, 0.3125, 0.125, 18, 0, 16, 2, 2, 0, 4.712389f, 0.25f, 0.25f, 0.0625f, 0.0000f, 20.0000f, -40.0000f);
    add(m, -1.1875, 0.1875, -0.0, -0.1875, 0.3125, 0.125, 18, 0, 16, 2, 2, 0, 7.853982f, -0.25f, 0.25f, 0.0625f, 0.0000f, -20.0000f, 40.0000f);
    finish(m);
    return m;
}

EntityModel EntityModels::caveSpiderModel() {
    EntityModel m;
    m.id = "minecraft:cave_spider";
    m.textures = {"minecraft/textures/entity/spider/cave_spider.png"};
    m.textureWidth = 64;
    m.textureHeight = 32;
    m.boundsRadius = 0.8f;
    add(m, -0.1875, 0.0625, -0.1875, 0.1875, 0.4375, 0.1875, 0, 0, 6, 6, 6, 0, -1.0f, 0.0f, 0.25f, 0.0f);
    add(m, -0.25, 0.0, 0.1875, 0.25, 0.5, 0.6875, 32, 4, 8, 8, 8, 0, -1.0f, 0.0f, 0.25f, 0.1875f);
    add(m, -0.3125, 0.0, -0.9375, 0.3125, 0.5, -0.1875, 0, 12, 10, 8, 12, 0, -1.0f, 0.0f, 0.25f, -0.5625f);
    add(m, 0.1875, 0.1875, -0.1875, 1.1875, 0.3125, -0.0625, 18, 0, 16, 2, 2, 0, 0.000000f, 0.25f, 0.25f, -0.125f, 0.0000f, -20.0000f, -40.0000f);
    add(m, -1.1875, 0.1875, -0.1875, -0.1875, 0.3125, -0.0625, 18, 0, 16, 2, 2, 0, 3.141593f, -0.25f, 0.25f, -0.125f, 0.0000f, 20.0000f, 40.0000f);
    add(m, 0.1875, 0.1875, -0.125, 1.1875, 0.3125, -0.0, 18, 0, 16, 2, 2, 0, 3.141593f, 0.25f, 0.25f, -0.0625f, 0.0000f, -10.0000f, -30.0000f);
    add(m, -1.1875, 0.1875, -0.125, -0.1875, 0.3125, -0.0, 18, 0, 16, 2, 2, 0, 6.283185f, -0.25f, 0.25f, -0.0625f, 0.0000f, 10.0000f, 30.0000f);
    add(m, 0.1875, 0.1875, -0.0625, 1.1875, 0.3125, 0.0625, 18, 0, 16, 2, 2, 0, 1.570796f, 0.25f, 0.25f, 0.0f, 0.0000f, 10.0000f, -30.0000f);
    add(m, -1.1875, 0.1875, -0.0625, -0.1875, 0.3125, 0.0625, 18, 0, 16, 2, 2, 0, 4.712389f, -0.25f, 0.25f, 0.0f, 0.0000f, -10.0000f, 30.0000f);
    add(m, 0.1875, 0.1875, -0.0, 1.1875, 0.3125, 0.125, 18, 0, 16, 2, 2, 0, 4.712389f, 0.25f, 0.25f, 0.0625f, 0.0000f, 20.0000f, -40.0000f);
    add(m, -1.1875, 0.1875, -0.0, -0.1875, 0.3125, 0.125, 18, 0, 16, 2, 2, 0, 7.853982f, -0.25f, 0.25f, 0.0625f, 0.0000f, -20.0000f, 40.0000f);
    finish(m);
    return m;
}

EntityModel EntityModels::slimeModel() {
    EntityModel m;
    m.id = "minecraft:slime";
    m.textures = {"minecraft/textures/entity/slime/slime.png"};
    m.textureWidth = 64;
    m.textureHeight = 32;
    m.boundsRadius = 0.6f;
    add(m, -0.25, 0.0, -0.25, 0.25, 0.5, 0.25, 0, 0, 8, 8, 8, 0, -1.0f, 0.0f, 1.5f, 0.0f);
    add(m, 0.078125, 0.25, 0.09375, 0.203125, 0.375, 0.21875, 32, 0, 2, 2, 2, 0, -1.0f, 0.0f, 1.5f, 0.0f);
    add(m, -0.203125, 0.25, 0.09375, -0.078125, 0.375, 0.21875, 32, 4, 2, 2, 2, 0, -1.0f, 0.0f, 1.5f, 0.0f);
    add(m, -0.0625, 0.125, 0.15625, -0.0, 0.1875, 0.21875, 32, 8, 1, 1, 1, 0, -1.0f, 0.0f, 1.5f, 0.0f);
    finish(m);
    return m;
}

EntityModel EntityModels::magmaCubeModel() {
    EntityModel m;
    m.id = "minecraft:magma_cube";
    m.textures = {"minecraft/textures/entity/slime/magmacube.png"};
    m.textureWidth = 64;
    m.textureHeight = 32;
    m.boundsRadius = 0.6f;
    add(m, -0.125, 0.125, -0.125, 0.125, 0.375, 0.125, 0, 16, 4, 4, 4, 0, -1.0f, 0.0f, 1.5f, 0.0f);
    add(m, -0.25, 0.4375, -0.25, 0.25, 0.5, 0.25, 0, 0, 8, 1, 8, 0, -1.0f, 0.0f, 1.5f, 0.0f);
    add(m, -0.25, 0.375, -0.25, 0.25, 0.4375, 0.25, 0, 1, 8, 1, 8, 0, -1.0f, 0.0f, 1.5f, 0.0f);
    add(m, -0.25, 0.3125, -0.25, 0.25, 0.375, 0.25, 24, 10, 8, 1, 8, 0, -1.0f, 0.0f, 1.5f, 0.0f);
    add(m, -0.25, 0.25, -0.25, 0.25, 0.3125, 0.25, 24, 19, 8, 1, 8, 0, -1.0f, 0.0f, 1.5f, 0.0f);
    add(m, -0.25, 0.1875, -0.25, 0.25, 0.25, 0.25, 0, 4, 8, 1, 8, 0, -1.0f, 0.0f, 1.5f, 0.0f);
    add(m, -0.25, 0.125, -0.25, 0.25, 0.1875, 0.25, 0, 5, 8, 1, 8, 0, -1.0f, 0.0f, 1.5f, 0.0f);
    add(m, -0.25, 0.0625, -0.25, 0.25, 0.125, 0.25, 0, 6, 8, 1, 8, 0, -1.0f, 0.0f, 1.5f, 0.0f);
    add(m, -0.25, 0.0, -0.25, 0.25, 0.0625, 0.25, 0, 7, 8, 1, 8, 0, -1.0f, 0.0f, 1.5f, 0.0f);
    finish(m);
    return m;
}

EntityModel EntityModels::witchModel() {
    EntityModel m;
    m.id = "minecraft:witch";
    m.textures = {"minecraft/textures/entity/witch.png"};
    m.textureWidth = 64;
    m.textureHeight = 128;
    m.boundsRadius = 0.7f;
    add(m, -0.25, 1.5, -0.25, 0.25, 2.125, 0.25, 0, 0, 8, 10, 8, 0, -1.0f, 0.0f, 1.5f, 0.0f);
    add(m, -0.0625, 1.4375, 0.25, 0.0625, 1.6875, 0.375, 24, 0, 2, 4, 2, 0, -1.0f, 0.0f, 1.625f, 0.0f);
    add(m, -0.25, 0.75, -0.1875, 0.25, 1.5, 0.1875, 16, 20, 8, 12, 6, 0, -1.0f, 0.0f, 1.5f, 0.0f);
    add(m, -0.28125, 0.34375, -0.21875, 0.28125, 1.53125, 0.21875, 0, 38, 9, 19, 7, 0, -1.0f, 0.0f, 1.5f, 0.0f);
    add(m, 0.25, 1.0, -0.125, 0.5, 1.5, 0.125, 44, 22, 4, 8, 4, 0, -1.0f, 0.0f, 1.375f, 0.0f);
    add(m, -0.5, 1.0, -0.125, -0.25, 1.5, 0.125, 44, 22, 4, 8, 4, 0, -1.0f, 0.0f, 1.375f, 0.0f);
    add(m, -0.25, 1.0, -0.125, 0.25, 1.25, 0.125, 40, 38, 8, 4, 4, 0, -1.0f, 0.0f, 1.375f, 0.0f);
    add(m, -0.0, 0.0, -0.125, 0.25, 0.75, 0.125, 0, 22, 4, 12, 4, 0, 0.000000f, 0.125f, 0.75f, 0.0f);
    add(m, -0.25, 0.0, -0.125, -0.0, 0.75, 0.125, 0, 22, 4, 12, 4, 0, 3.141593f, -0.125f, 0.75f, 0.0f);
    add(m, -0.0625, 1.375, 0.359375, -0.0, 1.4375, 0.421875, 0, 0, 1, 1, 1, 0, -1.0f, 0.0f, 1.625f, 0.0f);
    add(m, -0.3125, 2.001953, -0.3125, 0.3125, 2.126953, 0.3125, 0, 64, 10, 2, 10, 0, -1.0f, 0.3125f, 2.126953f, 0.3125f);
    add(m, -0.546875, 1.5, -0.5625, -0.109375, 1.75, -0.125, 0, 76, 7, 4, 7, 0, -1.0f, -0.109375f, 1.75f, -0.125f);
    add(m, -0.359375, 1.5, -0.375, -0.109375, 1.75, -0.125, 0, 87, 4, 4, 4, 0, -1.0f, -0.109375f, 1.75f, -0.125f);
    add(m, -0.1875, 1.484375, -0.203125, -0.09375, 1.640625, -0.109375, 0, 95, 2, 3, 2, 0, -1.0f, -0.109375f, 1.625f, -0.125f);
    finish(m);
    return m;
}

EntityModel EntityModels::piglinModel() {
    EntityModel m;
    m.id = "minecraft:piglin";
    m.textures = {"minecraft/textures/entity/piglin/piglin.png"};
    m.textureWidth = 64;
    m.textureHeight = 64;
    m.boundsRadius = 0.7f;
    add(m, -0.3125f, 1.5f, -0.25f, 0.3125f, 2.0f, 0.25f,
        0, 0, 10, 8, 8);
    add(m, -0.125f, 1.625f, 0.25f, 0.125f, 1.875f, 0.3125f,
        31, 1, 4, 4, 1);
    add(m, 0.125f, 1.625f, 0.25f, 0.1875f, 1.75f, 0.3125f,
        2, 4, 1, 2, 1);
    add(m, -0.1875f, 1.625f, 0.25f, -0.125f, 1.75f, 0.3125f,
        2, 0, 1, 2, 1);
    add(m, -0.34375f, 1.5625f, -0.125f, -0.28125f, 1.875f, 0.125f,
        51, 6, 1, 5, 4);
    add(m, 0.28125f, 1.5625f, -0.125f, 0.34375f, 1.875f, 0.125f,
        39, 6, 1, 5, 4);
    add(m, -0.25f, 0.75f, -0.125f, 0.25f, 1.5f, 0.125f,
        16, 16, 8, 12, 4);
    add(m, 0.25f, 0.75f, -0.125f, 0.5f, 1.5f, 0.125f,
        40, 16, 4, 12, 4, 0, 3.141593f, 0.3125f, 1.375f, 0.0f);
    add(m, -0.5f, 0.75f, -0.125f, -0.25f, 1.5f, 0.125f,
        40, 16, 4, 12, 4, 0, 0.0f, -0.3125f, 1.375f, 0.0f);
    add(m, -0.25f, 0.0f, -0.125f, 0.0f, 0.75f, 0.125f,
        0, 16, 4, 12, 4, 0, 0.0f, -0.11875f, 0.75f, 0.0f);
    add(m, 0.0f, 0.0f, -0.125f, 0.25f, 0.75f, 0.125f,
        0, 16, 4, 12, 4, 0, 3.141593f, 0.11875f, 0.75f, 0.0f);
    finish(m);
    return m;
}

EntityModel EntityModels::piglinAdmiringModel() {
    EntityModel m = piglinModel();
    m.id = "minecraft:piglin_admiring";
    // Java PiglinEntityModel sets head.pitch = 0.5 while admiring. The
    // first six cuboids are the head, nose, nostrils, and ears.
    constexpr float kAdmiringPitchDegrees = 28.6479f;
    for (std::size_t index = 0;
         index < 6 && index < m.partsByTexture[0].size(); ++index) {
        auto& headPart = m.partsByTexture[0][index];
        headPart.pivotX = 0.0f;
        headPart.pivotY = 1.5f;
        headPart.pivotZ = 0.0f;
        headPart.rotX = kAdmiringPitchDegrees;
    }
    return m;
}

EntityModel EntityModels::piglinCelebratingModel() {
    EntityModel m = piglinModel();
    m.id = "minecraft:piglin_celebrating";
    // Java PiglinEntityModel raises both arms while dancing.
    if (m.partsByTexture.size() > 0 && m.partsByTexture[0].size() > 8) {
        m.partsByTexture[0][7].rotZ = 70.0f;
        m.partsByTexture[0][8].rotZ = -70.0f;
    }
    return m;
}

EntityModel EntityModels::hoglinModel() {
    EntityModel m;
    m.id = "minecraft:hoglin";
    m.textures = {"minecraft/textures/entity/hoglin/hoglin.png"};
    m.textureWidth = 128;
    m.textureHeight = 64;
    m.boundsRadius = 1.2f;
    add(m, -0.5f, 0.625f, -0.8125f, 0.5f, 1.5f, 0.8125f,
        1, 1, 16, 14, 26);
    add(m, -0.4375f, 1.1875f, 0.75f, 0.4375f, 1.5625f, 1.9375f,
        61, 1, 14, 6, 19);
    add(m, 0.375f, 1.5f, 0.8125f, 0.75f, 1.5625f, 1.0625f,
        1, 1, 6, 1, 4);
    add(m, -0.75f, 1.5f, 0.8125f, -0.375f, 1.5625f, 1.0625f,
        1, 6, 6, 1, 4);
    add(m, 0.375f, 1.375f, 0.6875f, 0.5f, 2.0625f, 0.8125f,
        10, 13, 2, 11, 2);
    add(m, -0.5f, 1.375f, 0.6875f, -0.375f, 2.0625f, 0.8125f,
        1, 13, 2, 11, 2);
    add(m, 0.0625f, 0.0f, 0.34375f, 0.4375f, 0.875f, 0.71875f,
        66, 42, 6, 14, 6, 0, 0.0f, 0.25f, 0.875f, 0.53125f);
    add(m, -0.4375f, 0.0f, 0.34375f, -0.0625f, 0.875f, 0.71875f,
        41, 42, 6, 14, 6, 0, 3.141593f, -0.25f, 0.875f, 0.53125f);
    add(m, 0.15625f, 0.0f, -0.78125f, 0.46875f, 0.6875f, -0.46875f,
        21, 45, 5, 11, 5, 0, 3.141593f, 0.3125f, 0.6875f, -0.625f);
    add(m, -0.46875f, 0.0f, -0.78125f, -0.15625f, 0.6875f, -0.46875f,
        0, 45, 5, 11, 5, 0, 0.0f, -0.3125f, 0.6875f, -0.625f);
    add(m, -0.03125f, 1.3125f, -0.3125f, 0.03125f, 1.9375f, 0.875f,
        90, 33, 1, 10, 19);
    finish(m);
    return m;
}

const EntityModel* EntityModels::builtin(std::string_view modelId) {
    static const EntityModel cow = cowModel();
    static const EntityModel sheep = sheepModel();
    static const EntityModel pig = pigModel();
    static const EntityModel ironGolem = ironGolemModel();
    static const EntityModel zombie = zombieModel();
    static const EntityModel husk = huskModel();
    static const EntityModel drowned = drownedModel();
    static const EntityModel skeleton = skeletonModel();
    static const EntityModel witherSkeleton = witherSkeletonModel();
    static const EntityModel stray = strayModel();
    static const EntityModel pillager = pillagerModel();
    static const EntityModel vindicator = vindicatorModel();
    static const EntityModel evoker = evokerModel();
    static const EntityModel illusioner = illusionerModel();
    static const EntityModel vex = vexModel();
    static const EntityModel ravager = ravagerModel();
    static const EntityModel creeper = creeperModel();
    static const EntityModel spider = spiderModel();
    static const EntityModel caveSpider = caveSpiderModel();
    static const EntityModel slime = slimeModel();
    static const EntityModel magmaCube = magmaCubeModel();
    static const EntityModel witch = witchModel();
    static const EntityModel phantom = phantomModel();
    static const EntityModel piglin = piglinModel();
    static const EntityModel piglinBrute = piglinBruteModel();
    static const EntityModel piglinAdmiring = piglinAdmiringModel();
    static const EntityModel piglinCelebrating = piglinCelebratingModel();
    static const EntityModel hoglin = hoglinModel();
    static const EntityModel horse = horseModel();
    static const EntityModel horseSaddle = horseSaddleModel();
    static const EntityModel horseReins = horseReinsModel();
    static const EntityModel llama = llamaModel();
    if (modelId == "minecraft:cow")   return &cow;
    if (modelId == "minecraft:sheep") return &sheep;
    if (modelId == "minecraft:pig")   return &pig;
    if (modelId == "minecraft:iron_golem") return &ironGolem;
    if (modelId == "minecraft:zombie") return &zombie;
    if (modelId == "minecraft:husk") return &husk;
    if (modelId == "minecraft:drowned") return &drowned;
    if (modelId == "minecraft:skeleton") return &skeleton;
    if (modelId == "minecraft:wither_skeleton") return &witherSkeleton;
    if (modelId == "minecraft:stray") return &stray;
    if (modelId == "minecraft:pillager") return &pillager;
    if (modelId == "minecraft:vindicator") return &vindicator;
    if (modelId == "minecraft:evoker") return &evoker;
    if (modelId == "minecraft:illusioner") return &illusioner;
    if (modelId == "minecraft:vex") return &vex;
    if (modelId == "minecraft:ravager") return &ravager;
    if (modelId == "minecraft:creeper") return &creeper;
    if (modelId == "minecraft:spider") return &spider;
    if (modelId == "minecraft:cave_spider") return &caveSpider;
    if (modelId == "minecraft:slime") return &slime;
    if (modelId == "minecraft:magma_cube") return &magmaCube;
    if (modelId == "minecraft:witch") return &witch;
    if (modelId == "minecraft:phantom") return &phantom;
    if (modelId == "minecraft:piglin") return &piglin;
    if (modelId == "minecraft:piglin_brute") return &piglinBrute;
    if (modelId == "minecraft:piglin_admiring") return &piglinAdmiring;
    if (modelId == "minecraft:piglin_celebrating") return &piglinCelebrating;
    if (modelId == "minecraft:hoglin") return &hoglin;
    // Java renders donkey/mule/skeleton/zombie horses with
    // HorseEntityModel too — only the texture differs (handled by the
    // renderer's per-variant spec).
    if (modelId == "minecraft:horse" || modelId == "minecraft:donkey" ||
        modelId == "minecraft:mule" || modelId == "minecraft:skeleton_horse" ||
        modelId == "minecraft:zombie_horse") return &horse;
    if (modelId == "minecraft:llama" ||
        modelId == "minecraft:trader_llama") return &llama;
    // Geometry-only overlays — the renderer pushes extra instances of
    // these when the horse is saddled / ridden.
    if (modelId == "horse_saddle") return &horseSaddle;
    if (modelId == "horse_reins") return &horseReins;
    return nullptr;
}

EntityModel EntityModels::cowModel() {
    EntityModel m;
    m.id = "minecraft:cow";
    m.textures = {"minecraft/textures/entity/cow/cow.png"};
    constexpr double x = 0.0;
    const double bodyWidth = 0.75, bodyHeight = 0.625, bodyLength = 1.125, legHeight = 0.48;
    add(m, x - bodyWidth/2, legHeight, -bodyLength/2,
        x + bodyWidth/2, legHeight + bodyHeight, bodyLength/2, 18, 4, 12, 18, 10);
    add(m, x - .25, .86, .34, x + .25, 1.36, .72, 0, 0, 8, 8, 6);
    add(m, x - .32, 1.20, .43, x - .26, 1.39, .49, 22, 0, 1, 3, 1);
    add(m, x + .26, 1.20, .43, x + .32, 1.39, .49, 22, 0, 1, 3, 1);
    add(m, x - .125, .40, -.02, x + .125, .78, .045, 52, 0, 4, 6, 1);
    for (double lx : {-.25, .25}) for (double lz : {-.38, .38})
        add(m, x + lx - .125, 0, lz - .125, x + lx + .125, legHeight, lz + .125,
            0, 16, 4, 12, 4, 0, legPhaseFor(lx, lz), x + lx, legHeight, lz);
    finish(m);
    return m;
}

EntityModel EntityModels::sheepModel() {
    EntityModel m;
    m.id = "minecraft:sheep";
    m.textures = {"minecraft/textures/entity/sheep/sheep.png",
                  "minecraft/textures/entity/sheep/sheep_fur.png"};
    constexpr double x = 0.0;
    const double bodyWidth = .50, bodyHeight = .375, bodyLength = 1.0;
    add(m, x - bodyWidth/2, .56, -bodyLength/2,
        x + bodyWidth/2, .56 + bodyHeight, bodyLength/2, 28, 8, 8, 16, 6, 0);
    add(m, x - .36, .45, -.61, x + .36, 1.045, .61, 28, 8, 8, 16, 6, 1);
    add(m, x - .1875, .84, .34, x + .1875, 1.215, .84, 0, 0, 6, 6, 8, 0);
    add(m, x - .225, .81, .32, x + .225, 1.26, .80, 0, 0, 6, 6, 6, 1);
    for (double lx : {-.1875, .1875}) for (double lz : {-.375, .375}) {
        const float phase = legPhaseFor(lx, lz);
        add(m, x + lx - .125, 0, lz - .125, x + lx + .125, .75, lz + .125,
            0, 16, 4, 12, 4, 0, phase, x + lx, .75, lz);
        add(m, x + lx - .156, .375, lz - .156, x + lx + .156, .75, lz + .156,
            0, 16, 4, 6, 4, 1, phase, x + lx, .75, lz);
    }
    finish(m);
    return m;
}

EntityModel EntityModels::pigModel() {
    EntityModel m;
    m.id = "minecraft:pig";
    m.textures = {"minecraft/textures/entity/pig/pig.png"};
    constexpr double x = 0.0;
    const double bodyWidth = .625, bodyHeight = .5, bodyLength = 1.0, legHeight = .375;
    add(m, x - bodyWidth/2, legHeight, -bodyLength/2,
        x + bodyWidth/2, legHeight + bodyHeight, bodyLength/2, 28, 8, 10, 16, 8, 0);
    add(m, x - .25, .65, .35, x + .25, 1.15, .85, 0, 0, 8, 8, 8, 0);
    add(m, x - .125, .72, .84, x + .125, .91, .91, 16, 16, 4, 3, 1, 0);
    for (double lx : {-.1875, .1875}) for (double lz : {-.375, .375})
        add(m, x + lx - .125, 0, lz - .125, x + lx + .125, legHeight, lz + .125,
            0, 16, 4, 6, 4, 0, legPhaseFor(lx, lz), x + lx, legHeight, lz);
    finish(m);
    return m;
}

// Iron golem — geometry and UV offsets ported from Java's
// IronGolemEntityModel (texture 128x128, cuboid dims in pixels/16).
EntityModel EntityModels::ironGolemModel() {
    EntityModel m;
    m.id = "minecraft:iron_golem";
    m.textures = {"minecraft/textures/entity/iron_golem.png"};
    m.textureWidth = 128;
    m.textureHeight = 128;
    m.boundsRadius = 1.0f;
    // Head (textureOffset 0,0; nose 24,0) and body (0,40 / 0,70).
    // NOTE: Java model space is a full inversion of ours (x,y,z all
    // negated), so Java x/z coords are mirrored here: nose at +Z front,
    // arms/legs swapped to their correct sides.
    add(m, -.25, 2.0625, -.03125, .25, 2.6875, .46875, 0, 0, 8, 10, 8, 0);
    add(m, -.0625, 1.8125, .46875, .0625, 2.0625, .59375, 24, 0, 2, 4, 2, 0);
    add(m, -.5625, 1.3125, -.3125, .5625, 2.0625, .375, 0, 40, 18, 12, 11, 0);
    add(m, -.28125, 1.0, -.1875, .28125, 1.3125, .1875, 0, 70, 9, 5, 6, 0);
    // Arms (60,21 / 60,58) swing opposite to the same-side leg.
    add(m, .5625, .21875, -.1875, .8125, 2.09375, .1875, 60, 21, 4, 30, 6, 0,
        static_cast<float>(M_PI), .3125f, 1.9375f, 0.0f);
    add(m, -.8125, .21875, -.1875, -.5625, 2.09375, .1875, 60, 58, 4, 30, 6, 0,
        0.0f, -.3125f, 1.9375f, 0.0f);
    // Legs (37,0 / 60,0) — Java leg pivots sit at the hip.
    add(m, .09375, 0.0, -.125, .46875, 1.0, .1875, 37, 0, 6, 16, 5, 0,
        0.0f, .28125f, .8125f, 0.0f);
    add(m, -.46875, 0.0, -.125, -.09375, 1.0, .1875, 60, 0, 6, 16, 5, 0,
        static_cast<float>(M_PI), -.28125f, .8125f, 0.0f);
    finish(m);
    return m;
}

// ---------------------------------------------------------------------------
// Horse family — geometry ported from Java's HorseEntityModel (1.14.4).
// Java part space is pixels with +Y down and the LivingEntityRenderer
// offset folded in; conversion is our = (-jx/16, -jy/16 + 1.5, -jz/16),
// verified against the iron-golem port. Parts parented to the neck share
// its rest pose (pitch +0.5236 rad -> rotX +30 about the neck pivot);
// the tail pitches about its own pivot the same way. Reins' own pitch
// (-0.5236) exactly cancels the neck's, so they stay axis-aligned;
//
// Visibility groups (Java field_3304 / field_3301):
//   body model  : body, neck+head assembly, legs, tail
//   saddle model: blanket shell + withers/seat trims (isSaddled)
//   reins model : two straps (isSaddled && hasPassengers)
// ---------------------------------------------------------------------------
namespace {
constexpr float kNeckPivotX = 0.0f, kNeckPivotY = 1.25f, kNeckPivotZ = 0.75f;
constexpr float kNeckRotX = 30.0f;   // Java pitch 0.5235988 rad
constexpr float kTailPivotX = 0.0f, kTailPivotY = 1.125f, kTailPivotZ = -0.4375f;
}

EntityModel EntityModels::horseModel() {
    EntityModel m;
    m.id = "minecraft:horse";
    // Placeholder — PassiveAnimalRenderer swaps slot 0 for the
    // colour/marking/armor composite per entity.
    m.textures = {"minecraft/textures/entity/horse/horse_white.png"};
    m.textureWidth = 64;
    m.textureHeight = 64;
    m.boundsRadius = 1.1f;
    // Body (field_3305, textureOffset 0,32).
    add(m, -0.3125, 0.6875, -0.625, 0.3125, 1.3125, 0.75,
        0, 32, 10, 10, 22);
    // Neck (field_3307, 0,35) + head assembly — all share the neck
    // pivot/rotation in Java.
    add(m, -0.121875, 0.875, 0.4375, 0.128125, 1.625, 0.875,
        0, 35, 4, 12, 7, 0, -1.0f, kNeckPivotX, kNeckPivotY, kNeckPivotZ,
        kNeckRotX, 0.0f, 0.0f);
    // Head (0,13).
    add(m, -0.1875, 1.625, 0.4375, 0.1875, 1.9375, 0.875,
        0, 13, 6, 5, 7, 0, -1.0f, kNeckPivotX, kNeckPivotY, kNeckPivotZ,
        kNeckRotX, 0.0f, 0.0f);
    // Face strip (56,36) — Java's long 2x16x2 cuboid.
    add(m, -0.0625, 0.9375, 0.312, 0.0625, 1.9375, 0.437,
        56, 36, 2, 16, 2, 0, -1.0f, kNeckPivotX, kNeckPivotY, kNeckPivotZ,
        kNeckRotX, 0.0f, 0.0f);
    // Jaw (0,25).
    add(m, -0.125, 1.625, 0.875, 0.125, 1.9375, 1.1875,
        0, 25, 4, 5, 5, 0, -1.0f, kNeckPivotX, kNeckPivotY, kNeckPivotZ,
        kNeckRotX, 0.0f, 0.0f);
    // Ears (19,16) — Java method_2789 pair.
    add(m, -0.159375, 1.875, 0.4375, -0.034375, 2.0625, 0.5,
        19, 16, 2, 3, 1, 0, -1.0f, kNeckPivotX, kNeckPivotY, kNeckPivotZ,
        kNeckRotX, 0.0f, 0.0f);
    add(m, 0.034375, 1.875, 0.4375, 0.159375, 2.0625, 0.5,
        19, 16, 2, 3, 1, 0, -1.0f, kNeckPivotX, kNeckPivotY, kNeckPivotZ,
        kNeckRotX, 0.0f, 0.0f);
    // Torso (29,0).
    add(m, -0.375, 0.6875, -0.3125, 0.375, 1.8125, 0.3125,
        29, 0, 12, 18, 10);
    // Legs (29,29) — 4x14x4 px, diagonal trot pairs. Java +X maps to our
    // -X, so sx>0 (java right) lands on our negative-x side.
    for (double sx : {-1.0, 1.0}) {
        for (double sz : {0.3125, -0.375}) {
            const double px = -sx * 0.21875, pz = sz;
            const double x0 = (sx > 0 ? -0.34375 : 0.09375);
            const double x1 = (sx > 0 ? -0.09375 : 0.34375);
            const double z0 = (sz > 0 ? 0.1875 : -0.5);
            const double z1 = (sz > 0 ? 0.4375 : -0.25);
            add(m, x0, 0.0, z0, x1, 0.875, z1,
                29, 29, 4, 14, 4, 0,
                legPhaseFor(px, pz),
                static_cast<float>(px), 0.875f, static_cast<float>(pz));
        }
    }
    // Tail (42,36) — child of the body, own pitch +0.5236.
    add(m, -0.09375, 0.25, -0.6875, 0.09375, 1.125, -0.4375,
        42, 36, 3, 14, 4, 0, -1.0f,
        kTailPivotX, kTailPivotY, kTailPivotZ, kNeckRotX, 0.0f, 0.0f);
    finish(m);
    return m;
}

EntityModel EntityModels::horseSaddleModel() {
    EntityModel m;
    m.id = "horse_saddle";
    m.textures = {"minecraft/textures/entity/horse/horse_white.png"};
    m.textureWidth = 64;
    m.textureHeight = 64;
    m.boundsRadius = 1.1f;
    // Java field_3304 — visible iff isSaddled().
    // Blanket/saddle shell (26,0), child of the body — inflated ~0.5px
    // like Java's extra-size cuboid so it clears the body surface.
    add(m, -0.34375, 0.74375, -0.34375, 0.34375, 1.31875, 0.28125,
        26, 0, 10, 9, 9);
    // Withers trims (29,5) pair — neck children.
    add(m, -0.1875, 1.6875, 1.0, -0.125, 1.8125, 1.125,
        29, 5, 1, 2, 2, 0, -1.0f, kNeckPivotX, kNeckPivotY, kNeckPivotZ,
        kNeckRotX, 0.0f, 0.0f);
    add(m, 0.125, 1.6875, 1.0, 0.1875, 1.8125, 1.125,
        29, 5, 1, 2, 2, 0, -1.0f, kNeckPivotX, kNeckPivotY, kNeckPivotZ,
        kNeckRotX, 0.0f, 0.0f);
    // Seat trims (1,1) and (19,0) — neck children.
    add(m, -0.1875, 1.625, 0.49375, 0.1875, 1.9375, 0.86875,
        1, 1, 6, 5, 6, 0, -1.0f, kNeckPivotX, kNeckPivotY, kNeckPivotZ,
        kNeckRotX, 0.0f, 0.0f);
    add(m, -0.125, 1.625, 0.875, 0.125, 1.9375, 1.0,
        19, 0, 4, 5, 2, 0, -1.0f, kNeckPivotX, kNeckPivotY, kNeckPivotZ,
        kNeckRotX, 0.0f, 0.0f);
    finish(m);
    return m;
}

EntityModel EntityModels::horseReinsModel() {
    EntityModel m;
    m.id = "horse_reins";
    m.textures = {"minecraft/textures/entity/horse/horse_white.png"};
    m.textureWidth = 64;
    m.textureHeight = 64;
    m.boundsRadius = 1.1f;
    // Java field_3301 — visible iff isSaddled() && hasPassengers(). The
    // straps' own pitch (-0.5236) cancels the neck's, leaving them
    // axis-aligned; Java's sizeX=0 makes them zero-width ribbons, so we
    // give them a thin slab and let the ±X faces carry the UV strips.
    add(m, -0.2, 1.4375, 0.25, -0.1875, 1.625, 1.25,
        32, 2, 0, 3, 16);
    add(m, 0.1875, 1.4375, 0.25, 0.2, 1.625, 1.25,
        32, 2, 0, 3, 16);
    finish(m);
    return m;
}

// Llama — Java LlamaEntityModel port (texture 128x64). Chest packs are
// omitted: our HorseEntity has no chest flag yet.
EntityModel EntityModels::llamaModel() {
    EntityModel m;
    m.id = "minecraft:llama";
    m.textures = {"minecraft/textures/entity/llama/white.png"};
    m.textureWidth = 128;
    m.textureHeight = 64;
    m.boundsRadius = 1.0f;
    // Head group (all share pivot (0,7,-6) -> abs offset applied):
    // skull (0,0), neck ruff (0,14), ears (17,0).
    add(m, -0.125, 1.6875, 0.4375, 0.125, 1.9375, 1.0,
        0, 0, 4, 4, 9);
    add(m, -0.25, 0.9375, 0.0, 0.25, 2.0625, 0.75,
        0, 14, 8, 18, 6);
    add(m, 0.0625, 2.0625, 0.5, 0.25, 2.25, 0.625,
        17, 0, 3, 3, 2);
    add(m, -0.25, 2.0625, 0.5, -0.0625, 2.25, 0.625,
        17, 0, 3, 3, 2);
    // Torso (29,0).
    add(m, -0.375, 0.6875, -0.3125, 0.375, 1.8125, 0.3125,
        29, 0, 12, 18, 10);
    // Legs (29,29) — 4x14x4 px, diagonal trot pairs. Java +X maps to our
    // -X, so sx>0 (java right) lands on our negative-x side.
    for (double sx : {-1.0, 1.0}) {
        for (double sz : {0.3125, -0.375}) {
            const double px = -sx * 0.21875, pz = sz;
            const double x0 = (sx > 0 ? -0.34375 : 0.09375);
            const double x1 = (sx > 0 ? -0.09375 : 0.34375);
            const double z0 = (sz > 0 ? 0.1875 : -0.5);
            const double z1 = (sz > 0 ? 0.4375 : -0.25);
            add(m, x0, 0.0, z0, x1, 0.875, z1,
                29, 29, 4, 14, 4, 0,
                legPhaseFor(px, pz),
                static_cast<float>(px), 0.875f, static_cast<float>(pz));
        }
    }
    finish(m);
    return m;
}

EntityModel EntityModels::piglinBruteModel() {
    EntityModel m = piglinModel();
    m.id = "minecraft:piglin_brute";
    // Java PiglinBruteEntityModel uses the Piglin body geometry with the
    // brute texture and a distinct held-axe pose. The repository 1.16.1
    // asset pack predates a standalone brute texture, so reuse Piglin's
    // geometry/spec with the nearest available texture until that asset
    // is supplied by the data pack.
    m.textures = {"minecraft/textures/entity/piglin/piglin.png"};
    m.boundsRadius = 0.7f;
    return m;
}

EntityModel EntityModels::phantomModel() {
    EntityModel m;
    m.id = "minecraft:phantom";
    m.textures = {"minecraft/textures/entity/phantom.png"};
    m.textureWidth = 64;
    m.textureHeight = 64;
    m.boundsRadius = 0.9f;
    add(m, -1.0f, 0.25f, -0.5f, 1.0f, 0.75f, 0.5f,
        0, 8, 32, 8, 16);
    add(m, -0.375f, 0.0f, -0.25f, 0.375f, 0.25f, 0.25f,
        0, 24, 12, 4, 8);
    add(m, -1.5f, 0.375f, -0.375f, -1.0f, 0.625f, 0.375f,
        0, 0, 8, 4, 12);
    add(m, 1.0f, 0.375f, -0.375f, 1.5f, 0.625f, 0.375f,
        0, 12, 8, 4, 12);
    finish(m);
    return m;
}
} // namespace Render
