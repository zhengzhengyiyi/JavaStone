#include "client/gui/CustomizeFlatLevelScreen.h"

#include "client/gui/PresetsScreen.h"
#include "util/text/TextPackage.h"

#include <algorithm>
#include <cmath>

namespace Client::Gui {
namespace {

std::string translated(const std::string& key) {
    return Texts::TranslatableText(key).getString();
}

std::string translatedWithArg(const std::string& key, const std::string& arg) {
    return Texts::TranslatableText(key, Texts::TranslatableText::Arguments{arg}).getString();
}

// Java FlatChunkGeneratorLayer block -> item name; our layers store
// namespaced block ids.
std::string blockDisplayName(const std::string& namespaced) {
    std::string suffix = namespaced;
    const auto colon = suffix.find(':');
    if (colon != std::string::npos) suffix = suffix.substr(colon + 1);
    const auto bracket = suffix.find('[');
    if (bracket != std::string::npos) suffix = suffix.substr(0, bracket);
    const std::string key = "block.minecraft." + suffix;
    const std::string value = Texts::TranslatableText(key).getString();
    return value == key ? suffix : value;
}

std::string baseBlockName(const std::string& layerBlock) {
    const auto bracket = layerBlock.find('[');
    return bracket == std::string::npos ? layerBlock : layerBlock.substr(0, bracket);
}

} // namespace

CustomizeFlatLevelScreen::CustomizeFlatLevelScreen(
        std::shared_ptr<Screen> parent, OpenScreenHandler openScreen,
        world::FlatWorldOptions config, ApplyHandler onApply)
    : Screen("createWorld.customize.flat.title"),
      parent_(std::move(parent)), openScreen_(std::move(openScreen)),
      onApply_(std::move(onApply)), config_(std::move(config)) {}

void CustomizeFlatLevelScreen::setSelf(std::shared_ptr<Screen> self) {
    self_ = self;
}

void CustomizeFlatLevelScreen::setConfig(const world::FlatWorldOptions& config) {
    config_ = config;
    refreshLayerList();
    if (removeLayerButton_) {
        removeLayerButton_->setActive(layerList_.selectedIndex() >= 0);
    }
}

void CustomizeFlatLevelScreen::init(int width, int height) {
    uiScale_ = std::max(0.5f, std::min(static_cast<float>(width) / 854.0f,
                                     static_cast<float>(height) / 480.0f));
    uiWidth_ = static_cast<int>(std::lround(width / uiScale_));
    uiHeight_ = static_cast<int>(std::lround(height / uiScale_));
    Screen::init(width, height);
}

DrawContext CustomizeFlatLevelScreen::virtualContext(const DrawContext& context) const {
    DrawContext scaled = context;
    const float s = uiScale_;
    const int ts = uiTextScale();
    const auto X = [s](int v) { return static_cast<int>(std::lround(v * s)); };
    if (context.fill) {
        scaled.fill = [context, X](int x, int y, int w, int h, unsigned int color) {
            context.fill(X(x), X(y), X(w), X(h), color);
        };
    }
    if (context.image) {
        scaled.image = [context, X](const std::string& asset, int x, int y, int w, int h,
                                    int u, int v, int sw, int sh, int tw, int th,
                                    unsigned int tint) {
            context.image(asset, X(x), X(y), X(w), X(h), u, v, sw, sh, tw, th, tint);
        };
    }
    if (context.text) {
        scaled.text = [context, X, ts](const std::string& text, int x, int y,
                                       unsigned int color, bool centered, int scale) {
            context.text(text, X(x), X(y), color, centered, scale * ts);
        };
    }
    if (context.textWidth) {
        scaled.textWidth = [context, s, ts](const std::string& text, int scale) {
            return context.textWidth
                ? static_cast<int>(std::lround(context.textWidth(text, scale * ts) / s))
                : 0;
        };
    }
    if (context.clip) {
        scaled.clip = [context, X](int x, int y, int w, int h) {
            context.clip(X(x), X(y), X(w), X(h));
        };
    }
    if (context.resetClip) scaled.resetClip = context.resetClip;
    return scaled;
}

void CustomizeFlatLevelScreen::refreshLayerList() {
    // Java SuperflatLayersListWidget: row 0 = TOP layer
    // (getLayers().get(size - index - 1)); our layers are bottom-to-top.
    const std::size_t count = config_.layers.size();
    std::vector<GuiListBox::Entry> entries;
    entries.reserve(count);
    for (std::size_t i = 0; i < count; ++i) {
        const world::FlatLayer& layer = config_.layers[count - 1 - i];
        const std::string block = baseBlockName(layer.block);
        std::string suffix;
        if (i == 0) {
            suffix = translatedWithArg("createWorld.customize.flat.layer.top",
                                       std::to_string(layer.height));
        } else if (i == count - 1) {
            suffix = translatedWithArg("createWorld.customize.flat.layer.bottom",
                                       std::to_string(layer.height));
        } else {
            suffix = translatedWithArg("createWorld.customize.flat.layer",
                                       std::to_string(layer.height));
        }
        entries.push_back({blockDisplayName(block),
                           block == "minecraft:air" ? "" : "block:" + block,
                           suffix});
    }
    const int previous = layerList_.selectedIndex();
    layerList_.setEntries(std::move(entries));
    if (previous >= 0 && previous < layerList_.entryCount())
        layerList_.setSelectedIndex(previous);
}

void CustomizeFlatLevelScreen::initWidgets() {
    const auto S = [this](double v) { return static_cast<int>(std::lround(v * uiScale_)); };
    const int textScale = uiTextScale();

    // Java SuperflatLayersListWidget: (0,43) to (width, height-60), 24px rows.
    layerList_.setBounds(0, 43, uiWidth_, uiHeight_ - 103, 24);
    refreshLayerList();

    removeLayerButton_ = std::make_shared<ButtonWidget>(
        S(uiWidth_ / 2.0 - 155), S(uiHeight_ - 52), S(150), S(20),
        translated("createWorld.customize.flat.removeLayer"),
        [this] { removeSelectedLayer(); });
    removeLayerButton_->setTextScale(textScale);
    removeLayerButton_->setActive(layerList_.selectedIndex() >= 0);
    addButton(removeLayerButton_);

    auto presetsButton = std::make_shared<ButtonWidget>(
        S(uiWidth_ / 2.0 + 5), S(uiHeight_ - 52), S(150), S(20),
        translated("createWorld.customize.presets"),
        [this] { openPresets(); });
    presetsButton->setTextScale(textScale);
    addButton(presetsButton);

    auto doneButton = std::make_shared<ButtonWidget>(
        S(uiWidth_ / 2.0 - 155), S(uiHeight_ - 28), S(150), S(20),
        translated("gui.done"), [this] { confirm(); });
    doneButton->setTextScale(textScale);
    addButton(doneButton);

    auto cancelButton = std::make_shared<ButtonWidget>(
        S(uiWidth_ / 2.0 + 5), S(uiHeight_ - 28), S(150), S(20),
        translated("gui.cancel"), [this] { cancel(); });
    cancelButton->setTextScale(textScale);
    addButton(cancelButton);
}

void CustomizeFlatLevelScreen::removeSelectedLayer() {
    // Java: list index i maps to layers[size - i - 1].
    const int index = layerList_.selectedIndex();
    if (index < 0) return;
    const std::size_t layerIndex = config_.layers.size() - 1 - index;
    if (layerIndex >= config_.layers.size()) return;
    config_.layers.erase(config_.layers.begin() + layerIndex);
    refreshLayerList();
    if (!config_.layers.empty()) {
        layerList_.setSelectedIndex(std::min(index,
            static_cast<int>(config_.layers.size()) - 1));
    }
    if (removeLayerButton_)
        removeLayerButton_->setActive(layerList_.selectedIndex() >= 0);
}

void CustomizeFlatLevelScreen::openPresets() {
    auto self = self_.lock();
    if (!self || !openScreen_) return;
    auto presets = std::make_shared<PresetsScreen>(
        std::static_pointer_cast<CustomizeFlatLevelScreen>(self), openScreen_);
    openScreen_(presets);
}

void CustomizeFlatLevelScreen::confirm() {
    if (onApply_) onApply_(config_);
    auto self = self_.lock();
    if (openScreen_ && parent_) openScreen_(parent_);
    (void)self;
}

void CustomizeFlatLevelScreen::cancel() {
    if (openScreen_ && parent_) openScreen_(parent_);
}

void CustomizeFlatLevelScreen::render(const DrawContext& context,
                                      double mouseX, double mouseY) {
    renderDirtBackground(context);
    const DrawContext v = virtualContext(context);
    const double vmX = mouseX / uiScale_;
    const double vmY = mouseY / uiScale_;

    if (v.clip) v.clip(0, 43, uiWidth_, uiHeight_ - 103);
    layerList_.render(v, vmX, vmY, 1);
    if (v.resetClip) v.resetClip();

    if (v.text) {
        v.text(getTitle(), uiWidth_ / 2, 8, 0xffffffffu, true, 1);
        // Java column headers: "Layer Material" left, "Height" right of
        // the 213px-wide entry area.
        const int i = uiWidth_ / 2 - 92 - 16;
        v.text(translated("createWorld.customize.flat.tile"), i, 32,
               0xffffffffu, false, 1);
        const std::string heightText = translated("createWorld.customize.flat.height");
        const int hw = v.textWidth ? v.textWidth(heightText, 1) : 0;
        v.text(heightText, i + 2 + 213 - hw, 32, 0xffffffffu, false, 1);
    }
    Screen::render(context, mouseX, mouseY);
}

bool CustomizeFlatLevelScreen::mouseClicked(double mouseX, double mouseY, int button) {
    if (button == 0 &&
        layerList_.mouseClicked(mouseX / uiScale_, mouseY / uiScale_)) {
        if (removeLayerButton_)
            removeLayerButton_->setActive(layerList_.selectedIndex() >= 0);
        return true;
    }
    return Screen::mouseClicked(mouseX, mouseY, button);
}

bool CustomizeFlatLevelScreen::mouseScrolled(double amount) {
    layerList_.scrollBy(-amount * 12.0);
    return true;
}

bool CustomizeFlatLevelScreen::keyPressed(int key) {
    if (key == 265 || key == 264) {
        layerList_.keyPressed(key);
        if (removeLayerButton_)
            removeLayerButton_->setActive(layerList_.selectedIndex() >= 0);
        return true;
    }
    if (key == 256) { cancel(); return true; }
    return Screen::keyPressed(key);
}

} // namespace Client::Gui
