#include "client/gui/options/ControlsOptionsScreen.h"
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

ControlsOptionsScreen::ControlsOptionsScreen(GameOptions& options, DoneAction onDone, OpenScreenAction openScreen)
    : Screen("options.controls.title"), options_(options), onDone_(std::move(onDone)), openScreen_(std::move(openScreen)) {}

void ControlsOptionsScreen::setParent(std::weak_ptr<Screen> parent) {
    parent_ = parent;
}

void ControlsOptionsScreen::initWidgets() {
    const int center = width_ / 2;
    const int left = center - COLUMN_CENTER_OFFSET - OPTION_WIDTH / 2;
    const int right = center + COLUMN_CENTER_OFFSET - OPTION_WIDTH / 2;
    const int rowStep = 68;
    const int top = std::max(0, (height_ - (rowStep * 4 + OPTION_HEIGHT)) / 2);

    // Key binding options (placeholder for now)
    auto addKeyBind = [this](int x, int y, const std::string& label) {
        auto button = std::make_shared<ButtonWidget>(x, y, OPTION_WIDTH, OPTION_HEIGHT, label,
            [this, label] {
                // Placeholder for key binding functionality
            });
        button->setTextScale(2);
        button->setMarquee(true);
        addButton(std::move(button));
    };

    addKeyBind(left, top, translated("key.forward"));
    addKeyBind(right, top, translated("key.left"));
    addKeyBind(left, top + rowStep, translated("key.back"));
    addKeyBind(right, top + rowStep, translated("key.right"));
    addKeyBind(left, top + rowStep * 2, translated("key.jump"));
    addKeyBind(right, top + rowStep * 2, translated("key.sneak"));
    addKeyBind(left, top + rowStep * 3, translated("key.sprint"));
    addKeyBind(right, top + rowStep * 3, translated("key.inventory"));

    auto doneButton = std::make_shared<ButtonWidget>(center - OPTION_WIDTH / 2,
        top + rowStep * 4, OPTION_WIDTH, OPTION_HEIGHT, translated("gui.done"),
        [this] {
            if (auto parent = parent_.lock()) {
                if (openScreen_) openScreen_(parent);
            }
        });
    doneButton->setTextScale(2);
    addButton(std::move(doneButton));
}

void ControlsOptionsScreen::render(const DrawContext& context, double mouseX, double mouseY) {
    if (context.fill) context.fill(0, 0, width_, height_, 0xd0202020u);
    if (context.text) context.text(translated("options.controls.title"), width_ / 2, 15,
                                   0xffffffffu, true, 3);
    Screen::render(context, mouseX, mouseY);
}

bool ControlsOptionsScreen::keyPressed(int key) {
    if (key == 256) {
        if (onDone_) onDone_();
        return true;
    }
    return Screen::keyPressed(key);
}

}
