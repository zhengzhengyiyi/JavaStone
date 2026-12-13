#pragma once

#include "client/gui/Screen.h"

#include "client/gui/GuiListBox.h"
#include "world/WorldGenSettings.h"

#include <functional>
#include <memory>
#include <string>

namespace Client::Gui {

class PresetsScreen;

// Java CustomizeFlatLevelScreen: layer list (top-first like Java's
// reversed getLayers() indexing), Remove Layer, Presets and Done/Cancel.
// Edits a FlatWorldOptions copy; Done hands it back through onApply.
class CustomizeFlatLevelScreen final : public Screen {
public:
    using OpenScreenHandler = std::function<void(std::shared_ptr<Screen>)>;
    using ApplyHandler = std::function<void(const world::FlatWorldOptions&)>;

    CustomizeFlatLevelScreen(std::shared_ptr<Screen> parent,
                             OpenScreenHandler openScreen,
                             world::FlatWorldOptions config,
                             ApplyHandler onApply);

    void setSelf(std::shared_ptr<Screen> self);
    // Java PresetsScreen writes the chosen config straight into the
    // customize screen's config (method_29054).
    void setConfig(const world::FlatWorldOptions& config);
    const world::FlatWorldOptions& config() const { return config_; }

    void init(int width, int height) override;
    void render(const DrawContext& context, double mouseX, double mouseY) override;
    bool mouseClicked(double mouseX, double mouseY, int button) override;
    bool mouseScrolled(double amount) override;
    bool keyPressed(int key) override;

protected:
    void initWidgets() override;

private:
    DrawContext virtualContext(const DrawContext& context) const;
    void refreshLayerList();
    void removeSelectedLayer();
    void openPresets();
    void confirm();
    void cancel();

    std::shared_ptr<Screen> parent_;
    OpenScreenHandler openScreen_;
    ApplyHandler onApply_;
    std::weak_ptr<Screen> self_;

    world::FlatWorldOptions config_;

    float uiScale_ = 1.0f;
    int uiWidth_ = 854;
    int uiHeight_ = 480;
    int uiTextScale() const { return std::max(1, static_cast<int>(std::lround(uiScale_))); }

    GuiListBox layerList_;
    std::shared_ptr<ButtonWidget> removeLayerButton_;
};

} // namespace Client::Gui
