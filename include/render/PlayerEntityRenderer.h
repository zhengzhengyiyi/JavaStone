#pragma once

#include "render/Camera.h"

#include <array>
#include <filesystem>
#include <memory>
#include <string>
#include <unordered_set>

namespace Render {

class ShaderProgram;
class TextureManager;

// One equipped armor piece resolved by the client: texture is an asset path
// like "minecraft/textures/models/armor/iron_layer_1.png", slot is the Java
// EquipmentSlot ordinal (2=feet, 3=legs, 4=chest, 5=head). r/g/b tint the
// texture (leather dye); 1,1,1 = untinted.
struct ArmorPieceView {
    std::string texture;
    float r = 1.0f;
    float g = 1.0f;
    float b = 1.0f;
    int slot = -1;
};

// Resolves an inventory item id + Java EquipmentSlot ordinal (2=feet..
// 5=head) + leather tint into an ArmorPieceView. Empty view when the item
// is not wearable armor. Moved from InGameScreen — pure view resolution.
ArmorPieceView resolveArmorPiece(int itemId, int javaSlot, int tintColor);

/**
 * Player entity renderer
 * Mirrors net.minecraft.client.render.entity.PlayerEntityRenderer
 */
class PlayerEntityRenderer {
public:
    PlayerEntityRenderer();
    ~PlayerEntityRenderer();

    void initialize(const std::filesystem::path& assetRoot);
    void render(const Camera::Matrix4& viewProjection, double x, double y, double z, float yaw,
                double camX, double camY, double camZ,
                float limbAngle, float limbDistance, bool sneaking,
                const std::string& skinTexture = {},
                const std::array<ArmorPieceView, 4>& armor = {},
                int mainHandItem = 0, int offHandItem = 0,
                float headYaw = 0.0f, float headPitch = 0.0f,
                float hurtFlash = 0.0f, bool fullDetail = true,
                bool gliding = false, bool elytra = false,
                float velY = 0.0f, float velMag = 0.0f);
    void renderFirstPersonHand(const Camera::Matrix4& projection,
                               int mainHandItem, int offHandItem, float swingProgress);
    void shutdown();

private:
    void ensureGpuResources();

    std::unique_ptr<ShaderProgram> program_;
    std::unique_ptr<TextureManager> textures_;
    unsigned int vertexArray_ = 0;
    unsigned int vertexBuffer_ = 0;
    std::unordered_set<std::string> failedTextures_;
};

} // namespace Render
