#include "client/gui/EditWorldScreen.h"
#include "util/text/TextPackage.h"
#include "world/WorldSaveHandler.h"

namespace Client::Gui {
namespace {

std::string translated(const std::string& key) {
    return Texts::TranslatableText(key).getString();
}

}

EditWorldScreen::EditWorldScreen(Callback callback, std::filesystem::path levelDirectory,
                                 std::string levelName)
    : Screen("selectWorld.edit.title"), callback_(std::move(callback)),
      levelDirectory_(std::move(levelDirectory)), levelName_(std::move(levelName)) {
}

void EditWorldScreen::init(int width, int height) {
    Screen::init(width, height);

    // Java: name field at (width/2 - 100, 53, 200, 20), pre-filled with the
    // current LevelName; save enabled only when non-empty.
    nameField_ = std::make_shared<TextFieldWidget>(
        width_ / 2 - 100, 53, 200, 20,
        translated("selectWorld.enterName"), levelName_,
        [this](const std::string& value) {
            if (saveButton_) saveButton_->setActive(!value.empty());
        });
    nameField_->setTextScale(1);
    addTextField(nameField_);

    // Java: save/cancel at height/4 + 144 + 5.
    const int buttonY = height_ / 4 + 144 + 5;
    saveButton_ = std::make_shared<ButtonWidget>(
        width_ / 2 - 100, buttonY, 98, 20,
        translated("selectWorld.edit.save"),
        [this] { commit(); });
    saveButton_->setActive(!levelName_.empty());
    addButton(saveButton_);
    addButton(std::make_shared<ButtonWidget>(
        width_ / 2 + 2, buttonY, 98, 20,
        translated("gui.cancel"),
        [this] { if (callback_) callback_(false); }));

    // Java: setInitialFocus(levelNameTextField)
    for (std::size_t i = 0; i < focusableWidgets_.size(); ++i) {
        if (focusableWidgets_[i] == nameField_) {
            focusedIndex_ = i;
            nameField_->changeFocus(true);
            break;
        }
    }
}

void EditWorldScreen::render(const DrawContext& context, double mouseX, double mouseY) {
    if (context.fill) {
        context.fill(0, 0, width_, height_, 0xffc6c6c6u);
        context.fill(0, 0, width_, height_, 0x60050505u);
    }
    if (context.text) {
        context.text(getTitle(), width_ / 2, 8, 0xffffffffu, true, 1);
    }
    Screen::render(context, mouseX, mouseY);
}

bool EditWorldScreen::mouseClicked(double mouseX, double mouseY, int button) {
    return Screen::mouseClicked(mouseX, mouseY, button);
}

void EditWorldScreen::commit() {
    // Java: renameLevel(levelName, textField.getText().trim())
    std::string newName = nameField_ ? nameField_->getText() : std::string();
    const auto first = newName.find_first_not_of(" \t");
    const auto last = newName.find_last_not_of(" \t");
    newName = first == std::string::npos ? std::string() : newName.substr(first, last - first + 1);
    if (!newName.empty()) {
        // LevelStorage.renameLevel(): only Data.LevelName changes.
        world::WorldSaveHandler::renameLevelDisplayName(
            levelDirectory_ / "level.dat", newName);
    }
    if (callback_) callback_(true);
}

}
