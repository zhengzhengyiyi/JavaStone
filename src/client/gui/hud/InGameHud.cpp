#include "client/gui/hud/InGameHud.h"

namespace Client::Gui::Hud {

InGameHud::InGameHud(std::shared_ptr<inventory::PlayerInventory> playerInventory)
    : playerInventory_(playerInventory) {
}

void InGameHud::render(const DrawContext& context, int screenWidth, int screenHeight) {
    // Render hotbar
    renderHotbar(context, screenWidth, screenHeight);
}

void InGameHud::tick() {
    // Tick animations and cooldowns
}

void InGameHud::renderHotbar(const DrawContext& context, int screenWidth, int screenHeight) {
    // Following Java's InGameHud.renderHotbar
    // Hotbar background is 182x22 pixels centered horizontally
    // Made 3x bigger: 546x66 pixels
    int hotbarX = screenWidth / 2 - 273;
    int hotbarY = screenHeight - 66;

    // Draw hotbar background using texture
    // Java: blit(i - 91, this.scaledHeight - 22, 0, 0, 182, 22)
    // Texture: minecraft/textures/gui/widgets.png (WIDGETS_TEX)
    // Source: (0, 0, 182, 22)
    // Destination: 3x scaled
    if (context.image) {
        context.image("minecraft/textures/gui/widgets.png",
                      hotbarX, hotbarY, 546, 66,  // Destination
                      0, 0, 182, 22,              // Source
                      256, 256,                   // Texture size
                      0xffffffffu);
    }

    // Highlight selected slot
    // Java: blit(i - 91 - 1 + selectedSlot * 20, this.scaledHeight - 22 - 1, 0, 22, 24, 22)
    int selectedSlot = playerInventory_->getSelectedSlot();
    int selectedSlotX = hotbarX - 3 + selectedSlot * 60; // 3x spacing
    if (context.image) {
        context.image("minecraft/textures/gui/widgets.png",
                      selectedSlotX, hotbarY - 3, 72, 66,  // Destination
                      0, 22, 24, 22,                      // Source
                      256, 256,                           // Texture size
                      0xffffffffu);
    }

    // Render hotbar items with 3D cubes using actual block textures
    for (int i = 0; i < 9; ++i) {
        int slotX = hotbarX + 6 + i * 60; // 3x spacing
        int slotY = screenHeight - 48 - 9; // 3x offset

        inventory::ItemStack stack = playerInventory_->getStack(i);
        if (!stack.isEmpty()) {
            // Map item ID to block texture path
            std::string texturePath = "minecraft/textures/block/stone.png";
            switch (stack.item) {
                case 1: texturePath = "minecraft/textures/block/dirt.png"; break;
                case 2: texturePath = "minecraft/textures/block/stone.png"; break;
                case 3: texturePath = "minecraft/textures/block/oak_log.png"; break;
                case 4: texturePath = "minecraft/textures/item/diamond_pickaxe.png"; break;
                default: texturePath = "minecraft/textures/block/stone.png"; break;
            }
            
            // Render 3D isometric cube with better perspective
            if (context.image) {
                // Top face (diamond shape)
                context.image(texturePath,
                              slotX + 15, slotY, 30, 15,   // Destination
                              0, 0, 16, 16,                // Source
                              16, 16,                      // Texture size
                              0xffffffffu);
                // Front face (rectangle, offset down)
                context.image(texturePath,
                              slotX, slotY + 15, 48, 24,    // Destination
                              0, 0, 16, 16,                // Source
                              16, 16,                      // Texture size
                              0xffffffffu);
                // Side face (parallelogram, offset right)
                context.image(texturePath,
                              slotX + 30, slotY + 15, 24, 12, // Destination
                              0, 0, 16, 16,                   // Source
                              16, 16,                         // Texture size
                              0xffffffffu);
            }
            
            // Render item count if > 1
            if (stack.count > 1 && context.text) {
                context.text(std::to_string(stack.count), slotX + 30, slotY + 30, 0xFFFFFFFF, false, 1);
            }
        }
    }
}

} // namespace Client::Gui::Hud
