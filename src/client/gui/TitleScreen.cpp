#include "client/gui/TitleScreen.h"
#include "util/text/TextPackage.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <ctime>
#include <fstream>
#include <random>
#include <sstream>
#include <utility>

namespace Client::Gui {
namespace {

std::string translated(const std::string& key) {
    return Texts::TranslatableText(key).getString();
}

// Java SplashTextResourceSupplier: texts/splashes.txt lines, with the
// date-based overrides checked before the random pick.
std::string pickSplashText(const std::filesystem::path& assetsRoot,
                           const std::string& username) {
    const std::time_t now = std::time(nullptr);
    std::tm local{};
#if defined(_WIN32)
    localtime_s(&local, &now);
#else
    localtime_r(&now, &local);
#endif
    const int month = local.tm_mon + 1;
    const int day = local.tm_mday;
    if (month == 12 && day == 24) return "Merry X-mas!";
    if (month == 1 && day == 1) return "Happy new year!";
    if (month == 10 && day == 31) return "OOoooOOOoooo! Spooky!";

    static std::vector<std::string> splashes;
    static bool loaded = false;
    if (!loaded) {
        loaded = true;
        std::ifstream file(assetsRoot / "minecraft" / "texts" / "splashes.txt",
                           std::ios::binary);
        std::string line;
        while (std::getline(file, line)) {
            if (!line.empty() && line.back() == '\r') line.pop_back();
            if (!line.empty()) splashes.push_back(line);
        }
    }
    if (splashes.empty()) return {};

    std::random_device rd;
    std::mt19937 rng(rd());
    std::uniform_int_distribution<std::size_t> dist(0, splashes.size() - 1);
    // Java: session != null && RANDOM.nextInt(size) == 42 -> "NAME IS YOU".
    if (!username.empty() &&
        std::uniform_int_distribution<int>(0, static_cast<int>(splashes.size()) - 1)(rng) == 42) {
        std::string name = username;
        std::transform(name.begin(), name.end(), name.begin(),
                       [](unsigned char c) { return static_cast<char>(std::toupper(c)); });
        return name + " IS YOU";
    }
    return splashes[dist(rng)];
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

TitleScreen::TitleScreen(ActionHandler actionHandler,
                         const std::filesystem::path& assetsRoot,
                         const std::string& username)
    : Screen("JavaStone"), actionHandler_(std::move(actionHandler)),
      splashText_(pickSplashText(assetsRoot, username)) {}

void TitleScreen::initWidgets() {
    const int center = width_ / 2;
    const int verticalCenter = height_ / 2;
    const int firstButtonY = height_ / 2 - 20;
    const int buttonWidth = scaleForegroundSize(400);
    const int buttonHeight = scaleForegroundSize(40);
    const int smallButtonWidth = scaleForegroundSize(196);
    const int singleplayerX = scaleForegroundPosition(scaleAroundCenter(center - 100, center), center);
    const int singleplayerY = scaleForegroundPosition(firstButtonY, verticalCenter);

    addButton(std::make_shared<ButtonWidget>(singleplayerX, singleplayerY,
        buttonWidth, buttonHeight, translated("menu.singleplayer"),
        [this] { activate(Action::Singleplayer); }));
    addButton(std::make_shared<ButtonWidget>(singleplayerX,
        scaleForegroundPosition(firstButtonY + 48, verticalCenter), buttonWidth, buttonHeight,
        translated("menu.multiplayer"),
        [this] { activate(Action::Multiplayer); }));
    addButton(std::make_shared<ButtonWidget>(
        scaleForegroundPosition(scaleAroundCenter(center - 100, center), center),
        scaleForegroundPosition(firstButtonY + 168, verticalCenter), smallButtonWidth, buttonHeight,
        translated("menu.options"),
        [this] { activate(Action::Options); }));
    addButton(std::make_shared<ButtonWidget>(
        scaleForegroundPosition(scaleAroundCenter(center + 2, center), center),
        scaleForegroundPosition(firstButtonY + 168, verticalCenter), smallButtonWidth, buttonHeight,
        translated("menu.quit"),
        [this] { activate(Action::Quit); }));
}

void TitleScreen::render(const DrawContext& context, double mouseX, double mouseY) {
    if (context.panorama) context.panorama();
    else if (context.fill) context.fill(0, 0, width_, height_, 0xff18202au);

    // Logo metrics are needed by both the image pass and the splash text,
    // which Java anchors relative to the logo (pivot at ~73% width,
    // ~91% height of the 310x44 logo, text scaled to ~100/310 of its width).
    const int editionWidth = scaleForegroundSize(196);
    const int editionHeight = scaleForegroundSize(28);
    const int requestedLogoHalfWidth = scaleForegroundSize(310);
    const int requestedLogoHeight = scaleForegroundSize(88);
    const float logoFit = std::min({
        1.0f,
        static_cast<float>(std::max(width_ - 24, 0)) / (2.0f * requestedLogoHalfWidth),
        static_cast<float>(std::max(height_ - editionHeight - 32, 0)) / requestedLogoHeight
    });
    const int fittedLogoHalfWidth = static_cast<int>(std::lround(requestedLogoHalfWidth * logoFit));
    const int fittedLogoHeight = static_cast<int>(std::lround(requestedLogoHeight * logoFit));
    const int logoX = width_ / 2 - fittedLogoHalfWidth + 30;
    // const int logoY = std::max(12, (height_ - fittedLogoHeight - editionHeight) / 2);
    const int logoY = 150;
    const int editionY = std::min(height_ - editionHeight - 8,
                                   logoY + fittedLogoHeight - editionHeight / 3);

    if (context.image) {
        context.image("minecraft/textures/gui/title/background/panorama_overlay.png",
                      0, 0, width_, height_, 0, 0, 16, 128, 16, 128, 0xffffffffu);
        context.image("minecraft/textures/gui/title/minecraft.png",
                      logoX, logoY,
                      fittedLogoHalfWidth, fittedLogoHeight,
                      0, 0, 155, 44, 256, 256, 0xffffffffu);
        context.image("minecraft/textures/gui/title/minecraft.png",
                      logoX + fittedLogoHalfWidth, logoY,
                      fittedLogoHalfWidth, fittedLogoHeight,
                      0, 45, 155, 44, 256, 256, 0xffffffffu);
        context.image("minecraft/textures/gui/title/edition.png",
                      width_ / 2 - editionWidth / 2, editionY,
                      editionWidth, editionHeight,
                      0, 0, 98, 14, 128, 16, 0xffffffffu);
    }
    // Java TitleScreen splash: translate(width/2+90, 70) inside a
    // translate-rotate(-20deg)-scale matrix, drawn yellow. Those coords are
    // relative to Java's 310x44 logo at (width/2-137, 30); map the same
    // fractions onto this port's larger logo and scale the ~100px target
    // width by the logo-width ratio (100/310).
    if (context.rotatedText && context.textWidth && !splashText_.empty()) {
        const double nowMs = std::chrono::duration<double, std::milli>(
            std::chrono::steady_clock::now().time_since_epoch()).count();
        const float pulse = 1.8f - std::fabs(std::sin(
            std::fmod(nowMs, 1000.0) / 1000.0 * 6.283185307179586f)) * 0.1f;
        const int textWidth = context.textWidth(splashText_, 1);
        const float logoWidth = static_cast<float>(2 * fittedLogoHalfWidth);
        const float targetWidth = logoWidth * (100.0f / 310.0f);
        const float scale = textWidth > 0
            ? pulse * targetWidth / static_cast<float>(textWidth + 32) : 0.0f;
        const float pivotX = logoX + logoWidth * (227.0f / 310.0f);
        const float pivotY = logoY + fittedLogoHeight * (40.0f / 44.0f);
        context.rotatedText(splashText_, pivotX, pivotY,
                            -20.0f, scale, 0xffffff00u);
    }
    if (context.text) {
        constexpr int footerScale = 3;
        context.text("JAVASTONE", width_ / 2, height_ - 10 - 8 * footerScale,
                     0xffffffffu, true, footerScale);
    }
    Screen::render(context, mouseX, mouseY);
}

bool TitleScreen::shouldCloseOnEscape() const { return false; }

std::optional<TitleScreen::Action> TitleScreen::getLastAction() const { return lastAction_; }

void TitleScreen::activate(Action action) {
    lastAction_ = action;
    if (actionHandler_) actionHandler_(action);
}

}