#include "client/gui/options/SoundOptionsScreen.h"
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

SoundOptionsScreen::SoundOptionsScreen(GameOptions& options, DoneAction onDone, OpenScreenAction openScreen, MusicTracker* musicTracker)
    : Screen("options.sounds.title"), options_(options), onDone_(std::move(onDone)), openScreen_(std::move(openScreen)), musicTracker_(musicTracker) {}

void SoundOptionsScreen::setParent(std::weak_ptr<Screen> parent) {
    parent_ = parent;
}

void SoundOptionsScreen::initWidgets() {
    const int center = width_ / 2;
    const int left = center - COLUMN_CENTER_OFFSET - OPTION_WIDTH / 2;
    const int right = center + COLUMN_CENTER_OFFSET - OPTION_WIDTH / 2;
    const int rowStep = 68;
    const int top = std::max(0, (height_ - (rowStep * 3 + OPTION_HEIGHT)) / 2);

    // Volume sliders
    addWidget(std::make_shared<SliderWidget>(left, top, OPTION_WIDTH, OPTION_HEIGHT,
        translated("options.sound.volume.master"), 0.0f, 1.0f, options_.masterVolume,
        [this](float value) {
            options_.masterVolume = value;
            if (musicTracker_) musicTracker_->setVolume(value);
        }));
    addWidget(std::make_shared<SliderWidget>(right, top, OPTION_WIDTH, OPTION_HEIGHT,
        translated("options.sound.volume.music"), 0.0f, 1.0f, options_.musicVolume,
        [this](float value) {
            options_.musicVolume = value;
            if (musicTracker_) musicTracker_->setMusicVolume(value);
        }));
    addWidget(std::make_shared<SliderWidget>(left, top + rowStep, OPTION_WIDTH, OPTION_HEIGHT,
        translated("options.sound.volume.sound"), 0.0f, 1.0f, options_.soundVolume,
        [this](float value) {
            options_.soundVolume = value;
            if (musicTracker_) musicTracker_->setSoundVolume(value);
        }));

    // Subtitles toggle
    addWidget(std::make_shared<ToggleWidget>(right, top + rowStep, OPTION_WIDTH, OPTION_HEIGHT,
        translated("options.showSubtitles"), options_.showSubtitles,
        [this](bool enabled) { options_.showSubtitles = enabled; }));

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

void SoundOptionsScreen::render(const DrawContext& context, double mouseX, double mouseY) {
    if (context.fill) context.fill(0, 0, width_, height_, 0xd0202020u);
    if (context.text) context.text(translated("options.sounds.title"), width_ / 2, 15,
                                   0xffffffffu, true, 3);
    Screen::render(context, mouseX, mouseY);
}

bool SoundOptionsScreen::keyPressed(int key) {
    if (key == 256) {
        if (onDone_) onDone_();
        return true;
    }
    return Screen::keyPressed(key);
}

}
