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
                     float pivotX = 0.0f, float pivotY = 0.0f, float pivotZ = 0.0f) {
    EntityModelPart p;
    p.minX = minX; p.minY = minY; p.minZ = minZ;
    p.maxX = maxX; p.maxY = maxY; p.maxZ = maxZ;
    p.u = u; p.v = v; p.w = w; p.h = h; p.d = d;
    p.texture = texture;
    p.legPhase = legPhase;
    p.pivotX = pivotX; p.pivotY = pivotY; p.pivotZ = pivotZ;
    return p;
}

void add(EntityModel& model, float minX, float minY, float minZ,
         float maxX, float maxY, float maxZ, int u, int v,
         int w, int h, int d, int texture = 0,
         float legPhase = -1.0f,
         float pivotX = 0.0f, float pivotY = 0.0f, float pivotZ = 0.0f) {
    if (model.partsByTexture.size() <= static_cast<std::size_t>(texture)) {
        model.partsByTexture.resize(static_cast<std::size_t>(texture) + 1);
    }
    model.partsByTexture[texture].push_back(
        part(minX, minY, minZ, maxX, maxY, maxZ, u, v, w, h, d,
             texture, legPhase, pivotX, pivotY, pivotZ));
}

// Diagonal leg pairs swing together (trot gait): front-left with
// back-right, front-right with back-left.
float legPhaseFor(double lx, double lz) {
    return ((lx > 0.0) == (lz > 0.0)) ? 0.0f : static_cast<float>(M_PI);
}

void finish(EntityModel& model) {
    model.partsByTexture.resize(model.textures.size());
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
    out = std::move(model);
    return true;
}

const EntityModel* EntityModels::builtin(std::string_view modelId) {
    static const EntityModel cow = cowModel();
    static const EntityModel sheep = sheepModel();
    static const EntityModel pig = pigModel();
    if (modelId == "minecraft:cow")   return &cow;
    if (modelId == "minecraft:sheep") return &sheep;
    if (modelId == "minecraft:pig")   return &pig;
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

} // namespace Render
