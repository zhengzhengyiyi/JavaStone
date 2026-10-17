#include "client/gui/options/LanguageOptionsScreen.h"
#include "util/text/TextPackage.h"

#include <memory>

namespace Client::Gui {
namespace {

constexpr int OPTION_WIDTH = 325;
constexpr int OPTION_HEIGHT = 55;
constexpr int COLUMN_CENTER_OFFSET = 175;

std::string translated(const std::string& key) {
    return Texts::TranslatableText(key).getString();
}

}

LanguageOptionsScreen::LanguageOptionsScreen(GameOptions& options, DoneAction onDone, OpenScreenAction openScreen)
    : Screen("options.language.title"), options_(options), onDone_(std::move(onDone)), openScreen_(std::move(openScreen)) {}

void LanguageOptionsScreen::setParent(std::weak_ptr<Screen> parent) {
    parent_ = parent;
}

void LanguageOptionsScreen::initWidgets() {
    const int center = width_ / 2;
    const int top = std::max(0, (height_ - (68 * 2 + OPTION_HEIGHT)) / 2);

    // Language selection (placeholder - would normally show list of available languages)
    auto languageButton = std::make_shared<ButtonWidget>(center - OPTION_WIDTH / 2, top,
        OPTION_WIDTH, OPTION_HEIGHT, "Language: " + options_.language,
        [this] {
            // Placeholder for language selection
        });
    languageButton->setTextScale(2);
    languageButton->setMarquee(true);
    addButton(std::move(languageButton));

    auto doneButton = std::make_shared<ButtonWidget>(center - OPTION_WIDTH / 2,
        top + 68 * 2, OPTION_WIDTH, OPTION_HEIGHT, translated("gui.done"),
        [this] {
            if (auto parent = parent_.lock()) {
                if (openScreen_) openScreen_(parent);
            }
        });
    doneButton->setTextScale(2);
    addButton(std::move(doneButton));
}

void LanguageOptionsScreen::render(const DrawContext& context, double mouseX, double mouseY) {
    if (context.fill) context.fill(0, 0, width_, height_, 0xd0202020u);
    if (context.text) context.text(translated("options.language.title"), width_ / 2, 15,
                                   0xffffffffu, true, 3);
    Screen::render(context, mouseX, mouseY);
}

bool LanguageOptionsScreen::keyPressed(int key) {
    if (key == 256) {
        if (onDone_) onDone_();
        return true;
    }
    return Screen::keyPressed(key);
}

}
