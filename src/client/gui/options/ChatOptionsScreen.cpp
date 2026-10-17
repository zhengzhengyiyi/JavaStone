#include "client/gui/options/ChatOptionsScreen.h"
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

ChatOptionsScreen::ChatOptionsScreen(GameOptions& options, DoneAction onDone, OpenScreenAction openScreen)
    : Screen("options.chat.title"), options_(options), onDone_(std::move(onDone)), openScreen_(std::move(openScreen)) {}

void ChatOptionsScreen::setParent(std::weak_ptr<Screen> parent) {
    parent_ = parent;
}

void ChatOptionsScreen::initWidgets() {
    const int center = width_ / 2;
    const int left = center - COLUMN_CENTER_OFFSET - OPTION_WIDTH / 2;
    const int right = center + COLUMN_CENTER_OFFSET - OPTION_WIDTH / 2;
    const int rowStep = 68;
    const int top = std::max(0, (height_ - (rowStep * 6 + OPTION_HEIGHT)) / 2);

    // Chat options
    addWidget(std::make_shared<ToggleWidget>(left, top, OPTION_WIDTH, OPTION_HEIGHT,
        translated("options.chat.color"), options_.chatColors,
        [this](bool enabled) { options_.chatColors = enabled; }));
    addWidget(std::make_shared<ToggleWidget>(right, top, OPTION_WIDTH, OPTION_HEIGHT,
        translated("options.chat.links"), options_.chatLinks,
        [this](bool enabled) { options_.chatLinks = enabled; }));
    addWidget(std::make_shared<ToggleWidget>(left, top + rowStep, OPTION_WIDTH, OPTION_HEIGHT,
        translated("options.chat.links.prompt"), options_.chatLinksPrompt,
        [this](bool enabled) { options_.chatLinksPrompt = enabled; }));
    addWidget(std::make_shared<SliderWidget>(right, top + rowStep, OPTION_WIDTH, OPTION_HEIGHT,
        translated("options.chat.opacity"), 0.0f, 1.0f, options_.chatOpacity,
        [this](float value) { options_.chatOpacity = value; }));
    addWidget(std::make_shared<SliderWidget>(left, top + rowStep * 2, OPTION_WIDTH, OPTION_HEIGHT,
        translated("options.textBackgroundOpacity"), 0.0f, 1.0f, options_.textBackgroundOpacity,
        [this](float value) { options_.textBackgroundOpacity = value; }));
    addWidget(std::make_shared<SliderWidget>(right, top + rowStep * 2, OPTION_WIDTH, OPTION_HEIGHT,
        translated("options.chat.scale"), 0.0f, 1.0f, options_.chatScale,
        [this](float value) { options_.chatScale = value; }));
    addWidget(std::make_shared<SliderWidget>(left, top + rowStep * 3, OPTION_WIDTH, OPTION_HEIGHT,
        translated("options.chat.width"), 0.0f, 1.0f, options_.chatWidth,
        [this](float value) { options_.chatWidth = value; }));
    addWidget(std::make_shared<SliderWidget>(right, top + rowStep * 3, OPTION_WIDTH, OPTION_HEIGHT,
        translated("options.chat.height.focused"), 0.0f, 1.0f, options_.chatHeightFocused,
        [this](float value) { options_.chatHeightFocused = value; }));
    addWidget(std::make_shared<ToggleWidget>(left, top + rowStep * 4, OPTION_WIDTH, OPTION_HEIGHT,
        translated("options.reducedDebugInfo"), options_.reducedDebugInfo,
        [this](bool enabled) { options_.reducedDebugInfo = enabled; }));
    addWidget(std::make_shared<ToggleWidget>(right, top + rowStep * 4, OPTION_WIDTH, OPTION_HEIGHT,
        translated("options.autoSuggestions"), options_.autoSuggestions,
        [this](bool enabled) { options_.autoSuggestions = enabled; }));

    auto doneButton = std::make_shared<ButtonWidget>(center - OPTION_WIDTH / 2,
        top + rowStep * 5, OPTION_WIDTH, OPTION_HEIGHT, translated("gui.done"),
        [this] {
            if (auto parent = parent_.lock()) {
                if (openScreen_) openScreen_(parent);
            }
        });
    doneButton->setTextScale(2);
    addButton(std::move(doneButton));
}

void ChatOptionsScreen::render(const DrawContext& context, double mouseX, double mouseY) {
    if (context.fill) context.fill(0, 0, width_, height_, 0xd0202020u);
    if (context.text) context.text(translated("options.chat.title"), width_ / 2, 15,
                                   0xffffffffu, true, 3);
    Screen::render(context, mouseX, mouseY);
}

bool ChatOptionsScreen::keyPressed(int key) {
    if (key == 256) {
        if (onDone_) onDone_();
        return true;
    }
    return Screen::keyPressed(key);
}

}
