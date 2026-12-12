#pragma once

#include <filesystem>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace Render {

/**
 * EntityModel is a data-driven mob model: a list of textured boxes in
 * entity space. Origin is the entity's feet bottom-center, +Z faces
 * forward, units are blocks — the same convention the procedural animal
 * models already use.
 *
 * Models come from two sources, checked in order:
 *  1. JSON at <assetRoot>/minecraft/entities/<name>.json — drop a file in
 *     to add or override any entity type with zero code changes.
 *  2. Built-in procedural models for the classic passive animals.
 */
struct EntityModelPart {
    float minX = 0.0f, minY = 0.0f, minZ = 0.0f;
    float maxX = 0.0f, maxY = 0.0f, maxZ = 0.0f;
    // Texture region in pixels, same convention as the block/item models:
    // u,v is the region origin and w,h,d are the cuboid's pixel dims.
    int u = 0, v = 0, w = 0, h = 0, d = 0;
    int texture = 0;        // index into EntityModel::textures
    // Walk-cycle swing: >= 0 marks a limb that rotates around pivot by
    // sin(walkPhase + legPhase) * 0.7 * walkSwing in the shader.
    float legPhase = -1.0f;
    float pivotX = 0.0f, pivotY = 0.0f, pivotZ = 0.0f;
    // Static rotation in degrees (Euler X then Y then Z about pivot),
    // baked into the vertices on the CPU — for non-limb geometry like
    // the blaze's angled rods. All zero = unrotated.
    float rotX = 0.0f, rotY = 0.0f, rotZ = 0.0f;
};

struct EntityModel {
    std::string id;
    std::vector<std::string> textures;   // asset paths
    int textureWidth = 64;
    int textureHeight = 32;
    float boundsRadius = 1.0f;           // cull-sphere radius, blocks
    // Parts grouped by texture index, parallel to `textures`.
    std::vector<std::vector<EntityModelPart>> partsByTexture;
};

class EntityModels {
public:
    static void initialize(const std::filesystem::path& assetRoot);

    /**
     * Resolves a model id — the entity type's `model` field when set,
     * otherwise its identifier (e.g. "minecraft:cow"). Returns nullptr
     * when neither a JSON model nor a built-in exists.
     */
    static const EntityModel* forModelId(std::string_view modelId);

    /**
     * Like forModelId, but with texture slot 0 swapped for texturePath —
     * used for per-entity skins (villager professions). Results are
     * cached under a derived key; only single-texture models are
     * meaningful here.
     */
    static const EntityModel* forModelIdWithTexture(std::string_view modelId,
                                                    const std::string& texturePath);

private:
    static bool loadJson(const std::string& name, EntityModel& out);
    static const EntityModel* builtin(std::string_view modelId);
    static EntityModel cowModel();
    static EntityModel sheepModel();
    static EntityModel pigModel();
    static EntityModel ironGolemModel();
    // Hostile-mob procedural models (Java *EntityModel ports; generated
    // by tools/gen_mob_models.py --cpp). Textures come from the vanilla
    // asset tree — no JSON files required.
    static EntityModel zombieModel();
    static EntityModel huskModel();
    static EntityModel drownedModel();
    static EntityModel skeletonModel();
    static EntityModel witherSkeletonModel();
    static EntityModel strayModel();
    static EntityModel pillagerModel();
    static EntityModel vindicatorModel();
    static EntityModel evokerModel();
    static EntityModel illusionerModel();
    static EntityModel vexModel();
    static EntityModel ravagerModel();
    static EntityModel creeperModel();
    static EntityModel spiderModel();
    static EntityModel caveSpiderModel();
    static EntityModel slimeModel();
    static EntityModel magmaCubeModel();
    static EntityModel witchModel();
    static EntityModel phantomModel();
    static EntityModel piglinModel();
    static EntityModel piglinBruteModel();
    static EntityModel piglinAdmiringModel();
    static EntityModel piglinCelebratingModel();
    static EntityModel hoglinModel();
    // Rideable horse family (Java HorseEntityModel / LlamaEntityModel
    // ports). The body models carry a placeholder texture — the renderer
    // swaps slot 0 for the per-variant composite spec. The saddle/reins
    // models are geometry-only overlays pushed as extra instances when
    // the horse isSaddled()/hasPassengers().
    static EntityModel horseModel();
    static EntityModel horseSaddleModel();
    static EntityModel horseReinsModel();
    static EntityModel llamaModel();

    static std::filesystem::path assetRoot_;
    static std::unordered_map<std::string, EntityModel> cache_;
};

} // namespace Render
