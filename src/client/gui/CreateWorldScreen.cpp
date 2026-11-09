#include "client/gui/CreateWorldScreen.h"
#include "util/Logger.h"
#include "util/text/TextPackage.h"

#include <algorithm>
#include <iostream>

namespace Client::Gui {
namespace {

std::string translated(const std::string& key) {
    return Texts::TranslatableText(key).getString();
}

int scaleAroundCenter(int position, int center) {
    return center + 2 * (position - center);
}

int scaleForegroundPosition(int position, int center) {
    return center + (3 * (position - center)) / 2;
}

int scaleForegroundSize(int size) {
    return (3 * size + 1) / 2;
}

}

CreateWorldScreen::CreateWorldScreen(BackHandler backHandler, CreateHandler createHandler)
    : Screen("selectWorld.newWorld"), backHandler_(std::move(backHandler)), createHandler_(std::move(createHandler)) {
    worldName_ = "New World";
    seed_ = "";
    gameMode_ = "survival";
    cheatsEnabled_ = false;
    gameModeIndex_ = 0;
}

void CreateWorldScreen::setSelf(std::shared_ptr<Screen> self) {
    self_ = self;
}

void CreateWorldScreen::recreateLevel(const std::string& levelName, const std::string& seed,
                                      const std::string& gameMode, bool cheatsEnabled) {
    worldName_ = levelName;
    seed_ = seed;
    gameMode_ = gameMode;
    cheatsEnabled_ = cheatsEnabled;
    static const std::string modes[] = {"survival", "creative", "adventure", "spectator"};
    gameModeIndex_ = 0;
    for (int i = 0; i < 4; ++i) {
        if (modes[i] == gameMode_) { gameModeIndex_ = i; break; }
    }
}

void CreateWorldScreen::init(int width, int height) {
    Screen::init(width, height);
}

void CreateWorldScreen::render(const DrawContext& context, double mouseX, double mouseY) {
    if (context.fill) {
        context.fill(0, 0, width_, height_, 0xffc6c6c6u);
        context.fill(0, 0, width_, height_, 0x60050505u);
    }

    Screen::render(context, mouseX, mouseY);
}

void CreateWorldScreen::removed() {
    // Don't call backHandler_ here - it's called by the parent screen management
}

void CreateWorldScreen::initWidgets() {
    const int center = width_ / 2;
    const int verticalCenter = height_ / 2;
    const int buttonWidth = scaleForegroundSize(400);
    const int buttonHeight = scaleForegroundSize(40);
    const int smallButtonWidth = scaleForegroundSize(196);
    const int textFieldWidth = scaleForegroundSize(300);
    const int textFieldHeight = scaleForegroundSize(30);
    
    // World name text field
    auto nameField = std::make_shared<TextFieldWidget>(
        scaleForegroundPosition(center - textFieldWidth / 2, center),
        scaleForegroundPosition(verticalCenter - 100, verticalCenter),
        textFieldWidth, textFieldHeight,
        translated("selectWorld.enterName"),
        worldName_,
        [this](const std::string& value) {
            worldName_ = value;
        });
    addTextField(nameField);
    
    // Seed text field
    auto seedField = std::make_shared<TextFieldWidget>(
        scaleForegroundPosition(center - textFieldWidth / 2, center),
        scaleForegroundPosition(verticalCenter - 40, verticalCenter),
        textFieldWidth, textFieldHeight,
        translated("selectWorld.enterSeed"),
        seed_,
        [this](const std::string& value) {
            seed_ = value;
        });
    addTextField(seedField);
    
    // Game mode label (static text shown via context.text in render)
    // For now, we'll use a toggle to cycle through game modes
    auto gameModeButton = std::make_shared<ButtonWidget>(
        scaleForegroundPosition(center - textFieldWidth / 2, center),
        scaleForegroundPosition(verticalCenter + 20, verticalCenter),
        textFieldWidth, buttonHeight,
        translated("gameMode.survival"),
        [this] {
            // Cycle through game modes
            const std::string modes[] = {"survival", "creative", "adventure", "spectator"};
            gameModeIndex_ = (gameModeIndex_ + 1) % 4;
            gameMode_ = modes[gameModeIndex_];
            // Update button label (this is a simple approach - in a real implementation,
            // we'd store the button reference and update it)
        });
    gameModeButton->setTextScale(2);
    addButton(gameModeButton);
    
    // Cheats toggle
    auto cheatsToggle = std::make_shared<ToggleWidget>(
        scaleForegroundPosition(center - textFieldWidth / 2, center),
        scaleForegroundPosition(verticalCenter + 80, verticalCenter),
        textFieldWidth, buttonHeight,
        translated("selectWorld.allowCheats"),
        cheatsEnabled_,
        [this](bool value) {
            cheatsEnabled_ = value;
        });
    addWidget(cheatsToggle);
    
    // Create button
    auto createButton = std::make_shared<ButtonWidget>(
        scaleForegroundPosition(center - 200, center),
        scaleForegroundPosition(verticalCenter + 140, verticalCenter),
        buttonWidth, buttonHeight,
        translated("selectWorld.create"),
        [this] { createWorld(); });
    createButton->setTextScale(2);
    addButton(createButton);
    
    // Cancel button
    auto cancelButton = std::make_shared<ButtonWidget>(
        scaleForegroundPosition(center - 200, center),
        scaleForegroundPosition(verticalCenter + 200, verticalCenter),
        buttonWidth, buttonHeight,
        translated("gui.cancel"),
        [this] { cancel(); });
    cancelButton->setTextScale(2);
    addButton(cancelButton);
}

void CreateWorldScreen::createWorld() {
    ::util::Logger::info("World", "CreateWorldScreen::createWorld() called with: name=" + worldName_
              + ", seed=" + seed_ + ", mode=" + gameMode_
              + ", cheats=" + (cheatsEnabled_ ? "true" : "false"));
    if (createHandler_) {
        ::util::Logger::debug("World", "CreateWorldScreen: Calling createHandler_");
        createHandler_(worldName_, seed_, gameMode_, cheatsEnabled_);
    } else {
        ::util::Logger::warn("World", "CreateWorldScreen: createHandler_ is null!");
    }
}

void CreateWorldScreen::cancel() {
    if (backHandler_) {
        backHandler_();
    }
}

}
