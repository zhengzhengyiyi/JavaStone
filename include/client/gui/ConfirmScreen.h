#pragma once

#include "client/gui/Screen.h"

#include <functional>
#include <string>

namespace Client::Gui {

// Mirrors Java's ConfirmScreen: a modal yes/no dialog. The callback receives
// true for "yes" and false for "no"/ESC; the screen does not close on its own.
class ConfirmScreen final : public Screen {
public:
    using Callback = std::function<void(bool)>;

    ConfirmScreen(std::string title, std::string message,
                  std::string yesText, std::string noText, Callback callback);

    void init(int width, int height) override;
    void render(const DrawContext& context, double mouseX, double mouseY) override;
    bool shouldCloseOnEscape() const override { return false; }
    bool keyPressed(int key) override;

private:
    std::string message_;
    std::string yesText_;
    std::string noText_;
    Callback callback_;
    std::vector<std::string> messageLines_;
};

}
