#include "client/gui/hud/InGameHud.h"
#include "client/MapTextureCache.h"
#include "block/Blocks.h"
#include "inventory/ItemRegistry.h"
#include "item/Item.h"

#include <algorithm>
#include <chrono>
#include <cmath>

namespace Client::Gui::Hud {
namespace {

std::int64_t nowMs() {
    return std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::steady_clock::now().time_since_epoch()).count();
}

} // namespace

InGameHud::InGameHud(std::shared_ptr<inventory::PlayerInventory> playerInventory)
    : playerInventory_(playerInventory) {
}

void InGameHud::setVitals(float health, int food, float saturation, int air) {
    const int oldHealth = static_cast<int>(std::ceil(health_));
    const int newHealth = static_cast<int>(std::ceil(health));
    if (newHealth != oldHealth) {
        // Java: damage keeps the old health flashing longer (20 ticks),
        // healing blinks the containers for 10 ticks.
        healthFlashEndTick_ = ticks_ + (newHealth < oldHealth ? 20 : 10);
        healthCatchUpPending_ = true;
        lastHealthChangeMs_ = nowMs();
    }
    health_ = health;
    food_ = food;
    saturation_ = saturation;
    air_ = air;
}

void InGameHud::setExperience(float progress, int level, int totalExperience) {
    experienceProgress_ = progress;
    experienceLevel_ = level;
    totalExperience_ = totalExperience;
}

void InGameHud::render(const DrawContext& context, int screenWidth, int screenHeight) {
    // Java InGameHud.render: spectator mode renders the SpectatorHud bar
    // instead of the item hotbar.
    if (spectator_) {
        renderSpectatorBar(context, screenWidth, screenHeight);
    } else {
        renderHotbar(context, screenWidth, screenHeight);
    }
    // Java InGameHud.renderBossBar — boss bars stack at the top center.
    renderBossBars(context, screenWidth, screenHeight);
    // Java InGameHud.renderStatusBars — survival/adventure only.
    if (statusBarsVisible_) {
        renderStatusBars(context, screenWidth, screenHeight);
        // Java hasExperienceBar = isSurvivalLike. Vanilla only draws once
        // XP data exists; we keep the empty bar visible so the element is
        // always present in survival/adventure.
        renderExperienceBar(context, screenWidth, screenHeight);
    }
}

void InGameHud::renderExperienceBar(const DrawContext& context, int screenWidth, int screenHeight) {
    // Port of Java InGameHud.renderExperienceBar. Java draws at
    // i = scaledWidth/2 - 91, m = scaledHeight - 32 + 3 with sprites
    // icons.png (0,64) bg 182x5 and (0,69) progress; level text is green
    // (8453920) with a black outline, centered above the bar.
    if (!context.image) return;

    constexpr const char* kIcons = "minecraft/textures/gui/icons.png";
    constexpr int kScale = 3;
    const int barX = screenWidth / 2 - 91 * kScale;
    const int barY = screenHeight - (32 - 3) * kScale;

    const int progressPx = static_cast<int>(experienceProgress_ * 183.0f);
    context.image(kIcons, barX, barY, 182 * kScale, 5 * kScale,
                  0, 64, 182, 5, 256, 256, 0xffffffffu);
    if (progressPx > 0) {
        context.image(kIcons, barX, barY, progressPx * kScale, 5 * kScale,
                      0, 69, progressPx, 5, 256, 256, 0xffffffffu);
    }

    if (experienceLevel_ > 0 && context.text) {
        const std::string levelText = std::to_string(experienceLevel_);
        constexpr int kTextScale = 2;
        // Approximate text width at 2x scale for centering (Java measures the
        // font precisely; this matches the ~4px-per-char average at this size).
        const int textWidth = static_cast<int>(levelText.size()) * 8 * kTextScale;
        const int textX = screenWidth / 2 - textWidth / 2;
        const int textY = screenHeight - (31 + 4) * kScale;
        for (const auto [dx, dy] : {std::pair{-2, 0}, {2, 0}, {0, -2}, {0, 2}}) {
            context.text(levelText, textX + dx * kTextScale, textY + dy * kTextScale,
                         0x000000u, false, kTextScale);
        }
        context.text(levelText, textX, textY, 0x80FF20u, false, kTextScale);
    }
}

void InGameHud::applyBossBar(std::int64_t uuid, std::uint8_t action,
                             const std::string& title, float health, std::uint8_t color,
                             std::uint8_t style) {
    // Mirrors Java ClientBossBar packet handling.
    switch (action) {
        case 0:  // ADD
            bossBars_[uuid] = {title, std::clamp(health, 0.0f, 1.0f), color, style};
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
        case 5:  // UPDATE_STYLE
            if (auto it = bossBars_.find(uuid); it != bossBars_.end())
                it->second.style = style;
            break;
        default:
            break;
    }
}

void InGameHud::renderBossBars(const DrawContext& context, int screenWidth, int screenHeight) {
    // Port of Java BossBarHud.render/renderBossBar: the bar is drawn from
    // textures/gui/bars.png — background row at color*10, notched overlay
    // at 80+(style-1)*10, progress strips offset +5 and clipped to
    // percent*183 source px. 182x5 GUI px drawn at 3x like the hotbar.
    if (bossBars_.empty() || !context.image || !context.text) return;

    constexpr int kScale = 3;
    constexpr int kBarW = 182 * kScale;   // 546
    constexpr int kBarH = 5 * kScale;     // 15
    constexpr const char* kBarTexture = "minecraft/textures/gui/bars.png";
    const int barX = screenWidth / 2 - kBarW / 2;
    int y = 12 * kScale;

    for (const auto& [uuid, bar] : bossBars_) {
        (void)uuid;
        const int color = std::clamp<int>(bar.color, 0, 6);
        const int style = std::clamp<int>(bar.style, 0, 4);
        context.image(kBarTexture, barX, y, kBarW, kBarH,
                      0, color * 10, 182, 5, 256, 256, 0xFFFFFFFFu);
        const int overlayV = style == 0 ? -1 : 80 + (style - 1) * 10;
        if (overlayV >= 0) {
            context.image(kBarTexture, barX, y, kBarW, kBarH,
                          0, overlayV, 182, 5, 256, 256, 0xFFFFFFFFu);
        }
        const int progress = static_cast<int>(bar.health * 183.0f);
        if (progress > 0) {
            context.image(kBarTexture, barX, y, progress * kScale, kBarH,
                          0, color * 10 + 5, progress, 5, 256, 256, 0xFFFFFFFFu);
            if (overlayV >= 0) {
                context.image(kBarTexture, barX, y, progress * kScale, kBarH,
                              0, overlayV + 5, progress, 5, 256, 256, 0xFFFFFFFFu);
            }
        }
        // Title centered above the bar (Java: y - 9 GUI px, white w/ shadow
        // handled by the text pipeline).
        constexpr int kTitleScale = 2;
        context.text(bar.title, screenWidth / 2, y - 9 * kScale,
                     0xFFFFFFFFu, true, kTitleScale);
        y += (10 + 9) * kScale;   // Java: j += 10 + fontHeight
    }
}

void InGameHud::tick() {
    ++ticks_;
    // Java catches field_2033 up to the live health ~1s after the last change;
    // until then flashHealth_ keeps drawing the pre-change hearts.
    if (healthCatchUpPending_ && nowMs() - lastHealthChangeMs_ > 1000) {
        flashHealth_ = static_cast<int>(std::ceil(health_));
        healthCatchUpPending_ = false;
        lastHealthChangeMs_ = nowMs();
    }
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
            // filled_map shows its live map texture like Java's MapRenderer.
            bool drewMap = false;
            if (stack.mapId >= 0) {
                if (const auto* def = inventory::ItemRegistry::byId(stack.item);
                    def && def->identifier == "minecraft:filled_map") {
                    const std::string mapPath = Client::mapIconPath(stack.mapId);
                    if (!mapPath.empty() && context.image) {
                        context.image(mapPath, slotX, slotY - 8, 48, 48,
                                      0, 0, 128, 128, 128, 128, 0xffffffffu);
                        drewMap = true;
                    }
                }
            }
            if (!drewMap) {
            const inventory::ItemIcon icon = inventory::iconForItem(stack.item);
            if (icon.blockCube && context.blockItem) {
                context.blockItem(icon.block.top, icon.block.xSide, icon.block.zSide,
                                  slotX + 5, slotY - 5, 44);
            } else if (!icon.sprite.empty() && context.image) {
                context.image(icon.sprite, slotX, slotY - 8, 48, 48,
                              0, 0, 16, 16, 16, 16, 0xffffffffu);
            }
            }
            
            // Render item count if > 1
            if (stack.count > 1 && context.text) {
                context.text(std::to_string(stack.count), slotX + 30, slotY + 30, 0xFFFFFFFF, false, 1);
            }
        }
    }
}

void InGameHud::renderSpectatorBar(const DrawContext& context, int screenWidth, int screenHeight) {
    // Port of Java SpectatorHud.renderSpectatorMenu: same widgets.png
    // background (0,0,182,22) and selection sprite (0,22,24,22) as the
    // hotbar, but the slots hold spectator commands — we have no spectator
    // menu yet, so the bar renders empty like Java's blank commands.
    int hotbarX = screenWidth / 2 - 273;
    int hotbarY = screenHeight - 66;

    if (context.image) {
        context.image("minecraft/textures/gui/widgets.png",
                      hotbarX, hotbarY, 546, 66,
                      0, 0, 182, 22,
                      256, 256,
                      0xffffffffu);
        int selectedSlotX = hotbarX - 3 + playerInventory_->getSelectedSlot() * 60;
        context.image("minecraft/textures/gui/widgets.png",
                      selectedSlotX, hotbarY - 3, 72, 66,
                      0, 22, 24, 22,
                      256, 256,
                      0xffffffffu);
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
    // Java blinks the empty-heart sprite and draws the transition health
    // (field_2033) with the flash sprites while field_2032 is active.
    const int heartX0 = screenWidth / 2 - 273;
    const int flashHealth = std::clamp(flashHealth_, 0, 20);
    const bool healthFlash = healthFlashEndTick_ > ticks_ &&
        ((healthFlashEndTick_ - ticks_) / 3) % 2 == 1;
    for (int i = 0; i < 10; ++i) {
        const int x = heartX0 + i * step;
        context.image(kIcons, x, rowY, icon, icon, healthFlash ? 25 : 16, 0, 9, 9, 256, 256, 0xffffffffu);
        if (healthFlash) {
            if (i * 2 + 1 < flashHealth) {
                context.image(kIcons, x, rowY, icon, icon, 70, 0, 9, 9, 256, 256, 0xffffffffu);
            }
            if (i * 2 + 1 == flashHealth) {
                context.image(kIcons, x, rowY, icon, icon, 79, 0, 9, 9, 256, 256, 0xffffffffu);
            }
        }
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
