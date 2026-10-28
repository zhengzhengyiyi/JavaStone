#include "client/gui/screen/DirectConnectScreen.h"
#include "client/gui/Screen.h"
#include "util/text/TextPackage.h"

#include <algorithm>
#include <GLFW/glfw3.h>

namespace Client::Gui {
namespace {

std::string translated(const std::string& key) {
    return Texts::TranslatableText(key).getString();
}

}

DirectConnectScreen::DirectConnectScreen(ConnectCallback callback, ServerInfo serverInfo)
    : Screen(translated("selectServer.direct"))
    , callback_(std::move(callback))
    , serverInfo_(std::move(serverInfo)) {
}

void DirectConnectScreen::init(int width, int height) {
    Screen::init(width, height);
}

void DirectConnectScreen::initWidgets() {
    const int center = width_ / 2;
    const int topY = height_ / 4;
    const int elementWidth = 300; // Wider than Java's 200
    const int elementHeight = 40;

    // In Java: addressField = new TextFieldWidget(font, width/2 - 100, 116, 200, 20, ...)
    // Make it wider - create this first like CreateWorldScreen does
    addressField_ = addTextField(std::make_shared<TextFieldWidget>(
        center - elementWidth / 2, 116, elementWidth, elementHeight,
        translated("addServer.enterIp"),
        serverInfo_.ip + ":" + std::to_string(serverInfo_.port),
        [this](const std::string&) {
            onAddressFieldChanged();
        }
    ));

    // In Java: selectServerButton = addButton(new ButtonWidget(width/2 - 100, height/4 + 96 + 12, 200, 20, ...))
    selectServerButton_ = addButton(std::make_shared<ButtonWidget>(
        center - elementWidth / 2, topY + 96 + 12, elementWidth, elementHeight,
        translated("selectServer.select"),
        [this] { saveAndClose(); }
    ));
    // Make the join server button always active
    selectServerButton_->setActive(true);

    // In Java: addButton(new ButtonWidget(width/2 - 100, height/4 + 120 + 12, 200, 20, ...))
    auto cancelButton = std::make_shared<ButtonWidget>(
        center - elementWidth / 2, topY + 96 + 12 + elementHeight + 20, elementWidth, elementHeight,
        translated("gui.cancel"),
        [this] {
            if (callback_) {
                callback_(false, serverInfo_);
            }
        }
    );
    addButton(cancelButton);

    // In Java: setInitialFocus(addressField)
    // Use Screen's changeFocus to properly set focus
    changeFocus(true);

    onAddressFieldChanged();
}

void DirectConnectScreen::tick() {
    // In Java: addressField.tick()
    // TextFieldWidget doesn't have tick in our implementation
}

void DirectConnectScreen::render(const DrawContext& context, double mouseX, double mouseY) {
    // In Java: renderBackground()
    if (context.fill) {
        context.fill(0, 0, width_, height_, 0xff18202au);
    }

    // In Java: drawCenteredString(this.font, this.title.asFormattedString(), ...)
    if (context.text) {
        context.text(title_, width_ / 2 - 100, 40, 0xFFFFFF, true, 200);
    }

    // In Java: drawString(this.font, I18n.translate("addServer.enterIp"), ...)
    if (context.text) {
        context.text(translated("addServer.enterIp"), width_ / 2 - 100, 100, 0xA0A0A0, true, 200);
    }

    Screen::render(context, mouseX, mouseY);
}

bool DirectConnectScreen::keyPressed(int key) {
    // In Java: if (getFocused() == addressField && (key == ENTER || key == TAB))
    // Only intercept Enter/Tab if address field is focused
    if (addressField_ && addressField_->isFocused() && (key == GLFW_KEY_ENTER || key == GLFW_KEY_TAB)) {
        saveAndClose();
        return true;
    }

    // Otherwise, let Screen handle it (passes to widgets)
    return Screen::keyPressed(key);
}

bool DirectConnectScreen::charTyped(char character) {
    return Screen::charTyped(character);
}

void DirectConnectScreen::removed() {
    // In Java: minecraft.keyboard.enableRepeatEvents(false)
    // In Java: minecraft.options.lastServer = addressField.getText()
    // Save the last server address
    if (addressField_) {
        const std::string address = addressField_->getText();
        // TODO: Save to options
    }
}

void DirectConnectScreen::saveAndClose() {
    // In Java: serverEntry.address = addressField.getText()
    if (addressField_) {
        const std::string address = addressField_->getText();
        size_t colonPos = address.find(':');
        if (colonPos != std::string::npos) {
            serverInfo_.ip = address.substr(0, colonPos);
            try {
                serverInfo_.port = std::stoi(address.substr(colonPos + 1));
            } catch (...) {
                serverInfo_.port = 25565;
            }
        } else {
            serverInfo_.ip = address;
            serverInfo_.port = 25565;
        }
    }

    // In Java: callback.accept(true)
    // Use callback directly instead of opening ConnectScreen to avoid crash
    if (callback_) {
        callback_(true, serverInfo_);
    }
}

void DirectConnectScreen::onAddressFieldChanged() {
    // In Java: selectServerButton.active = !addressField.getText().isEmpty() && addressField.getText().split(":").length > 0
    // But we want the button to always be active, so we don't disable it
    // Just keep it always active (already set in initWidgets)
}

} // namespace Client::Gui
