#include "client/gui/options/ControlsOptionsScreen.h"
#include "util/Logger.h"
#include "util/text/TextPackage.h"

#include <GLFW/glfw3.h>
#include <iostream>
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

void ControlsOptionsScreen::initWidgets() {
    const int center = width_ / 2;
    const int left = center - COLUMN_CENTER_OFFSET - OPTION_WIDTH / 2;
    const int right = center + COLUMN_CENTER_OFFSET - OPTION_WIDTH / 2;
    const int rowStep = 68;
    const int top = std::max(0, (height_ - (rowStep * 4 + OPTION_HEIGHT)) / 2);

    // Key binding options using KeyBindWidget
    auto addKeyBind = [this](int x, int y, const std::string& label, int defaultKey) {
        auto keyBind = std::make_shared<KeyBindWidget>(x, y, OPTION_WIDTH, OPTION_HEIGHT, label, defaultKey,
            [this, label](int newKey) {
                // Store the key binding in options (TODO: persist to file)
                ::util::Logger::debug("Options", "Key " + label + " bound to " + std::to_string(newKey));
            });
        addWidget(keyBind);
    };

    addKeyBind(left, top, translated("key.forward"), GLFW_KEY_W);
    addKeyBind(right, top, translated("key.left"), GLFW_KEY_A);
    addKeyBind(left, top + rowStep, translated("key.back"), GLFW_KEY_S);
    addKeyBind(right, top + rowStep, translated("key.right"), GLFW_KEY_D);
    addKeyBind(left, top + rowStep * 2, translated("key.jump"), GLFW_KEY_SPACE);
    addKeyBind(right, top + rowStep * 2, translated("key.sneak"), GLFW_KEY_LEFT_SHIFT);
    addKeyBind(left, top + rowStep * 3, translated("key.sprint"), GLFW_KEY_LEFT_CONTROL);
    addKeyBind(right, top + rowStep * 3, translated("key.inventory"), GLFW_KEY_E);

    auto doneButton = std::make_shared<ButtonWidget>(center - OPTION_WIDTH / 2,
        top + rowStep * 4, OPTION_WIDTH, OPTION_HEIGHT, translated("gui.done"),
        [this] { if (onDone_) onDone_(); });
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
