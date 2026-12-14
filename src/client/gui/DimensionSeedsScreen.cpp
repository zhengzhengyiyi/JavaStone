#include "client/gui/DimensionSeedsScreen.h"

#include "util/text/TextPackage.h"
#include "world/SpeedrunSeedSearch.h"

#include <string>

namespace Client::Gui {
namespace {

std::string translated(const std::string& key) {
    return Texts::TranslatableText(key).getString();
}

std::string toggleText(bool value) {
    return translated(value ? "options.on" : "options.off");
}

} // namespace

DimensionSeedsScreen::DimensionSeedsScreen(
        std::shared_ptr<Screen> parent, OpenScreenHandler openScreen,
        std::string overworldSeedText, std::string netherSeedText,
        SeedsHandler onDone)
    : Screen("selectWorld.dimensionSeeds.title"),
      parent_(std::move(parent)), openScreen_(std::move(openScreen)),
      onDone_(std::move(onDone)),
      overworldSeedText_(std::move(overworldSeedText)),
      netherSeedText_(std::move(netherSeedText)) {}

DimensionSeedsScreen::~DimensionSeedsScreen() {
    stopSearch();
}

void DimensionSeedsScreen::init(int width, int height) {
    uiScale_ = std::max(0.5f, std::min(static_cast<float>(width) / 854.0f,
                                     static_cast<float>(height) / 480.0f));
    uiWidth_ = static_cast<int>(std::lround(width / uiScale_));
    uiHeight_ = static_cast<int>(std::lround(height / uiScale_));
    Screen::init(width, height);
}

DrawContext DimensionSeedsScreen::virtualContext(const DrawContext& context) const {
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

void DimensionSeedsScreen::initWidgets() {
    const auto S = [this](double v) { return static_cast<int>(std::lround(v * uiScale_)); };
    const int textScale = uiTextScale();
    const int cx = uiWidth_ / 2;

    // Labels are drawn by this screen's render() — passing "" keeps the
    // widget from drawing its own scale-1 label on top (double text).
    overworldField_ = std::make_shared<TextFieldWidget>(
        S(cx - 100), S(64), S(200), S(20),
        "", overworldSeedText_,
        [this](const std::string& value) { overworldSeedText_ = value; });
    overworldField_->setTextScale(textScale);
    addTextField(overworldField_);

    netherField_ = std::make_shared<TextFieldWidget>(
        S(cx - 100), S(112), S(200), S(20),
        "", netherSeedText_,
        [this](const std::string& value) { netherSeedText_ = value; });
    netherField_->setTextScale(textScale);
    addTextField(netherField_);

    autoButton_ = std::make_shared<ButtonWidget>(
        S(cx - 155), S(160), S(150), S(20),
        translated("selectWorld.autoSpeedrunSeed"),
        [this] { setAutoSearch(!autoSearch_); });
    autoButton_->setTextScale(textScale);
    addButton(autoButton_);
    updateAutoButton();

    confirmButton_ = std::make_shared<ButtonWidget>(
        S(cx - 155), S(uiHeight_ - 28), S(150), S(20),
        translated("gui.done"), [this] { confirm(); });
    confirmButton_->setTextScale(textScale);
    addButton(confirmButton_);
    auto cancelButton = std::make_shared<ButtonWidget>(
        S(cx + 5), S(uiHeight_ - 28), S(150), S(20),
        translated("gui.cancel"), [this] { cancel(); });
    cancelButton->setTextScale(textScale);
    addButton(cancelButton);
}

void DimensionSeedsScreen::updateAutoButton() {
    if (!autoButton_) return;
    autoButton_->setLabel(translated("selectWorld.autoSpeedrunSeed") +
        " " + toggleText(autoSearch_));
}

void DimensionSeedsScreen::setAutoSearch(bool enabled) {
    autoSearch_ = enabled;
    if (enabled) {
        seedsApplied_ = false;
        startSearch();
    } else {
        stopSearch();
        searchDone_ = false;
        searchFound_ = false;
    }
    updateAutoButton();
}

void DimensionSeedsScreen::startSearch() {
    stopSearch();  // joins any previous worker
    searchCancel_ = false;
    searchDone_ = false;
    searchFound_ = false;
    searchTried_ = 0;
    foundOverworld_ = 0;
    foundNether_ = 0;
    searchThread_ = std::thread([this]() {
        world::SpeedrunSeedResult result;
        const bool ok = world::SpeedrunSeedSearch::find(
            result,
            [this](std::int64_t tried) { searchTried_.store(tried); },
            [this]() { return searchCancel_.load(); });
        if (ok) {
            foundOverworld_.store(result.overworldSeed);
            foundNether_.store(result.netherSeed);
            searchFound_.store(true);
        }
        searchDone_.store(true);
    });
}

void DimensionSeedsScreen::stopSearch() {
    searchCancel_ = true;
    if (searchThread_.joinable()) searchThread_.join();
}

void DimensionSeedsScreen::applyFoundSeeds() {
    overworldSeedText_ = std::to_string(foundOverworld_.load());
    netherSeedText_ = std::to_string(foundNether_.load());
    if (overworldField_) overworldField_->setText(overworldSeedText_);
    if (netherField_) netherField_->setText(netherSeedText_);
    seedsApplied_ = true;
}

void DimensionSeedsScreen::tick() {
    Screen::tick();
    if (autoSearch_ && !seedsApplied_ && searchDone_.load() &&
        searchFound_.load()) {
        applyFoundSeeds();
    }
}

void DimensionSeedsScreen::confirm() {
    if (onDone_)
        onDone_(overworldField_ ? overworldField_->getText() : overworldSeedText_,
                netherField_ ? netherField_->getText() : netherSeedText_);
    if (openScreen_ && parent_) openScreen_(parent_);
}

void DimensionSeedsScreen::cancel() {
    if (openScreen_ && parent_) openScreen_(parent_);
}

void DimensionSeedsScreen::removed() {
    stopSearch();
}

void DimensionSeedsScreen::render(const DrawContext& context,
                                  double mouseX, double mouseY) {
    renderDirtBackground(context);
    const DrawContext v = virtualContext(context);
    const double vmX = mouseX / uiScale_;
    const double vmY = mouseY / uiScale_;

    if (v.text) {
        v.text(getTitle(), uiWidth_ / 2, 8, 0xffffffffu, true, 1);
        v.text(translated("selectWorld.overworldSeed"), uiWidth_ / 2 - 100,
               51, 0xffa0a0a0u, false, 1);
        v.text(translated("selectWorld.netherSeed"), uiWidth_ / 2 - 100,
               99, 0xffa0a0a0u, false, 1);
        // Status / progress line under the toggle row.
        const int cx = uiWidth_ / 2;
        if (autoSearch_ && searchThread_.joinable() && !searchDone_.load()) {
            v.text(translated("selectWorld.speedrunSearching") + " " +
                   std::to_string(searchTried_.load()),
                   cx, 186, 0xffa0a0a0u, true, 1);
        } else if (autoSearch_ && seedsApplied_) {
            v.text(translated("selectWorld.speedrunFound"),
                   cx, 186, 0xff55ff55u, true, 1);
        } else {
            v.text(translated("selectWorld.speedrunHint"),
                   cx, 186, 0xffa0a0a0u, true, 1);
        }
    }
    Screen::render(context, mouseX, mouseY);
}

bool DimensionSeedsScreen::keyPressed(int key) {
    // Enter confirms like other dialogs.
    if (key == 257 || key == 335) {
        confirm();
        return true;
    }
    // Esc cancels the search first, then leaves — same collapse pattern
    // as CreateWorldScreen's more-options view.
    if (key == 256) {
        if (autoSearch_) {
            setAutoSearch(false);
            return true;
        }
        cancel();
        return true;
    }
    return Screen::keyPressed(key);
}

} // namespace Client::Gui
