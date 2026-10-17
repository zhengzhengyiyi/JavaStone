#include "client/gui/options/MouseOptionsScreen.h"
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

MouseOptionsScreen::MouseOptionsScreen(GameOptions& options, DoneAction onDone, OpenScreenAction openScreen)
    : Screen("options.mouse_settings.title"), options_(options), onDone_(std::move(onDone)), openScreen_(std::move(openScreen)) {}

void MouseOptionsScreen::setParent(std::weak_ptr<Screen> parent) {
    parent_ = parent;
}

void MouseOptionsScreen::initWidgets() {
    const int center = width_ / 2;
    const int left = center - COLUMN_CENTER_OFFSET - OPTION_WIDTH / 2;
    const int right = center + COLUMN_CENTER_OFFSET - OPTION_WIDTH / 2;
    const int rowStep = 68;
    const int top = std::max(0, (height_ - (rowStep * 2 + OPTION_HEIGHT)) / 2);

    // Mouse options
    addWidget(std::make_shared<SliderWidget>(left, top, OPTION_WIDTH, OPTION_HEIGHT,
        translated("options.sensitivity"), 0.0f, 1.0f, options_.mouseSensitivity,
        [this](float value) { options_.mouseSensitivity = value; }));
    addWidget(std::make_shared<ToggleWidget>(right, top, OPTION_WIDTH, OPTION_HEIGHT,
        translated("options.invertMouse"), options_.invertYMouse,
        [this](bool enabled) { options_.invertYMouse = enabled; }));
    addWidget(std::make_shared<ToggleWidget>(left, top + rowStep, OPTION_WIDTH, OPTION_HEIGHT,
        translated("options.discreteMouseScroll"), options_.discreteMouseScroll,
        [this](bool enabled) { options_.discreteMouseScroll = enabled; }));

    auto doneButton = std::make_shared<ButtonWidget>(center - OPTION_WIDTH / 2,
        top + rowStep * 2, OPTION_WIDTH, OPTION_HEIGHT, translated("gui.done"),
        [this] {
            if (auto parent = parent_.lock()) {
                if (openScreen_) openScreen_(parent);
            }
        });
    doneButton->setTextScale(2);
    addButton(std::move(doneButton));
}

void MouseOptionsScreen::render(const DrawContext& context, double mouseX, double mouseY) {
    if (context.fill) context.fill(0, 0, width_, height_, 0xd0202020u);
    if (context.text) context.text(translated("options.mouse_settings.title"), width_ / 2, 15,
                                   0xffffffffu, true, 3);
    Screen::render(context, mouseX, mouseY);
}

bool MouseOptionsScreen::keyPressed(int key) {
    if (key == 256) {
        if (onDone_) onDone_();
        return true;
    }
    return Screen::keyPressed(key);
}

}
