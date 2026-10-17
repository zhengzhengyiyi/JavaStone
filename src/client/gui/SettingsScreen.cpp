#include "client/gui/SettingsScreen.h"
#include "client/gui/options/AccessibilityScreen.h"
#include "client/gui/options/ChatOptionsScreen.h"
#include "client/gui/options/ControlsOptionsScreen.h"
#include "client/gui/options/LanguageOptionsScreen.h"
#include "client/gui/options/MouseOptionsScreen.h"
#include "client/gui/options/SkinOptionsScreen.h"
#include "client/gui/options/SoundOptionsScreen.h"
#include "client/gui/options/VideoOptionsScreen.h"
#include "util/text/TextPackage.h"

#include <algorithm>
#include <iostream>
#include <memory>
#include <utility>

namespace Client::Gui {
namespace {

constexpr int OPTION_WIDTH = 325;
constexpr int OPTION_HEIGHT = 55;
constexpr int COLUMN_CENTER_OFFSET = 175;

std::string translated(const std::string& key) {
    return Texts::TranslatableText(key).getString();
}

}

SettingsScreen::SettingsScreen(GameOptions& options, DoneAction onDone, OpenScreenAction openScreen, MusicTracker* musicTracker)
    : Screen("Options"), options_(options), onDone_(std::move(onDone)), openScreen_(std::move(openScreen)), musicTracker_(musicTracker) {}

void SettingsScreen::setSelf(std::shared_ptr<Screen> self) {
    self_ = self;
}

void SettingsScreen::initWidgets() {
    const int center = width_ / 2;
    const int left = center - COLUMN_CENTER_OFFSET - OPTION_WIDTH / 2;
    const int right = center + COLUMN_CENTER_OFFSET - OPTION_WIDTH / 2;
    const int rowStep = 68;
    const int top = std::max(0, (height_ - (rowStep * 6 + OPTION_HEIGHT)) / 2);

    addWidget(std::make_shared<SliderWidget>(left, top, OPTION_WIDTH, OPTION_HEIGHT,
        translated("options.fov"), 30.0f, 110.0f, options_.fov,
        [this](float value) { options_.fov = value; }));
    addWidget(std::make_shared<ToggleWidget>(right, top, OPTION_WIDTH, OPTION_HEIGHT,
        translated("options.realmsNotifications"), options_.realmsNotifications,
        [this](bool enabled) { options_.realmsNotifications = enabled; }));

    const auto addCategory = [this](int x, int y, const std::string& label, auto screenFactory) {
        auto button = std::make_shared<ButtonWidget>(x, y, OPTION_WIDTH, OPTION_HEIGHT, label,
            [this, screenFactory] {
                if (openScreen_) {
                    auto screen = screenFactory();
                    if (screen) {
                        openScreen_(screen);
                    }
                }
            });
        button->setTextScale(2);
        button->setMarquee(true);
        addButton(std::move(button));
    };

    addCategory(left, top + rowStep, translated("options.skinCustomisation"),
        [this] {
            auto screen = std::make_shared<SkinOptionsScreen>(options_, [this] {
                if (auto self = self_.lock()) {
                    if (openScreen_) openScreen_(self);
                }
            }, [this](std::shared_ptr<Screen> s) {
                if (openScreen_) openScreen_(s);
            });
            if (auto self = self_.lock()) screen->setParent(self);
            return screen;
        });
    addCategory(right, top + rowStep, translated("options.sounds"),
        [this] {
            auto screen = std::make_shared<SoundOptionsScreen>(options_, [this] {
                if (auto self = self_.lock()) {
                    if (openScreen_) openScreen_(self);
                }
            }, [this](std::shared_ptr<Screen> s) {
                if (openScreen_) openScreen_(s);
            }, musicTracker_);
            if (auto self = self_.lock()) screen->setParent(self);
            return screen;
        });
    addCategory(left, top + rowStep * 2, translated("options.video"),
        [this] {
            auto screen = std::make_shared<VideoOptionsScreen>(options_, [this] {
                if (auto self = self_.lock()) {
                    if (openScreen_) openScreen_(self);
                }
            }, [this](std::shared_ptr<Screen> s) {
                if (openScreen_) openScreen_(s);
            });
            if (auto self = self_.lock()) screen->setParent(self);
            return screen;
        });
    addCategory(right, top + rowStep * 2, translated("options.controls"),
        [this] {
            auto screen = std::make_shared<ControlsOptionsScreen>(options_, [this] {
                if (auto self = self_.lock()) {
                    if (openScreen_) openScreen_(self);
                }
            }, [this](std::shared_ptr<Screen> s) {
                if (openScreen_) openScreen_(s);
            });
            if (auto self = self_.lock()) screen->setParent(self);
            return screen;
        });
    addCategory(left, top + rowStep * 3, translated("options.language"),
        [this] {
            auto screen = std::make_shared<LanguageOptionsScreen>(options_, [this] {
                if (auto self = self_.lock()) {
                    if (openScreen_) openScreen_(self);
                }
            }, [this](std::shared_ptr<Screen> s) {
                if (openScreen_) openScreen_(s);
            });
            if (auto self = self_.lock()) screen->setParent(self);
            return screen;
        });
    addCategory(right, top + rowStep * 3, translated("options.chat.title"),
        [this] {
            auto screen = std::make_shared<ChatOptionsScreen>(options_, [this] {
                if (auto self = self_.lock()) {
                    if (openScreen_) openScreen_(self);
                }
            }, [this](std::shared_ptr<Screen> s) {
                if (openScreen_) openScreen_(s);
            });
            if (auto self = self_.lock()) screen->setParent(self);
            return screen;
        });
    addCategory(left, top + rowStep * 4, translated("options.resourcepack"),
        [this, label = translated("options.resourcepack")] {
            statusMessage_ = Texts::TranslatableText(
                "javastone.options.unavailable", Texts::TranslatableText::Arguments{label}).getString();
            return nullptr;
        });
    addCategory(right, top + rowStep * 4, translated("options.accessibility.title"),
        [this] {
            auto screen = std::make_shared<AccessibilityScreen>(options_, [this] {
                if (auto self = self_.lock()) {
                    if (openScreen_) openScreen_(self);
                }
            }, [this](std::shared_ptr<Screen> s) {
                if (openScreen_) openScreen_(s);
            });
            if (auto self = self_.lock()) screen->setParent(self);
            return screen;
        });

    auto doneButton = std::make_shared<ButtonWidget>(center - OPTION_WIDTH / 2,
        top + rowStep * 6, OPTION_WIDTH, OPTION_HEIGHT, translated("gui.done"),
        [this] { if (onDone_) onDone_(); });
    doneButton->setTextScale(2);
    addButton(std::move(doneButton));
}

void SettingsScreen::render(const DrawContext& context, double mouseX, double mouseY) {
    if (context.fill) context.fill(0, 0, width_, height_, 0xd0202020u);
    if (context.text) context.text(translated("options.title"), width_ / 2, 15,
                                   0xffffffffu, true, 3);
    Screen::render(context, mouseX, mouseY);
    if (context.text && !statusMessage_.empty()) {
        context.text(statusMessage_, width_ / 2, height_ - 22, 0xffffcc66u, true, 1);
    }
}

bool SettingsScreen::keyPressed(int key) {
    if (key == 256) {
        if (onDone_) onDone_();
        return true;
    }
    return Screen::keyPressed(key);
}

}
