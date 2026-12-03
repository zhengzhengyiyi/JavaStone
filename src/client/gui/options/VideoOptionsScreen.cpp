#include "client/gui/options/VideoOptionsScreen.h"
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

VideoOptionsScreen::VideoOptionsScreen(GameOptions& options, DoneAction onDone, OpenScreenAction openScreen,
                                                                             VSyncAction onVSyncChanged)
        : Screen("options.video.title"), options_(options), onDone_(std::move(onDone)),
            openScreen_(std::move(openScreen)), onVSyncChanged_(std::move(onVSyncChanged)) {}

void VideoOptionsScreen::initWidgets() {
    const int center = width_ / 2;
    const int left = center - COLUMN_CENTER_OFFSET - OPTION_WIDTH / 2;
    const int right = center + COLUMN_CENTER_OFFSET - OPTION_WIDTH / 2;
    const int rowStep = 68;
    const int top = std::max(0, (height_ - (rowStep * 5 + OPTION_HEIGHT)) / 2);

    // Graphics options
    addWidget(std::make_shared<SliderWidget>(left, top, OPTION_WIDTH, OPTION_HEIGHT,
        translated("options.fov"), 30.0f, 110.0f, options_.fov,
        [this](float value) { options_.fov = value; }));
    addWidget(std::make_shared<ToggleWidget>(right, top, OPTION_WIDTH, OPTION_HEIGHT,
        translated("options.vsync"), options_.vsync,
        [this](bool enabled) {
            options_.vsync = enabled;
            if (onVSyncChanged_) onVSyncChanged_(enabled);
        }));
    addWidget(std::make_shared<ToggleWidget>(left, top + rowStep, OPTION_WIDTH, OPTION_HEIGHT,
        translated("options.fancyGraphics"), options_.fancyGraphics,
        [this](bool enabled) { options_.fancyGraphics = enabled; }));
    addWidget(std::make_shared<ToggleWidget>(right, top + rowStep, OPTION_WIDTH, OPTION_HEIGHT,
        translated("options.entityShadows"), options_.entityShadows,
        [this](bool enabled) { options_.entityShadows = enabled; }));
    addWidget(std::make_shared<SliderWidget>(left, top + rowStep * 2, OPTION_WIDTH, OPTION_HEIGHT,
        translated("options.mipmapLevels"), 0.0f, 4.0f, static_cast<float>(options_.mipmapLevels),
        [this](float value) { options_.mipmapLevels = static_cast<int>(value); }));
    addWidget(std::make_shared<ToggleWidget>(right, top + rowStep * 2, OPTION_WIDTH, OPTION_HEIGHT,
        translated("options.fullscreen"), options_.fullscreen,
        [this](bool enabled) { options_.fullscreen = enabled; }));
    addWidget(std::make_shared<SliderWidget>(left, top + rowStep * 3, OPTION_WIDTH, OPTION_HEIGHT,
        translated("options.renderDistance"), 3.0f, 32.0f, static_cast<float>(options_.viewDistance),
        [this](float value) { options_.viewDistance = static_cast<int>(value); }));
    addWidget(std::make_shared<SliderWidget>(right, top + rowStep * 3, OPTION_WIDTH, OPTION_HEIGHT,
        translated("options.gamma"), 0.0f, 1.0f, options_.gamma,
        [this](float value) { options_.gamma = value; }));
    addWidget(std::make_shared<ToggleWidget>(left, top + rowStep * 4, OPTION_WIDTH, OPTION_HEIGHT,
        translated("options.dynamicLighting"), options_.dynamicLighting,
        [this](bool enabled) { options_.dynamicLighting = enabled; }));
    addWidget(std::make_shared<ToggleWidget>(right, top + rowStep * 4, OPTION_WIDTH, OPTION_HEIGHT,
        translated("options.smoothLighting"), options_.smoothLighting,
        [this](bool enabled) { options_.smoothLighting = enabled; }));
    addWidget(std::make_shared<ToggleWidget>(left, top + rowStep * 5, OPTION_WIDTH, OPTION_HEIGHT,
        translated("options.skyTimeEffects"), options_.skyTimeEffects,
        [this](bool enabled) { options_.skyTimeEffects = enabled; }));

    auto doneButton = std::make_shared<ButtonWidget>(right,
        top + rowStep * 5, OPTION_WIDTH, OPTION_HEIGHT, translated("gui.done"),
        [this] { if (onDone_) onDone_(); });
    doneButton->setTextScale(2);
    addButton(std::move(doneButton));
}

void VideoOptionsScreen::render(const DrawContext& context, double mouseX, double mouseY) {
    if (context.fill) context.fill(0, 0, width_, height_, 0xd0202020u);
    if (context.text) context.text(translated("options.video.title"), width_ / 2, 15,
                                   0xffffffffu, true, 3);
    Screen::render(context, mouseX, mouseY);
}

bool VideoOptionsScreen::keyPressed(int key) {
    if (key == 256) {
        if (onDone_) onDone_();
        return true;
    }
    return Screen::keyPressed(key);
}

}
