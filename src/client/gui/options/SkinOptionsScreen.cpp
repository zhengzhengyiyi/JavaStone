#include "client/gui/options/SkinOptionsScreen.h"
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

SkinOptionsScreen::SkinOptionsScreen(GameOptions& options, DoneAction onDone, OpenScreenAction openScreen)
    : Screen("options.skinCustomisation.title"), options_(options), onDone_(std::move(onDone)), openScreen_(std::move(openScreen)) {}

void SkinOptionsScreen::setParent(std::weak_ptr<Screen> parent) {
    parent_ = parent;
}

void SkinOptionsScreen::initWidgets() {
    const int center = width_ / 2;
    const int left = center - COLUMN_CENTER_OFFSET - OPTION_WIDTH / 2;
    const int right = center + COLUMN_CENTER_OFFSET - OPTION_WIDTH / 2;
    const int rowStep = 68;
    const int top = std::max(0, (height_ - (rowStep * 0 + OPTION_HEIGHT)) / 2);

    // Skin customization options (placeholder - not implemented yet)
    auto infoButton = std::make_shared<ButtonWidget>(center - OPTION_WIDTH / 2, top, OPTION_WIDTH, OPTION_HEIGHT,
        translated("javastone.options.unavailable"),
        [this] {});
    infoButton->setTextScale(2);
    infoButton->setMarquee(true);
    addButton(std::move(infoButton));

    auto doneButton = std::make_shared<ButtonWidget>(center - OPTION_WIDTH / 2,
        top + rowStep, OPTION_WIDTH, OPTION_HEIGHT, translated("gui.done"),
        [this] {
            if (auto parent = parent_.lock()) {
                if (openScreen_) openScreen_(parent);
            }
        });
    doneButton->setTextScale(2);
    addButton(std::move(doneButton));
}

void SkinOptionsScreen::render(const DrawContext& context, double mouseX, double mouseY) {
    if (context.fill) context.fill(0, 0, width_, height_, 0xd0202020u);
    if (context.text) context.text(translated("options.skinCustomisation.title"), width_ / 2, 15,
                                   0xffffffffu, true, 3);
    Screen::render(context, mouseX, mouseY);
}

bool SkinOptionsScreen::keyPressed(int key) {
    if (key == 256) {
        if (onDone_) onDone_();
        return true;
    }
    return Screen::keyPressed(key);
}

}
