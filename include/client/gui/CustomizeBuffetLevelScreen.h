#pragma once

#include "client/gui/Screen.h"

#include "client/gui/GuiListBox.h"

#include <functional>
#include <memory>
#include <string>

namespace Client::Gui {

// Java CustomizeBuffetLevelScreen: a scrollable list of every biome
// (sorted by display name) with Done/Cancel. Used by the single-biome
// world types on CreateWorldScreen's "Customize" button.
class CustomizeBuffetLevelScreen final : public Screen {
public:
    using OpenScreenHandler = std::function<void(std::shared_ptr<Screen>)>;
    using BiomeHandler = std::function<void(const std::string&)>;

    CustomizeBuffetLevelScreen(std::shared_ptr<Screen> parent,
                               OpenScreenHandler openScreen,
                               std::string currentBiome,
                               BiomeHandler onDone);

    void init(int width, int height) override;
    void render(const DrawContext& context, double mouseX, double mouseY) override;
    bool mouseClicked(double mouseX, double mouseY, int button) override;
    bool mouseScrolled(double amount) override;
    bool keyPressed(int key) override;

protected:
    void initWidgets() override;

private:
    DrawContext virtualContext(const DrawContext& context) const;
    void confirm();
    void cancel();

    std::shared_ptr<Screen> parent_;
    OpenScreenHandler openScreen_;
    BiomeHandler onDone_;
    std::string currentBiome_;

    float uiScale_ = 1.0f;
    int uiWidth_ = 854;
    int uiHeight_ = 480;
    int uiTextScale() const { return std::max(1, static_cast<int>(std::lround(uiScale_))); }

    GuiListBox biomeList_;
    std::vector<std::string> biomeNames_;   // sorted, parallel to list entries
    std::shared_ptr<ButtonWidget> confirmButton_;
};

} // namespace Client::Gui
