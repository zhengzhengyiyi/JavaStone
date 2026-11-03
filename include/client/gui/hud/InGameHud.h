#pragma once

#include "inventory/PlayerInventory.h"
#include "client/gui/Screen.h"

#include <memory>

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

private:
    void renderHotbar(const DrawContext& context, int screenWidth, int screenHeight);

    std::shared_ptr<inventory::PlayerInventory> playerInventory_;
};

} // namespace Client::Gui::Hud
