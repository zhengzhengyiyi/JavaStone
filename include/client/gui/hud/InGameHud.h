#pragma once

#include "inventory/PlayerInventory.h"
#include "client/gui/Screen.h"

#include <cstdint>
#include <map>
#include <memory>
#include <string>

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
    // Java: renderStatusBars only runs when the interaction manager reports
    // status bars (survival/adventure), never in creative/spectator.
    void setStatusBarsVisible(bool visible) { statusBarsVisible_ = visible; }

    // Java ClientBossBar: one entry per boss-bar uuid received via
    // BossBarS2CPacket. applyBossBar mirrors the packet actions.
    void applyBossBar(std::int64_t uuid, std::uint8_t action,
                      const std::string& title, float health, std::uint8_t color,
                      std::uint8_t style = 0);

private:
    void renderHotbar(const DrawContext& context, int screenWidth, int screenHeight);
    void renderStatusBars(const DrawContext& context, int screenWidth, int screenHeight);
    void renderBossBars(const DrawContext& context, int screenWidth, int screenHeight);

    struct BossBarEntry {
        std::string title;
        float health = 1.0f;
        std::uint8_t color = 0;
        std::uint8_t style = 0;   // BossBarS2CPacket::Style
    };
    std::map<std::int64_t, BossBarEntry> bossBars_;

    std::shared_ptr<inventory::PlayerInventory> playerInventory_;
    float health_ = 20.0f;
    int food_ = 20;
    float saturation_ = 5.0f;
    int air_ = 300;
    bool statusBarsVisible_ = true;
};

} // namespace Client::Gui::Hud
