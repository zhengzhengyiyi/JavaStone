#include "client/gui/PresetsScreen.h"

#include "block/Blocks.h"
#include "client/gui/CustomizeFlatLevelScreen.h"
#include "util/Logger.h"
#include "util/text/TextPackage.h"
#include "world/gen/BiomeRegistry.h"

#include <algorithm>
#include <cmath>
#include <sstream>

namespace Client::Gui {
namespace {

std::string translated(const std::string& key) {
    return Texts::TranslatableText(key).getString();
}

std::string normalizeBlockName(std::string name) {
    if (name.find(':') == std::string::npos) name = "minecraft:" + name;
    return name;
}

std::vector<std::string> splitChar(const std::string& text, char delim) {
    std::vector<std::string> out;
    std::string current;
    std::istringstream stream(text);
    while (std::getline(stream, current, delim)) out.push_back(current);
    return out;
}

} // namespace

PresetsScreen::PresetsScreen(std::shared_ptr<CustomizeFlatLevelScreen> parent,
                             OpenScreenHandler openScreen)
    : Screen("createWorld.customize.presets.title"),
      parent_(std::move(parent)), openScreen_(std::move(openScreen)) {}

void PresetsScreen::init(int width, int height) {
    uiScale_ = std::max(0.5f, std::min(static_cast<float>(width) / 854.0f,
                                     static_cast<float>(height) / 480.0f));
    uiWidth_ = static_cast<int>(std::lround(width / uiScale_));
    uiHeight_ = static_cast<int>(std::lround(height / uiScale_));
    Screen::init(width, height);
}

DrawContext PresetsScreen::virtualContext(const DrawContext& context) const {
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

world::FlatWorldOptions PresetsScreen::optionsFromPreset(const world::FlatPreset& preset) {
    world::FlatWorldOptions options;
    options.layers = preset.layers;
    options.biome = preset.biome;
    // Java preset structure lists become the flat config's StructuresConfig;
    // our codec stores them as name -> {key: value} entries.
    for (const std::string& name : splitChar(preset.structures, ',')) {
        if (!name.empty()) options.structures[name] = {};
    }
    return options;
}

std::string PresetsScreen::serializeOptions(const world::FlatWorldOptions& options) {
    // Java method_29062: "h*block,h*block;biome" (height omitted when 1),
    // layers in stored (bottom-to-top) order.
    std::string out;
    for (std::size_t i = 0; i < options.layers.size(); ++i) {
        if (i) out += ",";
        const world::FlatLayer& layer = options.layers[i];
        if (layer.height != 1) out += std::to_string(layer.height) + "*";
        out += layer.block;
    }
    out += ";" + options.biome;
    return out;
}

world::FlatWorldOptions PresetsScreen::parseOptions(const std::string& text,
                                                    const world::FlatWorldOptions& fallback) {
    // Java method_29060/29058/29059: ";" splits layers from biome; each
    // layer is "[height*]block"; cumulative Y capped at 256. ANY invalid
    // layer fails the whole parse -> FlatChunkGeneratorConfig
    // .getDefaultConfig() (the classic_flat preset), not the staged config.
    const auto defaultOptions = [] {
        return optionsFromPreset(world::flatPresets().front());
    };
    const auto semicolon = text.find(';');
    const std::string layerText = semicolon == std::string::npos
        ? text : text.substr(0, semicolon);
    world::FlatWorldOptions options = fallback;   // keeps staged structures
    options.layers.clear();
    int y = 0;
    if (layerText.empty()) return defaultOptions();
    for (const std::string& part : splitChar(layerText, ',')) {
        if (part.empty()) return defaultOptions();
        std::string blockName = part;
        int height = 1;
        const auto star = part.find('*');
        if (star != std::string::npos) {
            try {
                height = std::max(std::stoi(part.substr(0, star)), 0);
            } catch (...) { return defaultOptions(); }
            blockName = part.substr(star + 1);
        }
        blockName = normalizeBlockName(blockName);
        if (blockName.empty() || !block::Blocks::contains(blockName))
            return defaultOptions();
        const int capped = std::min(y + height, 256);
        const int thickness = capped - y;
        if (thickness > 0) options.layers.push_back({thickness, blockName});
        y = capped;
    }
    if (options.layers.empty()) return defaultOptions();
    // Java: biome = PLAINS, overridden only by a valid ";<biome>" segment;
    // an invalid id logs and leaves plains.
    options.biome = "minecraft:plains";
    if (semicolon != std::string::npos) {
        std::string biome = text.substr(semicolon + 1);
        if (!biome.empty()) {
            if (biome.find(':') == std::string::npos) biome = "minecraft:" + biome;
            const std::string unqualified = biome.rfind("minecraft:", 0) == 0
                ? biome.substr(10) : biome;
            for (const auto& def : world::gen::BiomeRegistry::all()) {
                if (def.name == unqualified) { options.biome = biome; break; }
            }
        }
    }
    return options;
}

void PresetsScreen::initWidgets() {
    const auto S = [this](double v) { return static_cast<int>(std::lround(v * uiScale_)); };
    const int textScale = uiTextScale();

    shareField_ = std::make_shared<TextFieldWidget>(
        S(50), S(40), S(uiWidth_ - 100), S(20),
        translated("createWorld.customize.presets.share"),
        parent_ ? serializeOptions(parent_->config()) : "",
        [this](const std::string&) { updateSelectButton(); });
    shareField_->setTextScale(textScale);
    addTextField(shareField_);

    // Java SuperflatPresetsListWidget: (0, 80) to (width, height-37),
    // 24px rows, icon + preset name.
    std::vector<GuiListBox::Entry> entries;
    for (const world::FlatPreset& preset : world::flatPresets()) {
        // Preset icons in Java are items; the closest block-model icon is
        // the preset's top layer block.
        std::string icon;
        if (!preset.layers.empty()) icon = "block:" + preset.layers.back().block;
        entries.push_back({translated(std::string("createWorld.customize.preset.") + preset.name),
                           icon, ""});
    }
    presetList_.setBounds(0, 80, uiWidth_, uiHeight_ - 117, 24);
    presetList_.setEntries(std::move(entries));
    pendingConfig_ = parent_ ? parent_->config() : world::FlatWorldOptions{};

    selectPresetButton_ = std::make_shared<ButtonWidget>(
        S(uiWidth_ / 2.0 - 155), S(uiHeight_ - 28), S(150), S(20),
        translated("createWorld.customize.presets.select"),
        [this] { usePreset(); });
    selectPresetButton_->setTextScale(textScale);
    addButton(selectPresetButton_);
    auto cancelButton = std::make_shared<ButtonWidget>(
        S(uiWidth_ / 2.0 + 5), S(uiHeight_ - 28), S(150), S(20),
        translated("gui.cancel"), [this] { cancel(); });
    cancelButton->setTextScale(textScale);
    addButton(cancelButton);
    updateSelectButton();
}

void PresetsScreen::selectPresetEntry() {
    const int index = presetList_.selectedIndex();
    if (index < 0) return;
    const auto& presets = world::flatPresets();
    if (index >= static_cast<int>(presets.size())) return;
    // Java SuperflatPresetEntry.setPreset: fill the share field with the
    // preset's serialized form and stage its config.
    pendingConfig_ = optionsFromPreset(presets[index]);
    if (shareField_) shareField_->setText(serializeOptions(pendingConfig_));
    updateSelectButton();
}

void PresetsScreen::usePreset() {
    // Java: parse the share field against the staged config; the parse
    // falls back to the staged config on failure.
    world::FlatWorldOptions applied = shareField_
        ? parseOptions(shareField_->getText(), pendingConfig_)
        : pendingConfig_;
    if (parent_) {
        parent_->setConfig(applied);
        if (openScreen_) openScreen_(parent_);
    }
}

void PresetsScreen::cancel() {
    if (openScreen_ && parent_) openScreen_(parent_);
}

void PresetsScreen::updateSelectButton() {
    if (!selectPresetButton_) return;
    selectPresetButton_->setActive(
        presetList_.selectedIndex() >= 0 ||
        (shareField_ && shareField_->getText().size() > 1));
}

void PresetsScreen::render(const DrawContext& context, double mouseX, double mouseY) {
    renderDirtBackground(context);
    const DrawContext v = virtualContext(context);
    const double vmX = mouseX / uiScale_;
    const double vmY = mouseY / uiScale_;

    if (v.clip) v.clip(0, 80, uiWidth_, uiHeight_ - 117);
    presetList_.render(v, vmX, vmY, 1);
    if (v.resetClip) v.resetClip();

    if (v.text) {
        v.text(getTitle(), uiWidth_ / 2, 8, 0xffffffffu, true, 1);
        v.text(translated("createWorld.customize.presets.share"), 50, 30, 0xffa0a0a0u, false, 1);
        v.text(translated("createWorld.customize.presets.list"), 50, 70, 0xffa0a0a0u, false, 1);
    }
    Screen::render(context, mouseX, mouseY);
}

bool PresetsScreen::mouseClicked(double mouseX, double mouseY, int button) {
    if (button == 0) {
        const double vmX = mouseX / uiScale_;
        const double vmY = mouseY / uiScale_;
        // Java: clicking a preset row stages it (does not apply).
        if (presetList_.mouseClicked(vmX, vmY)) {
            selectPresetEntry();
            return true;
        }
    }
    return Screen::mouseClicked(mouseX, mouseY, button);
}

bool PresetsScreen::mouseScrolled(double amount) {
    presetList_.scrollBy(-amount * 12.0);
    return true;
}

bool PresetsScreen::keyPressed(int key) {
    if (key == 265 || key == 264) {
        presetList_.keyPressed(key);
        updateSelectButton();
        return true;
    }
    if ((key == 257 || key == 335) && presetList_.selectedIndex() >= 0) {
        // Java list keyPressed: Enter applies the selected preset.
        selectPresetEntry();
        return true;
    }
    if (key == 256) { cancel(); return true; }
    return Screen::keyPressed(key);
}

bool PresetsScreen::charTyped(char character) {
    // Route typing to the share field only while it is focused; Screen's
    // own dispatch already forwards charTyped to focused widgets, but the
    // field is a normal child so the default path suffices.
    return Screen::charTyped(character);
}

} // namespace Client::Gui
