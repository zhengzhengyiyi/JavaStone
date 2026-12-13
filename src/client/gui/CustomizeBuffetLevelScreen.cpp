#include "client/gui/CustomizeBuffetLevelScreen.h"

#include "util/text/TextPackage.h"
#include "world/gen/BiomeRegistry.h"

#include <algorithm>
#include <cmath>

namespace Client::Gui {
namespace {

std::string translated(const std::string& key) {
    return Texts::TranslatableText(key).getString();
}

// Java Biome.getName() — translated "biome.minecraft.<name>".
std::string biomeDisplayName(const std::string& namespaced) {
    const std::string suffix = namespaced.rfind("minecraft:", 0) == 0
        ? namespaced.substr(10) : namespaced;
    const std::string key = "biome.minecraft." + suffix;
    const std::string value = Texts::TranslatableText(key).getString();
    return value == key ? suffix : value;
}

} // namespace

CustomizeBuffetLevelScreen::CustomizeBuffetLevelScreen(
        std::shared_ptr<Screen> parent, OpenScreenHandler openScreen,
        std::string currentBiome, BiomeHandler onDone)
    : Screen("createWorld.customize.buffet.title"),
      parent_(std::move(parent)), openScreen_(std::move(openScreen)),
      onDone_(std::move(onDone)), currentBiome_(std::move(currentBiome)) {}

void CustomizeBuffetLevelScreen::init(int width, int height) {
    uiScale_ = std::max(0.5f, std::min(static_cast<float>(width) / 854.0f,
                                     static_cast<float>(height) / 480.0f));
    uiWidth_ = static_cast<int>(std::lround(width / uiScale_));
    uiHeight_ = static_cast<int>(std::lround(height / uiScale_));
    Screen::init(width, height);
}

DrawContext CustomizeBuffetLevelScreen::virtualContext(const DrawContext& context) const {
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

void CustomizeBuffetLevelScreen::initWidgets() {
    const auto S = [this](double v) { return static_cast<int>(std::lround(v * uiScale_)); };

    // Java: Registry.BIOME sorted by translated name.
    biomeNames_.clear();
    for (const auto& biome : world::gen::BiomeRegistry::all()) {
        // Store namespaced ids so they match BuffetWorldOptions.biomes and
        // feed straight into BiomeRegistry::fromName.
        biomeNames_.push_back("minecraft:" + biome.name);
    }
    std::sort(biomeNames_.begin(), biomeNames_.end(), [](const std::string& a, const std::string& b) {
        return biomeDisplayName(a) < biomeDisplayName(b);
    });
    std::vector<GuiListBox::Entry> entries;
    entries.reserve(biomeNames_.size());
    int selected = -1;
    for (std::size_t i = 0; i < biomeNames_.size(); ++i) {
        entries.push_back({biomeDisplayName(biomeNames_[i]), "", ""});
        if (biomeNames_[i] == currentBiome_) selected = static_cast<int>(i);
    }
    // Java list: (0, 40) to (width, height-37), 16px rows.
    biomeList_.setBounds(0, 40, uiWidth_, uiHeight_ - 77, 16);
    biomeList_.setEntries(std::move(entries));
    if (selected < 0 && biomeList_.entryCount() > 0) selected = 0;
    biomeList_.setSelectedIndex(selected);

    const int textScale = uiTextScale();
    confirmButton_ = std::make_shared<ButtonWidget>(
        S(uiWidth_ / 2.0 - 155), S(uiHeight_ - 28), S(150), S(20),
        translated("gui.done"), [this] { confirm(); });
    confirmButton_->setTextScale(textScale);
    confirmButton_->setActive(biomeList_.selectedIndex() >= 0);
    addButton(confirmButton_);
    auto cancelButton = std::make_shared<ButtonWidget>(
        S(uiWidth_ / 2.0 + 5), S(uiHeight_ - 28), S(150), S(20),
        translated("gui.cancel"), [this] { cancel(); });
    cancelButton->setTextScale(textScale);
    addButton(cancelButton);
}

void CustomizeBuffetLevelScreen::confirm() {
    const int index = biomeList_.selectedIndex();
    if (index < 0 || index >= static_cast<int>(biomeNames_.size())) return;
    if (onDone_) onDone_(biomeNames_[index]);
    if (openScreen_ && parent_) openScreen_(parent_);
}

void CustomizeBuffetLevelScreen::cancel() {
    if (openScreen_ && parent_) openScreen_(parent_);
}

void CustomizeBuffetLevelScreen::render(const DrawContext& context,
                                        double mouseX, double mouseY) {
    renderDirtBackground(context);
    const DrawContext v = virtualContext(context);
    const double vmX = mouseX / uiScale_;
    const double vmY = mouseY / uiScale_;

    if (v.clip) v.clip(0, 40, uiWidth_, uiHeight_ - 77);
    biomeList_.render(v, vmX, vmY, 1);
    if (v.resetClip) v.resetClip();

    if (v.text) {
        v.text(getTitle(), uiWidth_ / 2, 8, 0xffffffffu, true, 1);
        v.text(translated("createWorld.customize.buffet.biome"),
               uiWidth_ / 2, 28, 0xffa0a0a0u, true, 1);
    }
    Screen::render(context, mouseX, mouseY);
}

bool CustomizeBuffetLevelScreen::mouseClicked(double mouseX, double mouseY, int button) {
    if (button == 0 &&
        biomeList_.mouseClicked(mouseX / uiScale_, mouseY / uiScale_)) {
        if (confirmButton_) confirmButton_->setActive(biomeList_.selectedIndex() >= 0);
        return true;
    }
    return Screen::mouseClicked(mouseX, mouseY, button);
}

bool CustomizeBuffetLevelScreen::mouseScrolled(double amount) {
    biomeList_.scrollBy(-amount * 8.0);
    return true;
}

bool CustomizeBuffetLevelScreen::keyPressed(int key) {
    if (key == 265 || key == 264) {
        biomeList_.keyPressed(key);
        if (confirmButton_) confirmButton_->setActive(biomeList_.selectedIndex() >= 0);
        return true;
    }
    if (key == 257 || key == 335) {   // Enter confirms like Java's list
        confirm();
        return true;
    }
    if (key == 256) { cancel(); return true; }
    return Screen::keyPressed(key);
}

} // namespace Client::Gui
