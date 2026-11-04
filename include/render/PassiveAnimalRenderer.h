#pragma once

#include <array>
#include <filesystem>
#include <memory>
#include <vector>

namespace entity { class PassiveAnimalEntity; }
namespace Render { class ShaderProgram; class TextureManager; }

namespace Render {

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
    std::unique_ptr<ShaderProgram> program_;
    std::unique_ptr<TextureManager> textures_;
    std::array<std::vector<float>, 4> modelBatches_;
    std::array<std::vector<float>, 4> instanceBatches_;
    unsigned int vertexArray_ = 0;
    std::array<unsigned int, 4> vertexBuffers_{};
    unsigned int instanceBuffer_ = 0;
};

} // namespace Render