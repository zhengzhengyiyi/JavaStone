#include "client/gui/hud/InGameHud.h"
#include "block/Blocks.h"

namespace {

struct BlockIconTextures {
    std::string top;
    std::string xSide;
    std::string zSide;
};

BlockIconTextures iconTextures(std::uint16_t blockId) {
    const std::string name = block::Blocks::getName(static_cast<block::BlockId>(blockId));
    const std::string shortName = name.substr(name.find(':') + 1);
    if (shortName == "grass_block") {
        return {"minecraft/textures/block/grass_block_top.png",
                "minecraft/textures/block/grass_block_side.png",
                "minecraft/textures/block/grass_block_side.png"};
    }
    if (shortName == "oak_log") {
        return {"minecraft/textures/block/oak_log_top.png",
                "minecraft/textures/block/oak_log.png",
                "minecraft/textures/block/oak_log.png"};
    }
    const std::string texture = "minecraft/textures/block/" + shortName + ".png";
    return {texture, texture, texture};
}

}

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

    // Render placeable blocks as perspective-projected textured cubes.
    for (int i = 0; i < 9; ++i) {
        int slotX = hotbarX + 6 + i * 60; // 3x spacing
        int slotY = screenHeight - 48 - 9; // 3x offset

        inventory::ItemStack stack = playerInventory_->getStack(i);
        if (!stack.isEmpty()) {
            const auto blockId = inventory::blockIdForItem(stack.item);
            if (blockId && context.blockItem) {
                const BlockIconTextures textures = iconTextures(*blockId);
                context.blockItem(textures.top, textures.xSide, textures.zSide,
                                  slotX + 5, slotY - 5, 44);
            } else if (stack.item == 4 && context.image) {
                context.image("minecraft/textures/item/diamond_pickaxe.png",
                              slotX, slotY - 8, 48, 48,
                              0, 0, 16, 16, 16, 16, 0xffffffffu);
            }
            
            // Render item count if > 1
            if (stack.count > 1 && context.text) {
                context.text(std::to_string(stack.count), slotX + 30, slotY + 30, 0xFFFFFFFF, false, 1);
            }
        }
    }
}

} // namespace Client::Gui::Hud
