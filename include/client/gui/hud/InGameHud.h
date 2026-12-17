#pragma once

#include "inventory/PlayerInventory.h"
#include "client/gui/Screen.h"

#include <cstdint>
#include <deque>
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace Render { class Window; }
namespace client { class ClientPlayerEntity; }

namespace Client::Gui::Hud {

/**
 * InGameHud following Java's InGameHud
 * Renders hotbar, health, food, and other HUD elements
 */
class InGameHud {
public:
    InGameHud(std::shared_ptr<inventory::PlayerInventory> playerInventory);

    void render(const DrawContext& context, int screenWidth, int screenHeight);
    void tick();

    // Server-synced vitals (HealthUpdateS2CPacket).
    void setVitals(float health, int food, float saturation, int air);
    // Server-synced experience (ExperienceBarUpdateS2CPacket).
    void setExperience(float progress, int level, int totalExperience);
    // Java: renderStatusBars only runs when the interaction manager reports
    // status bars (survival/adventure), never in creative/spectator.
    void setStatusBarsVisible(bool visible) { statusBarsVisible_ = visible; }
    // Java InGameHud.render: spectator mode swaps the item hotbar for the
    // SpectatorHud bar (same widgets.png sprites, empty command slots).
    void setSpectator(bool spectator) { spectator_ = spectator; }
    // Java AttackIndicator.CROSSHAIR: provider returns the player's
    // attack-charge progress (0..1); a bar is drawn under the crosshair
    // while < 1.
    void setAttackProgressProvider(std::function<float()> provider) {
        attackProgressProvider_ = std::move(provider);
    }

    // Java ClientBossBar: one entry per boss-bar uuid received via
    // BossBarS2CPacket. applyBossBar mirrors the packet actions.
    void applyBossBar(std::int64_t uuid, std::uint8_t action,
                      const std::string& title, float health, std::uint8_t color,
                      std::uint8_t style = 0, std::uint8_t flags = 0);

    // Java InGameHud.renderScoreboardSidebar: one row per score of the
    // objective shown in display slot 1. name is a §-formatted string.
    struct ScoreboardEntry {
        std::string name;
        std::int32_t score = 0;
        bool hearts = false;
    };
    void setScoreboard(const std::string& title,
                       std::vector<ScoreboardEntry> entries) {
        scoreboardTitle_ = title;
        scoreboardEntries_ = std::move(entries);
    }

    // Java AdvancementToast/ToastManager: queue an advancement-earned toast
    // (icon + §-formatted title + frame) shown top-right like vanilla's
    // toasts.png widget — 160x32 scaled 2x, slide-in/out over 600ms.
    void pushAdvancementToast(const inventory::ItemStack& icon,
                              const std::string& title, int frame);

    // Java ClientPlayNetworkHandler.onTitle -> InGameHud.setTitles /
    // setOverlayMessage / setDefaultTitleFade. action ordinals match
    // TitleS2CPacket.Action: 0=title 1=subtitle 2=actionbar 3=times
    // 4=clear 5=reset. `title` is §-formatted; fadeIn/stay/fadeOut are
    // ticks (-1 keeps the current value, Java TIMES semantics).
    void applyTitle(int action, const std::string& title, int fadeIn,
                    int stay, int fadeOut);

private:
    void renderHotbar(const DrawContext& context, int screenWidth, int screenHeight);
    // Java InGameHud.renderHeldItemTooltip: the held item's name (and
    // enchant/book info lines) shown above the hotbar.
    void renderHeldItemTooltip(const DrawContext& context, int screenWidth, int screenHeight);
    void renderSpectatorBar(const DrawContext& context, int screenWidth, int screenHeight);
    void renderStatusBars(const DrawContext& context, int screenWidth, int screenHeight);
    void renderExperienceBar(const DrawContext& context, int screenWidth, int screenHeight);
    void renderBossBars(const DrawContext& context, int screenWidth, int screenHeight);
    void renderScoreboardSidebar(const DrawContext& context, int screenWidth, int screenHeight);
    void renderAdvancementToasts(const DrawContext& context, int screenWidth, int screenHeight);
    // Java InGameHud status-effect icons: one row per active effect at the
    // top-right — name + level numeral + remaining time, tinted by kind.
    void renderStatusEffects(const DrawContext& context, int screenWidth, int screenHeight);
    // Java InGameHud title/subtitle (4x/2x centered, fade in/stay/out)
    // and overlayMessage (actionbar above the hotbar, 60-tick fade).
    void renderTitleAndSubtitle(const DrawContext& context, int screenWidth, int screenHeight);
    void renderOverlayMessage(const DrawContext& context, int screenWidth, int screenHeight);

    struct BossBarEntry {
        std::string title;
        float health = 1.0f;
        std::uint8_t color = 0;
        std::uint8_t style = 0;   // BossBarS2CPacket::Style
        std::uint8_t flags = 0;   // darkenSky|dragonMusic|thickenFog
    };
    std::map<std::int64_t, BossBarEntry> bossBars_;
    std::string scoreboardTitle_;
    std::vector<ScoreboardEntry> scoreboardEntries_;

    struct AdvancementToast {
        inventory::ItemStack icon;
        std::string title;      // §-formatted
        int frame = 0;          // Java AdvancementFrame: 0 task, 1 challenge, 2 goal
        std::int64_t startMs = 0;
    };
    std::deque<AdvancementToast> advancementToasts_;

    // Java InGameHud title state: title/subtitle Text + the tick timers
    // (defaults 10/70/20 like setDefaultTitleFade) and the actionbar
    // overlayMessage (60-tick display, alpha fades over the last 20).
    std::string titleText_;
    std::string subtitleText_;
    std::string overlayMessage_;
    int overlayRemaining_ = 0;
    int titleTotalTicks_ = 0;
    int titleFadeInTicks_ = 10;
    int titleRemainTicks_ = 70;
    int titleFadeOutTicks_ = 20;

    std::shared_ptr<inventory::PlayerInventory> playerInventory_;
    // Java InGameHud.currentStack/heldItemTooltipFade: the name overlay
    // flashes for 40 ticks when the held item changes.
    inventory::ItemStack heldStack_;
    int heldItemTooltipFade_ = 0;
    float health_ = 20.0f;
    int food_ = 20;
    float saturation_ = 5.0f;
    int air_ = 300;
    float experienceProgress_ = 0.0f;
    int experienceLevel_ = 0;
    int totalExperience_ = 0;
    bool statusBarsVisible_ = true;
    bool spectator_ = false;
    std::function<float()> attackProgressProvider_;
    // Java InGameHud field_2014/field_2033/field_2032: health shown through the
    // flash pass lags the server value briefly so lost hearts linger, and the
    // row blinks while the transition timer is active.
    int ticks_ = 0;
    int flashHealth_ = 20;
    int healthFlashEndTick_ = -1;
    bool healthCatchUpPending_ = false;
    std::int64_t lastHealthChangeMs_ = 0;
};

} // namespace Client::Gui::Hud
