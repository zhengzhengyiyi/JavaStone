#include "client/gui/screen/DisconnectedScreen.h"
#include "util/text/TextPackage.h"

namespace Client::Gui {
namespace {

std::string translated(const std::string& key) {
    return Texts::TranslatableText(key).getString();
}

}

DisconnectedScreen::DisconnectedScreen(std::shared_ptr<Screen> parent, const std::string& title, const std::string& reason)
    : Screen(title)
    , parent_(std::move(parent))
    , reason_(reason) {
}

void DisconnectedScreen::init(int width, int height) {
    Screen::init(width, height);
}

void DisconnectedScreen::initWidgets() {
    const int center = width_ / 2;
    const int buttonY = std::min(height_ / 2 + reasonHeight_ / 2 + 20, height_ - 30);

    // In Java: addButton(new ButtonWidget(width/2 - 100, ..., 200, 20, I18n.translate("gui.toMenu"), ...))
    auto backButton = std::make_shared<ButtonWidget>(
        center - 100, buttonY, 200, 40,
        translated("gui.toMenu"),
        [this] {
            // Return to parent screen
            // Note: In a real implementation, this would call back to open the parent screen
        }
    );
    backButton->setTextScale(2);
    addButton(backButton);
}

void DisconnectedScreen::render(const DrawContext& context, double mouseX, double mouseY) {
    // In Java: renderBackground()
    if (context.fill) {
        context.fill(0, 0, width_, height_, 0xff18202au);
    }

    // In Java: drawCenteredString(this.font, this.title.asFormattedString(), ...)
    if (context.text) {
        context.text(title_, width_ / 2 - 100, height_ / 2 - reasonHeight_ / 2 - 40, 0xAAAAAA, true, 200);
    }

    // In Java: draw the reason text line by line
    if (context.text) {
        int y = height_ / 2 - reasonHeight_ / 2;
        // For simplicity, just draw the reason as a single line
        // In Java, it wraps the text to multiple lines
        context.text(reason_, width_ / 2 - 100, y, 0xFFFFFF, true, 200);
    }

    Screen::render(context, mouseX, mouseY);
}

} // namespace Client::Gui
