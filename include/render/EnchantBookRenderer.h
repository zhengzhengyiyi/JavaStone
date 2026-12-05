#pragma once

#include <array>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <unordered_map>

namespace network { struct WorldSnapshot; }
namespace Render { class ShaderProgram; class TextureManager; }

namespace Render {

/**
 * EnchantBookRenderer mirrors Java's EnchantingTableBlockEntityRenderer:
 * the open BookModel (enchanting_table_book.png) floats above every
 * enchanting table block, bobbing gently, spinning to face the nearest
 * player, and turning its pages faster while a player is close.
 *
 * Per-table animation state follows EnchantingTableBlockEntity.tick:
 * pageTurningSpeed ramps toward 1 within 3 blocks of a player (idle
 * decays to 0 and the book slowly rotates on its own), the target yaw
 * tracks atan2(player - table), page drift random-walks, and the render
 * transform is T(block+0.5, +0.75+bob, +0.5) * Ry(-yaw) * Rz(80deg).
 */
class EnchantBookRenderer {
public:
    EnchantBookRenderer();
    ~EnchantBookRenderer();

    void initialize(const std::filesystem::path& assetRoot);
    void render(const std::array<float, 16>& viewProjection,
                double cameraX, double cameraY, double cameraZ,
                const network::WorldSnapshot* world,
                double playerX, double playerY, double playerZ);
    void shutdown();

private:
    // Java EnchantingTableBlockEntity fields, per table position.
    struct Anim {
        float ticks = 0.0f;
        float yaw = 0.0f;          // field_11964 (current)
        float prevYaw = 0.0f;      // field_11963
        float targetYaw = 0.0f;    // field_11962
        float turnSpeed = 0.0f;    // pageTurningSpeed
        float nextTurnSpeed = 0.0f;// nextPageTurningSpeed
        float pageAngle = 0.0f;
        float nextPageAngle = 0.0f;
        float driftVel = 0.0f;     // field_11967
        float driftTarget = 0.0f;  // field_11969
        double lastUpdate = -1.0;
    };

    Anim& animFor(std::int64_t key, double now);
    void emitBookVerts(std::vector<float>& out, const Anim& anim,
                       double bx, double by, double bz,
                       double cameraX, double cameraY, double cameraZ,
                       float partial);

    std::unique_ptr<ShaderProgram> program_;
    std::unique_ptr<TextureManager> textures_;
    unsigned int vertexArray_ = 0;
    unsigned int vertexBuffer_ = 0;
    std::unordered_map<std::int64_t, Anim> anims_;
    std::uint16_t tableBlockId_ = 0;
    bool tableIdResolved_ = false;
    bool initialized_ = false;
};

} // namespace Render
