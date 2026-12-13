#pragma once

#include "client/gui/Screen.h"

#include "client/gui/GuiListBox.h"
#include "world/WorldGenSettings.h"

#include <functional>
#include <memory>
#include <string>

namespace Client::Gui {

class CustomizeFlatLevelScreen;

// Java PresetsScreen: preset list + share-text field. "Use Preset" applies
// the selected preset (or the parsed share string) to the customize
// screen's config and returns to it.
class PresetsScreen final : public Screen {
public:
    using OpenScreenHandler = std::function<void(std::shared_ptr<Screen>)>;

    PresetsScreen(std::shared_ptr<CustomizeFlatLevelScreen> parent,
                  OpenScreenHandler openScreen);

    void init(int width, int height) override;
    void render(const DrawContext& context, double mouseX, double mouseY) override;
    bool mouseClicked(double mouseX, double mouseY, int button) override;
    bool mouseScrolled(double amount) override;
    bool keyPressed(int key) override;
    bool charTyped(char character) override;

protected:
    void initWidgets() override;

private:
    DrawContext virtualContext(const DrawContext& context) const;
    void selectPresetEntry();
    void usePreset();
    void cancel();
    void updateSelectButton();
    static world::FlatWorldOptions optionsFromPreset(const world::FlatPreset& preset);
    static std::string serializeOptions(const world::FlatWorldOptions& options);
    static world::FlatWorldOptions parseOptions(const std::string& text,
                                                const world::FlatWorldOptions& fallback);

    std::shared_ptr<CustomizeFlatLevelScreen> parent_;
    OpenScreenHandler openScreen_;

    float uiScale_ = 1.0f;
    int uiWidth_ = 854;
    int uiHeight_ = 480;
    int uiTextScale() const { return std::max(1, static_cast<int>(std::lround(uiScale_))); }

    GuiListBox presetList_;
    std::shared_ptr<TextFieldWidget> shareField_;
    std::shared_ptr<ButtonWidget> selectPresetButton_;
    // Java field_25044: the config a selected preset would produce.
    world::FlatWorldOptions pendingConfig_;
};

} // namespace Client::Gui
