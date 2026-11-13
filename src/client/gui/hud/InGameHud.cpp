#include "client/gui/hud/InGameHud.h"
#include "block/Blocks.h"
#include "inventory/ItemRegistry.h"
#include "item/Item.h"

#include <algorithm>
#include <cmath>

namespace Client::Gui::Hud {

InGameHud::InGameHud(std::shared_ptr<inventory::PlayerInventory> playerInventory)
    : playerInventory_(playerInventory) {
}

void InGameHud::setVitals(float health, int food, float saturation, int air) {
    health_ = health;
    food_ = food;
    saturation_ = saturation;
    air_ = air;
}

void InGameHud::render(const DrawContext& context, int screenWidth, int screenHeight) {
    // Render hotbar
    renderHotbar(context, screenWidth, screenHeight);
    // Java InGameHud.renderBossBar — boss bars stack at the top center.
    renderBossBars(context, screenWidth, screenHeight);
    // Java InGameHud.renderStatusBars — survival/adventure only.
    if (statusBarsVisible_) {
        renderStatusBars(context, screenWidth, screenHeight);
    }
}

void InGameHud::applyBossBar(std::int64_t uuid, std::uint8_t action,
                             const std::string& title, float health, std::uint8_t color) {
    // Mirrors Java ClientBossBar packet handling.
    switch (action) {
        case 0:  // ADD
            bossBars_[uuid] = {title, std::clamp(health, 0.0f, 1.0f), color};
            break;
        case 1:  // REMOVE
            bossBars_.erase(uuid);
            break;
        case 2:  // UPDATE_PROGRESS
            if (auto it = bossBars_.find(uuid); it != bossBars_.end())
                it->second.health = std::clamp(health, 0.0f, 1.0f);
            break;
        case 3:  // UPDATE_NAME
            if (auto it = bossBars_.find(uuid); it != bossBars_.end())
                it->second.title = title;
            break;
        case 4:  // UPDATE_COLOR
            if (auto it = bossBars_.find(uuid); it != bossBars_.end())
                it->second.color = color;
            break;
        default:
            break;
    }
}

void InGameHud::renderBossBars(const DrawContext& context, int screenWidth, int screenHeight) {
    // Port of Java InGameHud.renderBossBar: title text above a 182px-wide
    // bar (3x -> 546px) stacked downward from the top of the screen.
    if (bossBars_.empty() || !context.fill || !context.text) return;

    static const unsigned int kColors[] = {
        0xFFFF55FFu,  // PINK   (Java Ender Dragon)
        0xFF5555FFu,  // BLUE
        0xFFFF5555u,  // RED
        0xFF55FF55u,  // GREEN
        0xFFFFFF55u,  // YELLOW
        0xFFAA00AAu,  // PURPLE
        0xFFFFFFFFu   // WHITE
    };

    const int barWidth = 546;   // 182 * 3
    const int barHeight = 15;   // ~5 * 3
    const int barX = screenWidth / 2 - barWidth / 2;
    int y = 30;

    for (const auto& [uuid, bar] : bossBars_) {
        (void)uuid;
        // Title centered above the bar (Java draws it in white w/ shadow).
        const int titleWidth = context.textWidth
            ? context.textWidth(bar.title, 1) : static_cast<int>(bar.title.size()) * 12;
        context.text(bar.title, screenWidth / 2 - titleWidth / 2, y, 0xFFFFFFFF, true, 1);
        y += 16;

        // Dark background with a subtle border, then the colored fill.
        context.fill(barX - 3, y - 3, barWidth + 6, barHeight + 6, 0xA0000000u);
        context.fill(barX, y, barWidth, barHeight, 0xFF202020u);
        const int fillWidth = static_cast<int>(barWidth * bar.health);
        if (fillWidth > 0) {
            const unsigned int color =
                bar.color < 7 ? kColors[bar.color] : kColors[0];
            context.fill(barX, y, fillWidth, barHeight, color);
        }
        y += barHeight + 12;
    }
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
            const inventory::ItemIcon icon = inventory::iconForItem(stack.item);
            if (icon.blockCube && context.blockItem) {
                context.blockItem(icon.block.top, icon.block.xSide, icon.block.zSide,
                                  slotX + 5, slotY - 5, 44);
            } else if (!icon.sprite.empty() && context.image) {
                context.image(icon.sprite, slotX, slotY - 8, 48, 48,
                              0, 0, 16, 16, 16, 16, 0xffffffffu);
            }
            
            // Render item count if > 1
            if (stack.count > 1 && context.text) {
                context.text(std::to_string(stack.count), slotX + 30, slotY + 30, 0xFFFFFFFF, false, 1);
            }
        }
    }
}

void InGameHud::renderStatusBars(const DrawContext& context, int screenWidth, int screenHeight) {
    // Port of Java InGameHud.renderStatusBars (health + food rows).
    // widgets.png sprites (256x256): heart bg (16,0), full (52,0), half (61,0);
    // food bg (16,27), full (52,27), half (61,27). Icons are 9x9 spaced 8px.
    // HUD is rendered at 3x the Java scale: 27px icons, 24px spacing.
    if (!context.image) return;

    constexpr const char* kIcons = "minecraft/textures/gui/icons.png";
    const int icon = 27;   // 9 * 3
    const int step = 24;   // 8 * 3
    const int rowY = screenHeight - 117; // Java o = scaledHeight - 39, at 3x

    // Java: i = MathHelper.ceil(playerEntity.getHealth())
    int health = static_cast<int>(std::ceil(health_));
    health = health < 0 ? 0 : (health > 20 ? 20 : health);
    const int food = food_ < 0 ? 0 : (food_ > 20 ? 20 : food_);

    // Hearts: left group starting at scaledWidth/2 - 91 (Java m), 3x.
    const int heartX0 = screenWidth / 2 - 273;
    for (int i = 0; i < 10; ++i) {
        const int x = heartX0 + i * step;
        context.image(kIcons, x, rowY, icon, icon, 16, 0, 9, 9, 256, 256, 0xffffffffu);
        if (i * 2 + 1 < health) {
            context.image(kIcons, x, rowY, icon, icon, 52, 0, 9, 9, 256, 256, 0xffffffffu);
        }
        if (i * 2 + 1 == health) {
            context.image(kIcons, x, rowY, icon, icon, 61, 0, 9, 9, 256, 256, 0xffffffffu);
        }
    }

    // Food: right group, right-aligned like Java (ad = n - z*8 - 9).
    const int foodRight = screenWidth / 2 + 273;
    for (int i = 0; i < 10; ++i) {
        const int x = foodRight - icon - i * step;
        context.image(kIcons, x, rowY, icon, icon, 16, 27, 9, 9, 256, 256, 0xffffffffu);
        if (i * 2 + 1 < food) {
            context.image(kIcons, x, rowY, icon, icon, 52, 27, 9, 9, 256, 256, 0xffffffffu);
        }
        if (i * 2 + 1 == food) {
            context.image(kIcons, x, rowY, icon, icon, 61, 27, 9, 9, 256, 256, 0xffffffffu);
        }
    }

    // Java armor row: shares the bubble row (one above hearts/food) on the
    // left group; icons.png sprites bg (16,9), half (25,9), full (34,9).
    int armor = 0;
    if (playerInventory_) {
        for (int i = 0; i < inventory::PlayerInventory::ARMOR_SIZE; ++i) {
            const inventory::ItemStack& stack = playerInventory_->getSlotByIndex(
                inventory::PlayerInventory::ARMOR_BASE + i);
            if (stack.isEmpty()) continue;
            if (const item::Item* itemObj =
                    inventory::ItemRegistry::itemForId(stack.item)) {
                armor += itemObj->getArmorPoints();
            }
        }
    }
    if (armor > 0) {
        const int armorY = rowY - 30;
        for (int i = 0; i < 10; ++i) {
            const int x = heartX0 + i * step;
            context.image(kIcons, x, armorY, icon, icon, 16, 9, 9, 9, 256, 256, 0xffffffffu);
            if (i * 2 + 1 < armor) {
                context.image(kIcons, x, armorY, icon, icon, 34, 9, 9, 9, 256, 256, 0xffffffffu);
            }
            if (i * 2 + 1 == armor) {
                context.image(kIcons, x, armorY, icon, icon, 25, 9, 9, 9, 256, 256, 0xffffffffu);
            }
        }
    }

    // Java air bubbles: one row above the status bars, right-aligned at n.
    // Drawn while submerged or while air regenerates (air < maxAir).
    // ac = ceil((air-2)*10/maxAir) full bubbles, ad = remainder half bubbles.
    if (air_ < 300) {
        const int bubbleY = rowY - 30; // Java t = o - 10, one row up at 3x
        const int full = static_cast<int>(std::ceil((air_ - 2) * 10.0 / 300.0));
        const int total = static_cast<int>(std::ceil(air_ * 10.0 / 300.0));
        const int half = total - full;
        for (int i = 0; i < full + half; ++i) {
            const int x = foodRight - icon - i * step;
            const int u = i < full ? 16 : 25;
            context.image(kIcons, x, bubbleY, icon, icon, u, 18, 9, 9, 256, 256, 0xffffffffu);
        }
    }
    (void)saturation_;
}

} // namespace Client::Gui::Hud
