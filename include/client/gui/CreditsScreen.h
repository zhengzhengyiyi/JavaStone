#pragma once

#include "client/gui/Screen.h"

#include <filesystem>
#include <functional>
#include <string>
#include <vector>

namespace Client::Gui {

// Mirrors Java's CreditsScreen (net.minecraft.client.gui.screen.CreditsScreen):
// the end-credits roll shown after the first End -> Overworld portal
// crossing. Scrolls texts/end.txt (with the obfuscated-word substitution
// and PLAYERNAME replacement) followed by texts/credits.txt over a
// scrolling dirt background, then closes via onClose.
class CreditsScreen final : public Screen {
public:
    using CloseAction = std::function<void()>;

    CreditsScreen(bool endCredits, std::string username,
                  std::filesystem::path assetsRoot, CloseAction onClose);

    void init(int width, int height) override;
    void tick() override;
    void render(const DrawContext& context, double mouseX, double mouseY) override;
    bool keyPressed(int key) override;
    bool shouldCloseOnEscape() const override { return false; }

private:
    void close();
    void loadCredits();
    // Word-wraps the raw credit lines using the renderer's real text
    // metrics (DrawContext::textWidth), done lazily on first render.
    void wrapCredits(const DrawContext& context);

    struct CreditLine {
        std::string text;
        bool centered = false;
    };

    bool endCredits_ = true;
    float speed_ = 0.5f;
    std::string username_;
    std::filesystem::path assetsRoot_;
    CloseAction onClose_;

    float time_ = 0.0f;
    bool creditsLoaded_ = false;
    bool creditsWrapped_ = false;
    std::vector<CreditLine> rawCredits_;
    std::vector<CreditLine> credits_;
    int creditsHeight_ = 0;
};

}
