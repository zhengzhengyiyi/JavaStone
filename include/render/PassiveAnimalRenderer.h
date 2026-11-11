#pragma once

#include <array>
#include <filesystem>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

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
                const std::vector<std::shared_ptr<entity::PassiveAnimalEntity>>& animals);
    void shutdown();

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

    std::unique_ptr<ShaderProgram> program_;
    std::unique_ptr<TextureManager> textures_;
    std::unordered_map<const EntityModel*, ModelBatch> batches_;
    unsigned int vertexArray_ = 0;
    unsigned int instanceBuffer_ = 0;
};

} // namespace Render
