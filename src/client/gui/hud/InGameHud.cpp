#include "client/gui/hud/InGameHud.h"
#include "client/MapTextureCache.h"
#include "client/ItemCooldowns.h"
#include "client/StatusEffects.h"
#include "effect/StatusEffect.h"
#include "client/gui/screen/ingame/AbstractInventoryScreen.h"
#include "block/Blocks.h"
#include "inventory/ItemRegistry.h"
#include "item/Item.h"
#include "util/text/TranslationStorage.h"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cmath>
#include <sstream>
#include <vector>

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
        // Java InGameHud.renderHeldItemTooltip — held item name/info above
        // the hotbar (survival/adventure only in Java; we show it whenever
        // the hotbar is up).
        renderHeldItemTooltip(context, screenWidth, screenHeight);
    }
    // Java InGameHud.renderBossBar — boss bars stack at the top center.
    renderBossBars(context, screenWidth, screenHeight);
    // Java InGameHud.renderScoreboardSidebar — objective scores, right edge.
    renderScoreboardSidebar(context, screenWidth, screenHeight);
    // Java AttackIndicator.CROSSHAIR (InGameHud.renderCrosshair): dark
    // backing sprite + fill sprite from icons.png at (w/2-8, h/2+9) GUI px,
    // drawn 3x here. Source rects stay in texture pixels.
    if (attackProgressProvider_ && context.image) {
        const float prog = attackProgressProvider_();
        if (prog >= 0.0f && prog < 1.0f) {
            const int bx = screenWidth / 2 - 24;
            const int by = screenHeight / 2 + 27;
            context.image("minecraft/textures/gui/icons.png",
                          bx, by, 48, 12,
                          36, 94, 16, 4,
                          256, 256, 0xCCffffffu);
            // Java l = (int)(progress * 17) texture px of the fill sprite.
            const int l = static_cast<int>(prog * 17.0f);
            if (l > 0) {
                context.image("minecraft/textures/gui/icons.png",
                              bx, by, l * 3, 12,
                              52, 94, l, 4,
                              256, 256, 0xCCffffffu);
            }
        }
    }
    // Java ToastManager — queued advancement-earned toasts, top-right.
    renderAdvancementToasts(context, screenWidth, screenHeight);
    // Java InGameHud title/subtitle — center screen with fade.
    renderTitleAndSubtitle(context, screenWidth, screenHeight);
    // Java InGameHud overlayMessage — actionbar above the hotbar.
    renderOverlayMessage(context, screenWidth, screenHeight);
    // Java InGameHud status-effect icons, top-right under the toasts.
    renderStatusEffects(context, screenWidth, screenHeight);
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

    if (context.text) {
        const std::string levelText = std::to_string(experienceLevel_);
        constexpr int kTextScale = 2;
        const int textWidth = context.textWidth
            ? context.textWidth(levelText, kTextScale)
            : static_cast<int>(levelText.size()) * 8 * kTextScale;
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
                             std::uint8_t style, std::uint8_t flags) {
    // Mirrors Java ClientBossBar packet handling.
    switch (action) {
        case 0:  // ADD
            bossBars_[uuid] = {title, std::clamp(health, 0.0f, 1.0f), color,
                               style, flags};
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
        case 6:  // UPDATE_PROPERTIES
            if (auto it = bossBars_.find(uuid); it != bossBars_.end())
                it->second.flags = flags;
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

void InGameHud::renderScoreboardSidebar(const DrawContext& context,
                                        int screenWidth, int screenHeight) {
    // Port of Java InGameHud.renderScoreboardSidebar: right-edge panel —
    // objective display name as a centered title row, then one row per
    // score with the entry name left and the value right-aligned. Hidden
    // entirely when the server hasn't populated any scores.
    if (scoreboardTitle_.empty() || scoreboardEntries_.empty() ||
        !context.text || !context.textWidth || !context.fill) return;

    constexpr int kScale = 2;
    constexpr int kPadX = 4;
    constexpr int kRowH = 18;
    constexpr int kGap = 2;

    struct Row {
        std::string name;
        std::string value;
        bool title = false;
    };
    std::vector<Row> rows;
    rows.push_back({scoreboardTitle_, {}, true});
    for (const auto& entry : scoreboardEntries_) {
        rows.push_back({entry.name, std::to_string(entry.score), false});
    }

    int maxWidth = 0;
    for (const auto& row : rows) {
        int w = context.textWidth(row.name, kScale);
        if (!row.title) w += kPadX + context.textWidth(row.value, kScale);
        maxWidth = std::max(maxWidth, w);
    }
    const int panelW = maxWidth + 2 * kPadX;
    const int panelX = screenWidth - panelW - 4;
    int y = 10;

    for (const auto& row : rows) {
        context.fill(panelX, y, panelW, kRowH - kGap, 0x50000000u);
        if (row.title) {
            const int tw = context.textWidth(row.name, kScale);
            context.text(row.name, panelX + (panelW - tw) / 2, y + 1,
                         0xFFFFFFFFu, false, kScale);
        } else {
            context.text(row.name, panelX + kPadX, y + 1,
                         0xFFFFFFFFu, false, kScale);
            const int vw = context.textWidth(row.value, kScale);
            context.text(row.value, panelX + panelW - kPadX - vw, y + 1,
                         0xFFFFFFFFu, false, kScale);
        }
        y += kRowH;
    }
}

void InGameHud::pushAdvancementToast(const inventory::ItemStack& icon,
                                     const std::string& title, int frame) {
    // Java ToastManager: toasts queue (max 5 visible) and each lives
    // ~5s before sliding out.
    constexpr std::size_t kMaxQueued = 5;
    if (advancementToasts_.size() >= kMaxQueued) advancementToasts_.pop_front();
    advancementToasts_.push_back({icon, title, frame, nowMs()});
}

void InGameHud::renderAdvancementToasts(const DrawContext& context,
                                        int screenWidth, int screenHeight) {
    if (advancementToasts_.empty() || !context.text || !context.textWidth ||
        !context.image) return;

    // Java AdvancementToast: 160x32 widget from textures/gui/toasts.png
    // (region 0,0,160,32), icon at (8,8), header "advancements.toast.<frame>"
    // at (30,7) in the frame color, title at (30,18). Rendered at 2x to
    // match this HUD's scale -> 320x64.
    constexpr std::int64_t kShowMs = 5000;
    constexpr std::int64_t kSlideMs = 600;
    constexpr int kScale = 2;
    constexpr int kToastW = 160 * kScale;
    constexpr int kToastH = 32 * kScale;
    constexpr int kPitch = kToastH + 2 * kScale;
    const std::int64_t now = nowMs();
    static const char* const kFrameNames[] = {"task", "challenge", "goal"};

    int slot = 0;
    for (auto it = advancementToasts_.begin(); it != advancementToasts_.end();) {
        const std::int64_t age = now - it->startMs;
        if (age >= kShowMs + kSlideMs) {
            it = advancementToasts_.erase(it);
            continue;
        }
        // Java Entry.getDissapearProgress: slide in over the first 600ms,
        // hold, then slide back out over the last 600ms.
        int slide = 0; // px the toast is pushed off-screen to the right
        if (age < kSlideMs) {
            slide = static_cast<int>(
                (kSlideMs - age) * kToastW / kSlideMs);
        } else if (age >= kShowMs) {
            slide = static_cast<int>(
                (age - kShowMs) * kToastW / kSlideMs);
        }
        const int toastX = screenWidth - kToastW - slide;
        const int toastY = 4 + slot * kPitch;
        context.image("minecraft/textures/gui/toasts.png",
                      toastX, toastY, kToastW, kToastH,
                      0, 0, 160, 32,
                      256, 256,
                      0xffffffffu);

        const int frame = it->frame >= 0 && it->frame <= 2 ? it->frame : 0;
        // Java: CHALLENGE header is 0xFF88FF, everything else 0xFFFF00.
        const unsigned int headerColor =
            frame == 1 ? 0xffff88ffu : 0xffffff00u;
        const std::string header = Texts::I18n::translate(
            std::string("advancements.toast.") + kFrameNames[frame]);
        context.text(header, toastX + 30 * kScale, toastY + 7 * kScale,
                     headerColor, false, kScale);

        // Java wraps the title to 125px (native) — wrap at 240px here.
        std::vector<std::string> lines;
        {
            std::string word, cur;
            const auto flush = [&]() {
                if (!cur.empty()) { lines.push_back(cur); cur.clear(); }
            };
            std::istringstream in(it->title);
            while (in >> word) {
                const std::string cand =
                    cur.empty() ? word : cur + " " + word;
                if (!cur.empty() &&
                    context.textWidth(cand, kScale) > 240) {
                    flush();
                    cur = word;
                } else {
                    cur = cand;
                }
            }
            flush();
            if (lines.empty()) lines.push_back(it->title);
        }
        // Single-line titles sit at y=18; multi-line blocks center
        // vertically like Java's l = 16 - size*fontHeight/2 layout.
        const int lineH = 9 * kScale;
        int ty = lines.size() == 1
            ? toastY + 18 * kScale
            : toastY + (kToastH - static_cast<int>(lines.size()) * lineH) / 2;
        for (const auto& line : lines) {
            context.text(line, toastX + 30 * kScale, ty,
                         0xffffffffu, false, kScale);
            ty += lineH;
        }

        Client::Gui::Screens::InGame::AbstractInventoryScreen::drawItemIcon(
            context, it->icon, toastX + 8 * kScale, toastY + 8 * kScale,
            16 * kScale);
        ++slot;
        ++it;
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
    // Java InGameHud.tick: the held-item name overlay re-fades for 40
    // ticks whenever the selected stack's item or name changes.
    const inventory::ItemStack held =
        playerInventory_->getStack(playerInventory_->getSelectedSlot());
    if (held.isEmpty()) {
        heldItemTooltipFade_ = 0;
    } else if (heldStack_.isEmpty() || held.item != heldStack_.item ||
               held.customName != heldStack_.customName) {
        heldItemTooltipFade_ = 40;
    } else if (heldItemTooltipFade_ > 0) {
        --heldItemTooltipFade_;
    }
    heldStack_ = held;
    // Java InGameHud.tick: title total and overlay remaining count down.
    if (titleTotalTicks_ > 0) --titleTotalTicks_;
    if (overlayRemaining_ > 0) --overlayRemaining_;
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
            if (icon.blockCube && context.blockModel && !icon.blockModelName.empty()) {
                context.blockModel(icon.blockModelName, slotX, slotY - 8, 48);
            } else if (icon.blockCube && context.blockItem) {
                context.blockItem(icon.block.top, icon.block.xSide, icon.block.zSide,
                                  slotX + 5, slotY - 5, 44);
            } else if (!icon.sprite.empty() && context.image) {
                context.image(icon.sprite, slotX, slotY - 8, 48, 48,
                              0, 0, 16, 16, 16, 16, 0xffffffffu);
            } else if (context.builtinItem) {
                context.builtinItem(stack.item, slotX, slotY - 8, 48);
            }
            }

            // Java ItemStack.hasGlint — enchanted hotbar items shimmer too.
            if (!drewMap &&
                Client::Gui::Screens::InGame::AbstractInventoryScreen::
                    stackHasGlint(stack)) {
                Client::Gui::Screens::InGame::AbstractInventoryScreen::
                    drawItemGlint(context, slotX, slotY - 8, 48);
            }

            // Java ItemRenderer cooldown overlay: translucent white fill
            // sweeping up the item as the use-cooldown elapses.
            const float cd = client::ItemCooldowns::progress(stack.item);
            if (cd > 0.0f && context.fill) {
                const int top = slotY - 8 +
                    static_cast<int>(std::floor(48.0f * (1.0f - cd)));
                const int h = static_cast<int>(std::ceil(48.0f * cd));
                if (h > 0) context.fill(slotX, top, 48, h, 0x7fffffffU);
            }

            // Java ItemRenderer.renderGuiItemOverlay durability strip.
            Client::Gui::Screens::InGame::AbstractInventoryScreen::
                drawItemDurabilityBar(context, stack, slotX, slotY - 8, 48);

            // Render item count if > 1 (scale-2 glyphs, bottom-right of icon)
            if (stack.count > 1 && context.text) {
                const std::string countText = std::to_string(stack.count);
                const int countW = context.textWidth
                    ? context.textWidth(countText, 2)
                    : static_cast<int>(countText.size()) * 12;
                const int countX = slotX + 48 - countW;
                const int countY = slotY + 24;
                // Java FontRenderer.drawStringWithShadow: dark offset copy
                // first so the count stays readable on light icons.
                context.text(countText, countX + 2, countY + 2,
                             0xFF3F3F3Fu, false, 2);
                context.text(countText, countX, countY,
                             0xFFFFFFFF, false, 2);
            }
        }
    }
}

void InGameHud::renderHeldItemTooltip(const DrawContext& context,
                                      int screenWidth, int screenHeight) {
    // Port of Java InGameHud.renderHeldItemTooltip, extended to show the
    // full tooltip lines (enchants, book author/generation) like the
    // inventory tooltip when the held stack carries that info.
    if (!context.text || !context.textWidth || !context.fill) return;
    const inventory::ItemStack& stack = heldStack_;
    if (stack.isEmpty()) return;

    const bool hasInfo =
        !stack.enchantments.empty() || !stack.storedEnchantments.empty() ||
        !stack.customName.empty() || !stack.bookTitle.empty() ||
        !stack.bookAuthor.empty() || !stack.bookPages.empty();

    int alpha = 255;
    if (!hasInfo) {
        // Java: name flashes for heldItemTooltipFade ticks after a switch,
        // alpha = fade * 256 / 10 clamped to 255.
        if (heldItemTooltipFade_ <= 0) return;
        alpha = static_cast<int>(heldItemTooltipFade_ * 256.0f / 10.0f);
        if (alpha > 255) alpha = 255;
        if (alpha <= 0) return;
    }

    constexpr int kScale = 2;
    constexpr int kLineH = 12;
    const auto lines =
        Client::Gui::Screens::InGame::AbstractInventoryScreen::
            tooltipLinesFor(stack, false);
    int maxW = 0;
    for (const auto& line : lines)
        maxW = std::max(maxW, context.textWidth(line.first, kScale));
    const int boxH = static_cast<int>(lines.size()) * kLineH + 6;
    // Java anchors the overlay just above the hotbar, centered.
    const int tx = (screenWidth - maxW) / 2 - 3;
    const int ty = screenHeight - 66 - boxH - 6;
    context.fill(tx, ty, maxW + 6, boxH, 0xF0100010u);
    int ly = ty + 3;
    for (const auto& line : lines) {
        const unsigned int color = hasInfo
            ? line.second
            : ((static_cast<unsigned int>(alpha) << 24) | 0x00FFFFFFu);
        context.text(line.first, tx + 3, ly, color, false, kScale);
        ly += kLineH;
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

    // Java absorption (golden) hearts: extra heart rows stack above the
    // health row, right-aligned; icons.png full (160,0), half (169,0).
    const float absorption = ::client::StatusEffects::absorptionHearts();
    if (absorption > 0.0f) {
        const int absY = rowY - 30;
        int halves = static_cast<int>(std::ceil(absorption));
        for (int i = 0; i < 10 && halves > 0; ++i) {
            const int x = heartX0 + (9 - i) * step; // right-aligned
            context.image(kIcons, x, absY, icon, icon, 16, 0, 9, 9, 256, 256, 0xffffffffu);
            if (i == 0 && (halves & 1)) {
                context.image(kIcons, x, absY, icon, icon, 169, 0, 9, 9, 256, 256, 0xffffffffu);
                halves -= 1;
            } else {
                context.image(kIcons, x, absY, icon, icon, 160, 0, 9, 9, 256, 256, 0xffffffffu);
                halves -= 2;
            }
        }
    }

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

    if (armor > 0) {
        // Java stacks armor above any extra (absorption) heart rows.
        const int armorY = rowY - 30 - (absorption > 0.0f ? 30 : 0);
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

void InGameHud::renderStatusEffects(const DrawContext& context,
                                    int screenWidth, int screenHeight) {
    // Port of Java InGameHud.renderStatusEffectOverlay (old-blit version):
    // one 24x24 slot per visible effect, right-aligned at the top edge on
    // a 25px pitch; the 18x18 mob_effect sprite sits at slot+3,+3. Like the
    // rest of this HUD everything is drawn at 3x Java scale (72px slot,
    // 54px icon, 9px inset). Effects with <= 200 ticks remaining blink
    // like Java's pulsing alpha.
    const auto effects = ::client::StatusEffects::list();
    if (effects.empty() || !context.image || !context.fill) return;

    int slot = 0;
    for (const auto& e : effects) {
        const effect::Id id = e.id;
        if (!effect::showsIcon(id)) continue;
        // Java: k = scaledWidth - 25 * ++i — first effect hugs the edge.
        const int k = screenWidth - 75 * (++slot);
        const int l = 3;
        // Java blits a dark 24x24 background from inventory.png; a flat
        // translucent fill approximates it.
        context.fill(k, l, 72, 72, 0x60000000u);
        // Java: duration <= 200 ticks pulses the icon alpha with a cosine.
        float alpha = 1.0f;
        if (e.durationTicks >= 0 && e.durationTicks <= 200) {
            const int m = 10 - e.durationTicks / 20;
            alpha = std::clamp(
                        static_cast<float>(e.durationTicks) / 10.0f / 5.0f *
                            0.5f,
                        0.0f, 0.5f) +
                    std::cos(static_cast<float>(e.durationTicks) *
                             static_cast<float>(M_PI) / 5.0f) *
                        std::clamp(static_cast<float>(m) / 10.0f * 0.25f,
                                   0.0f, 0.25f);
        }
        const unsigned int tint =
            (static_cast<unsigned int>(std::clamp(alpha, 0.0f, 1.0f) * 255.0f)
             << 24) |
            0x00FFFFFFu;
        const std::string tex =
            std::string("minecraft/textures/mob_effect/") +
            std::string(effect::name(id)) + ".png";
        context.image(tex, k + 9, l + 9, 54, 54, 0, 0, 18, 18, 18, 18,
                      tint);
    }
    (void)screenHeight;
}

void InGameHud::applyTitle(int action, const std::string& title,
                           int fadeIn, int stay, int fadeOut) {
    // Port of Java ClientPlayNetworkHandler.onTitle -> InGameHud
    // setTitles/setOverlayMessage/setDefaultTitleFade.
    switch (action) {
    case 0: // TITLE
        titleText_ = title;
        titleTotalTicks_ = titleFadeInTicks_ + titleRemainTicks_ +
                           titleFadeOutTicks_;
        break;
    case 1: // SUBTITLE — sets the subtitle only, like Java.
        subtitleText_ = title;
        break;
    case 2: // ACTIONBAR -> setOverlayMessage(text, false)
        overlayMessage_ = title;
        overlayRemaining_ = 60;
        break;
    case 3: // TIMES — -1 keeps the current value (Java packet fields).
        if (fadeIn >= 0) titleFadeInTicks_ = fadeIn;
        if (stay >= 0) titleRemainTicks_ = stay;
        if (fadeOut >= 0) titleFadeOutTicks_ = fadeOut;
        if (titleTotalTicks_ > 0) {
            titleTotalTicks_ = titleFadeInTicks_ + titleRemainTicks_ +
                               titleFadeOutTicks_;
        }
        break;
    case 4: // CLEAR -> setTitles(null, null, -1, -1, -1)
        titleText_.clear();
        subtitleText_.clear();
        titleTotalTicks_ = 0;
        break;
    case 5: // RESET -> clear + setDefaultTitleFade (10/70/20)
        titleText_.clear();
        subtitleText_.clear();
        titleTotalTicks_ = 0;
        titleFadeInTicks_ = 10;
        titleRemainTicks_ = 70;
        titleFadeOutTicks_ = 20;
        break;
    default:
        break;
    }
}

void InGameHud::renderTitleAndSubtitle(const DrawContext& context,
                                       int screenWidth, int screenHeight) {
    // Port of Java InGameHud.render title block: title at 4x, subtitle
    // at 2x, both centered on screen middle; alpha follows the
    // fade-in/stay/fade-out timers.
    if (!context.text || !context.textWidth) return;
    if (titleText_.empty() || titleTotalTicks_ <= 0) return;

    const int total = titleFadeInTicks_ + titleRemainTicks_ +
                      titleFadeOutTicks_;
    const int elapsed = total - titleTotalTicks_;
    int alpha = 255;
    if (titleTotalTicks_ > titleFadeOutTicks_ + titleRemainTicks_ &&
        titleFadeInTicks_ > 0) {
        // Fade-in: alpha ramps 0->255 over titleFadeInTicks.
        alpha = static_cast<int>(
            static_cast<float>(titleTotalTicks_) * 255.0f /
            static_cast<float>(titleFadeInTicks_));
    }
    if (titleTotalTicks_ <= titleFadeOutTicks_ && titleFadeOutTicks_ > 0) {
        // Fade-out: alpha ramps 255->0 over titleFadeOutTicks.
        alpha = static_cast<int>(
            static_cast<float>(elapsed) * 255.0f /
            static_cast<float>(titleFadeOutTicks_));
    }
    alpha = std::clamp(alpha, 0, 255);
    if (alpha <= 8) return;
    const unsigned int color =
        (static_cast<unsigned int>(alpha) << 24) | 0x00FFFFFFu;

    const int cx = screenWidth / 2;
    const int cy = screenHeight / 2;
    // Java: title 4x at y offset -10 (scaled) -> -40 px; subtitle 2x at
    // +5 (scaled) -> +10 px below center.
    const int titleW = context.textWidth(titleText_, 4);
    context.text(titleText_, cx - titleW / 2, cy - 40, color, false, 4);
    if (!subtitleText_.empty()) {
        const int subW = context.textWidth(subtitleText_, 2);
        context.text(subtitleText_, cx - subW / 2, cy + 10, color,
                     false, 2);
    }
}

void InGameHud::renderOverlayMessage(const DrawContext& context,
                                     int screenWidth, int screenHeight) {
    // Port of Java InGameHud overlayMessage block: centered above the
    // hotbar (screenHeight - 68 - 4), alpha = remaining*255/20 while
    // remaining > 0.
    if (overlayMessage_.empty() || overlayRemaining_ <= 0 ||
        !context.text || !context.textWidth) return;
    const int alpha = std::clamp(
        static_cast<int>(overlayRemaining_ * 255 / 20), 0, 255);
    if (alpha <= 8) return;
    const unsigned int color =
        (static_cast<unsigned int>(alpha) << 24) | 0x00FFFFFFu;
    const int w = context.textWidth(overlayMessage_, 1);
    context.text(overlayMessage_, screenWidth / 2 - w / 2,
                 screenHeight - 72, color, false, 1);
}

} // namespace Client::Gui::Hud
