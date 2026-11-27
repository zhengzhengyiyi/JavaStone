#include "client/gui/screen/EditServerScreen.h"
#include "util/text/TextPackage.h"

#include <algorithm>
#include <GLFW/glfw3.h>

namespace Client::Gui {
namespace {

std::string translated(const std::string& key) {
    return Texts::TranslatableText(key).getString();
}

}

EditServerScreen::EditServerScreen(DoneCallback callback, ServerInfo serverInfo, bool editing)
    : Screen(editing ? translated("addServer.title") : translated("selectServer.add"))
    , callback_(std::move(callback))
    , serverInfo_(std::move(serverInfo))
    , editing_(editing) {
}

void EditServerScreen::init(int width, int height) {
    Screen::init(width, height);
}

void EditServerScreen::tick() {
}

void EditServerScreen::initWidgets() {
    const int center = width_ / 2;
    const int topY = height_ / 4;
    const int elementWidth = 300;
    const int elementHeight = 40;

    // Java EditServerScreen: "Server Name" and "Server Address" fields with
    // Done/Cancel below. Labels render above each field via TextFieldWidget.
    nameField_ = addTextField(std::make_shared<TextFieldWidget>(
        center - elementWidth / 2, topY + 20, elementWidth, elementHeight,
        translated("addServer.enterName"), serverInfo_.name,
        [this](const std::string&) { updateDoneButton(); }
    ));

    std::string addressText = serverInfo_.ip;
    if (!addressText.empty()) {
        addressText += ":" + std::to_string(serverInfo_.port);
    }
    addressField_ = addTextField(std::make_shared<TextFieldWidget>(
        center - elementWidth / 2, topY + 75, elementWidth, elementHeight,
        translated("addServer.enterIp"), addressText,
        [this](const std::string&) { updateDoneButton(); }
    ));

    doneButton_ = addButton(std::make_shared<ButtonWidget>(
        center - elementWidth / 2, topY + 135, elementWidth / 2 - 5, elementHeight,
        translated("gui.done"),
        [this] { saveAndClose(); }
    ));

    auto cancelButton = std::make_shared<ButtonWidget>(
        center + 5, topY + 135, elementWidth / 2 - 5, elementHeight,
        translated("gui.cancel"),
        [this] {
            if (callback_) callback_(false, serverInfo_);
        }
    );
    addButton(cancelButton);

    // Java: focus the name field first, Tab moves to the address field.
    changeFocus(true);
    updateDoneButton();
}

void EditServerScreen::render(const DrawContext& context, double mouseX, double mouseY) {
    if (context.fill) {
        context.fill(0, 0, width_, height_, 0xff18202au);
    }
    if (context.text) {
        context.text(title_, width_ / 2, height_ / 4 - 20, 0xFFFFFF, true, 2);
    }
    Screen::render(context, mouseX, mouseY);
}

bool EditServerScreen::keyPressed(int key) {
    // Enter in either field saves, like Java's text-field enter handling.
    if ((key == GLFW_KEY_ENTER || key == GLFW_KEY_KP_ENTER) &&
        doneButton_ && doneButton_->isActive()) {
        saveAndClose();
        return true;
    }
    return Screen::keyPressed(key);
}

bool EditServerScreen::charTyped(char character) {
    return Screen::charTyped(character);
}

void EditServerScreen::updateDoneButton() {
    // Java: Done is only active once the address field has text.
    if (doneButton_) {
        doneButton_->setActive(addressField_ && !addressField_->getText().empty());
    }
}

void EditServerScreen::saveAndClose() {
    if (!addressField_) return;
    const std::string address = addressField_->getText();
    if (address.empty()) return;

    std::string ip = address;
    int port = 25565;
    const std::size_t colonPos = address.rfind(':');
    const bool hasPort = colonPos != std::string::npos &&
        address.find(':') == colonPos; // exactly one colon -> host:port
    if (hasPort) {
        ip = address.substr(0, colonPos);
        try {
            port = std::stoi(address.substr(colonPos + 1));
        } catch (...) {
            port = 25565;
        }
    }
    if (ip.empty()) return;

    serverInfo_.ip = ip;
    serverInfo_.port = port;
    serverInfo_.name = nameField_ ? nameField_->getText() : "";
    if (serverInfo_.name.empty()) serverInfo_.name = ip; // Java falls back to address

    if (callback_) callback_(true, serverInfo_);
}

} // namespace Client::Gui
