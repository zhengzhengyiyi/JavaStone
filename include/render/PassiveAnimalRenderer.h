#pragma once

#include <array>
#include <filesystem>
#include <memory>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

#include "util/math/Box.h"
#include "render/DragonModel.h"

namespace entity { class PassiveAnimalEntity; }
namespace Render { class ShaderProgram; class TextureManager; struct EntityModel; }

namespace Render {

/**
 * Renders every entity type through data-driven EntityModels: each model
 * is a set of textured boxes instanced per entity. New entity types need
 * only a registry entry plus (optionally) a JSON model under
 * assets/minecraft/entities/ — no renderer changes.
 */
class PassiveAnimalRenderer {
public:
    PassiveAnimalRenderer();
    ~PassiveAnimalRenderer();
    void initialize(const std::filesystem::path& assetRoot);
    void render(const std::array<float, 16>& viewProjection,
                double cameraX, double cameraY, double cameraZ,
                float cameraYaw,
                const std::vector<std::shared_ptr<entity::PassiveAnimalEntity>>& animals);
    void shutdown();

    /**
     * World-space part boxes for the dragon rendered this frame — Java's
     * F3+B draws these in green. nullptr when the entity isn't a dragon
     * or wasn't rendered.
     */
    const std::vector<Math::Box>* dragonPartBoxes(int entityId) const;

private:
    struct TextureMesh {
        std::string texture;
        std::vector<float> vertices;
        unsigned int vertexBuffer = 0;
    };
    struct ModelBatch {
        const EntityModel* model = nullptr;
        std::vector<TextureMesh> meshes;
        std::vector<float> instances;
    };
    ModelBatch& batchFor(const EntityModel& model);
    void renderDragon(const entity::PassiveAnimalEntity& dragon,
                      const std::array<float, 16>& viewProjection,
                      double cameraX, double cameraY, double cameraZ);
    void renderCrystal(const entity::PassiveAnimalEntity& crystal,
                       const std::array<float, 16>& viewProjection,
                       double cameraX, double cameraY, double cameraZ);
    // Java EnderCrystalEntityRenderer beam: white beam from the crystal
    // to the dragon it is charging (nearest crystal within 32 blocks).
    void renderCrystalBeam(const entity::PassiveAnimalEntity& crystal,
                           const entity::PassiveAnimalEntity& dragon,
                           const std::array<float, 16>& viewProjection,
                           double cameraX, double cameraY, double cameraZ);
    // Java EnderCrystalEntityRenderer: when BEAM_TARGET is set (dragon
    // respawn sequence), the beam runs crystal -> blockPos+0.5 instead.
    void renderCrystalBeamTo(const entity::PassiveAnimalEntity& crystal,
                             double tx, double ty, double tz,
                             const std::array<float, 16>& viewProjection,
                             double cameraX, double cameraY, double cameraZ);
    // Blaze small fireball: camera-facing billboard quad.
    void renderFireball(const entity::PassiveAnimalEntity& fireball,
                        const std::array<float, 16>& viewProjection,
                        double cameraX, double cameraY, double cameraZ);
    // Skeleton/stray/pillager arrow: flat dart quad aligned to the
    // entity's yaw/pitch (synced from server velocity), sampling the
    // sprite region of arrow.png.
    void renderArrow(const entity::PassiveAnimalEntity& arrow,
                     const std::array<float, 16>& viewProjection,
                     double cameraX, double cameraY, double cameraZ);
    // Thrown trident: TridentEntityModel cuboid (entity/trident.png)
    // oriented by the synced yaw/pitch, like Java's TridentEntityRenderer.
    void renderTrident(const entity::PassiveAnimalEntity& trident,
                       const std::array<float, 16>& viewProjection,
                       double cameraX, double cameraY, double cameraZ);
    // Java mob equipment (skeleton bow, pillager crossbow): one textured
    // quad per entity at the right hand, drawn like renderArrow's FX
    // quads through fxVertices_/dragonVertexBuffer_.
    void renderHeldWeapons(
        const std::vector<std::pair<const entity::PassiveAnimalEntity*,
                                    const char*>>& weapons,
        const std::array<float, 16>& viewProjection,
        double cameraX, double cameraY, double cameraZ);
    // Java EntityRenderDispatcher.renderFire: flame billboards around
    // every burning entity, animated strip fire_0.png.
    void renderEntityFire(
        const std::vector<const entity::PassiveAnimalEntity*>& burning,
        const std::array<float, 16>& viewProjection,
        double cameraX, double cameraY, double cameraZ,
        float cameraYaw);

    std::unique_ptr<ShaderProgram> program_;
    std::unique_ptr<TextureManager> textures_;
    std::unique_ptr<DragonModel> dragonModel_;
    std::unordered_map<const EntityModel*, ModelBatch> batches_;
    unsigned int vertexArray_ = 0;
    unsigned int instanceBuffer_ = 0;
    unsigned int dragonVertexBuffer_ = 0;
    std::vector<float> dragonVertices_;
    std::vector<float> crystalVertices_;
    // Scratch buffer for world-space FX geometry (crystal beams,
    // fireball billboards) drawn through the same vertex format.
    std::vector<float> fxVertices_;
    std::vector<DragonModel::LocalBox> dragonLocalBoxes_;
    std::unordered_map<int, std::vector<Math::Box>> dragonPartBoxes_;
};

} // namespace Render
