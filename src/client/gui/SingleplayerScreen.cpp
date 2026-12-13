#include "client/gui/SingleplayerScreen.h"
#include "client/gui/ConfirmScreen.h"
#include "client/gui/CreateWorldScreen.h"
#include "client/gui/EditWorldScreen.h"
#include "util/Logger.h"
#include "util/text/TextPackage.h"
#include "world/WorldSaveHandler.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <ctime>
#include <fstream>
#include <iostream>
#include <sstream>
#include <system_error>

namespace Client::Gui {
namespace {

std::string translated(const std::string& key) {
    return Texts::TranslatableText(key).getString();
}

std::string translatedWithArg(const std::string& key, const std::string& arg) {
    return Texts::TranslatableText(key, Texts::TranslatableText::Arguments{arg}).getString();
}

std::string lowercase(std::string value) {
    for (char& c : value) {
        if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
    }
    return value;
}

// Java: new SimpleDateFormat() with the default (en_US) pattern "M/d/yy, h:mm a".
std::string formatTimestamp(long long timestamp) {
    const std::time_t time = static_cast<std::time_t>(timestamp / 1000);
    const std::tm* tm = std::localtime(&time);
    if (!tm) return "";
    int hour = tm->tm_hour % 12;
    if (hour == 0) hour = 12;
    char buffer[64];
    std::snprintf(buffer, sizeof(buffer), "%d/%d/%02d, %d:%02d %s",
                  tm->tm_mon + 1, tm->tm_mday, tm->tm_year % 100,
                  hour, tm->tm_min, tm->tm_hour < 12 ? "AM" : "PM");
    return std::string(buffer);
}

std::string formatGameMode(const std::string& gameMode) {
    if (gameMode == "survival") return translated("gameMode.survival");
    if (gameMode == "creative") return translated("gameMode.creative");
    if (gameMode == "adventure") return translated("gameMode.adventure");
    if (gameMode == "spectator") return translated("gameMode.spectator");
    return gameMode;
}

// Maps the stored DataVersion to the version name Java would show.
std::string formatVersionName(int dataVersion) {
    if (dataVersion == 19133) return "1.14.4";
    if (dataVersion > 0) return std::to_string(dataVersion);
    return translated("selectWorld.versionUnknown");
}

// Java: iconFile = levelStorage.resolveFile(name, "icon.png"). Only treat it
// as an icon when it is a PNG — a corrupt file would fail texture decoding.
bool hasPngSignature(const std::filesystem::path& path) {
    std::ifstream file(path, std::ios::binary);
    unsigned char header[8] = {0};
    file.read(reinterpret_cast<char*>(header), sizeof(header));
    static constexpr unsigned char kPngMagic[8] = {0x89, 'P', 'N', 'G', 0x0d, 0x0a, 0x1a, 0x0a};
    return file.gcount() == 8 && std::equal(kPngMagic, kPngMagic + 8, header);
}

int floorDiv(int value, int divisor) {
    int quotient = value / divisor;
    if (value % divisor < 0) --quotient;
    return quotient;
}

constexpr const char* kBackgroundTexture = "minecraft/textures/gui/options_background.png";
constexpr const char* kUnknownServerTexture = "minecraft/textures/misc/unknown_server.png";
constexpr const char* kWorldSelectionTexture = "minecraft/textures/gui/world_selection.png";

}

SingleplayerScreen::SingleplayerScreen(BackHandler backHandler, SelectHandler selectHandler,
                                       OpenScreenHandler openScreenHandler,
                                       StartNewWorldHandler startNewWorldHandler,
                                       std::filesystem::path savesDirectory)
        : Screen("menu.singleplayer"), backHandler_(std::move(backHandler)),
          selectHandler_(std::move(selectHandler)), openScreenHandler_(std::move(openScreenHandler)),
          startNewWorldHandler_(std::move(startNewWorldHandler)), savesDirectory_(std::move(savesDirectory)) {
}

void SingleplayerScreen::setSelf(std::shared_ptr<Screen> self) {
    self_ = self;
}

void SingleplayerScreen::init(int width, int height) {
    // Java GUI space is 854x480; scale it to the window so the screen matches
    // the enlarged UI used by the other screens.
    uiScale_ = std::max(0.5f, std::min(static_cast<float>(width) / kGuiWidth,
                                     static_cast<float>(height) / kGuiHeight));
    uiWidth_ = static_cast<int>(std::lround(width / uiScale_));
    uiHeight_ = static_cast<int>(std::lround(height / uiScale_));
    loadLevels();
    needsReload_ = false;
    Screen::init(width, height);
    filterEntries();
    worldSelected(false);
}

DrawContext SingleplayerScreen::virtualContext(const DrawContext& context) const {
    DrawContext scaled = context;
    const float s = uiScale_;
    const int ts = uiTextScale();
    const auto X = [s](int v) { return static_cast<int>(std::lround(v * s)); };
    if (context.fill) {
        scaled.fill = [context, X](int x, int y, int w, int h, unsigned int color) {
            context.fill(X(x), X(y), X(w), X(h), color);
        };
    }
    if (context.image) {
        scaled.image = [context, X](const std::string& asset, int x, int y, int w, int h,
                                    int u, int v, int sw, int sh, int tw, int th,
                                    unsigned int tint) {
            context.image(asset, X(x), X(y), X(w), X(h), u, v, sw, sh, tw, th, tint);
        };
    }
    if (context.text) {
        scaled.text = [context, X, ts](const std::string& text, int x, int y,
                                       unsigned int color, bool centered, int scale) {
            context.text(text, X(x), X(y), color, centered, scale * ts);
        };
    }
    if (context.textWidth) {
        scaled.textWidth = [context, s, ts](const std::string& text, int scale) {
            return context.textWidth
                ? static_cast<int>(std::lround(context.textWidth(text, scale * ts) / s))
                : 0;
        };
    }
    if (context.clip) {
        scaled.clip = [context, X](int x, int y, int w, int h) {
            context.clip(X(x), X(y), X(w), X(h));
        };
    }
    if (context.resetClip) {
        scaled.resetClip = context.resetClip;
    }
    return scaled;
}

void SingleplayerScreen::tick() {
    if (needsReload_) {
        loadLevels();
        needsReload_ = false;
    }
}

void SingleplayerScreen::render(const DrawContext& context, double mouseX, double mouseY) {
    // Java SelectWorldScreen does not paint a screen background — the panorama
    // renders behind it (same as TitleScreen), and WorldListWidget paints its
    // own darkened options_background panel over the list area.
    if (context.panorama) context.panorama();
    else if (context.fill) context.fill(0, 0, width_, height_, 0xff18202au);

    const DrawContext virtualDraw = virtualContext(context);
    const double virtualMouseX = mouseX / uiScale_;
    const double virtualMouseY = mouseY / uiScale_;

    renderWorldList(virtualDraw, virtualMouseX, virtualMouseY);

    // Java: title is drawn after the list/search box, before the buttons.
    if (virtualDraw.text) {
        virtualDraw.text(getTitle(), uiWidth_ / 2, 8, 0xffffffffu, true, 1);
    }

    Screen::render(context, mouseX, mouseY);

    // Java TextFieldWidget shows its message as a hint while the text is
    // empty and the field is not focused.
    if (searchBox_ && virtualDraw.text && searchBox_->getText().empty() && !searchBox_->isFocused()) {
        virtualDraw.text(translated("selectWorld.search"), uiWidth_ / 2 - 100 + 4, 28,
                         0xffa0a0a0u, false, 1);
    }
}

void SingleplayerScreen::removed() {
    // Don't call backHandler_ here - it's called by the parent screen management
}

bool SingleplayerScreen::mouseClicked(double mouseX, double mouseY, int button) {
    if (button != 0) return Screen::mouseClicked(mouseX, mouseY, button);

    // WorldListWidget.Entry.mouseClicked(): select the entry, then play when
    // the icon area is clicked or the entry is double-clicked (<250ms).
    const double virtualMouseX = mouseX / uiScale_;
    const double virtualMouseY = mouseY / uiScale_;
    const int entryIndex = getEntryIndexAtPosition(virtualMouseX, virtualMouseY);
    if (entryIndex >= 0) {
        selectedEntry_ = entryIndex;
        worldSelected(true);
        const long long now = std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::steady_clock::now().time_since_epoch()).count();
        if (virtualMouseX - getRowLeft() <= 32.0 || now - lastEntryClickTime_ < 250) {
            playSelectedWorld();
        }
        lastEntryClickTime_ = now;
        return true;
    }

    return Screen::mouseClicked(mouseX, mouseY, button);
}

bool SingleplayerScreen::mouseScrolled(double amount) {
    const int maxScroll = getMaxScroll();
    if (maxScroll <= 0) return false;
    // EntryListWidget.mouseScrolled(): scrollAmount -= amount * itemHeight / 2
    setScrollAmount(getScrollAmount() - amount * kItemHeight / 2.0);
    return true;
}

bool SingleplayerScreen::keyPressed(int key) {
    // Java's entry list moves the selection with up/down when it has focus.
    if ((key == 265 || key == 264) && !entries_.empty()) {
        const int direction = key == 265 ? -1 : 1;
        int index = selectedEntry_ < 0
            ? (direction > 0 ? 0 : static_cast<int>(entries_.size()) - 1)
            : selectedEntry_ + direction;
        index = std::clamp(index, 0, static_cast<int>(entries_.size()) - 1);
        selectedEntry_ = index;
        worldSelected(true);
        ensureEntryVisible(index);
        return true;
    }
    // Java: ESC closes the screen back to the parent.
    if (key == 256) {
        if (backHandler_) backHandler_();
        return true;
    }
    return Screen::keyPressed(key);
}

void SingleplayerScreen::initWidgets() {
    // Widgets use real pixels: virtual (854x480-space) coords scaled by uiScale_.
    const auto S = [this](double v) { return static_cast<int>(std::lround(v * uiScale_)); };
    const int textScale = uiTextScale();

    // SelectWorldScreen.init(): search box at (width/2 - 100, 22, 200, 20);
    // changes re-filter the world list.
    searchBox_ = std::make_shared<TextFieldWidget>(
        S(uiWidth_ / 2.0 - 100), S(22), S(200), S(20),
        "", "",
        [this](const std::string&) { filterEntries(); });
    searchBox_->setTextScale(textScale);
    addTextField(searchBox_);

    // Bottom row 1 (height - 52): Play Selected World / Create New World.
    // Buttons are 16px tall so the two rows get visible breathing room.
    selectButton_ = std::make_shared<ButtonWidget>(
        S(uiWidth_ / 2.0 - 154), S(uiHeight_ - 52), S(150), S(16),
        translated("selectWorld.select"),
        [this] { playSelectedWorld(); });
    selectButton_->setTextScale(textScale);
    addButton(selectButton_);
    auto createButton = std::make_shared<ButtonWidget>(
        S(uiWidth_ / 2.0 + 4), S(uiHeight_ - 52), S(150), S(16),
        translated("selectWorld.create"),
        [this] { createNewWorld(); });
    createButton->setTextScale(textScale);
    addButton(createButton);

    // Bottom row 2 (height - 28): Edit / Delete / Re-Create / Cancel.
    editButton_ = std::make_shared<ButtonWidget>(
        S(uiWidth_ / 2.0 - 154), S(uiHeight_ - 28), S(72), S(16),
        translated("selectWorld.edit"),
        [this] { editWorld(); });
    editButton_->setTextScale(textScale);
    addButton(editButton_);
    deleteButton_ = std::make_shared<ButtonWidget>(
        S(uiWidth_ / 2.0 - 76), S(uiHeight_ - 28), S(72), S(16),
        translated("selectWorld.delete"),
        [this] { deleteWorld(); });
    deleteButton_->setTextScale(textScale);
    addButton(deleteButton_);
    recreateButton_ = std::make_shared<ButtonWidget>(
        S(uiWidth_ / 2.0 + 4), S(uiHeight_ - 28), S(72), S(16),
        translated("selectWorld.recreate"),
        [this] { recreateWorld(); });
    recreateButton_->setTextScale(textScale);
    addButton(recreateButton_);
    auto cancelButton = std::make_shared<ButtonWidget>(
        S(uiWidth_ / 2.0 + 82), S(uiHeight_ - 28), S(72), S(16),
        translated("gui.cancel"),
        [this] {
            if (backHandler_) backHandler_();
        });
    cancelButton->setTextScale(textScale);
    addButton(cancelButton);

    // Java: setInitialFocus(searchBox).
    for (std::size_t i = 0; i < focusableWidgets_.size(); ++i) {
        if (focusableWidgets_[i] == searchBox_) {
            focusedIndex_ = i;
            searchBox_->changeFocus(true);
            break;
        }
    }
}

void SingleplayerScreen::loadLevels() {
    levels_.clear();
    scanSavesDirectory();
    filterEntries();
}

void SingleplayerScreen::filterEntries() {
    // WorldListWidget.filter(): keep levels whose display name or level id
    // contains the search text (case-insensitive).
    const std::string filter = lowercase(searchBox_ ? searchBox_->getText() : std::string());
    entries_.clear();
    for (int i = 0; i < static_cast<int>(levels_.size()); ++i) {
        const LevelSummary& level = levels_[i];
        if (lowercase(level.name).find(filter) != std::string::npos ||
            lowercase(level.levelId).find(filter) != std::string::npos) {
            entries_.push_back(i);
        }
    }

    // Keep the selection if it survived the filter, like Java keeping the
    // selected Entry while it remains in the list.
    if (selectedEntry_ >= 0) {
        const LevelSummary* selected = selectedLevel();
        const bool stillVisible = selected && std::find(entries_.begin(), entries_.end(),
            static_cast<int>(selected - levels_.data())) != entries_.end();
        if (!stillVisible) {
            selectedEntry_ = -1;
            worldSelected(false);
        }
    } else {
        worldSelected(false);
    }
    setScrollAmount(getScrollAmount());
}

void SingleplayerScreen::scanSavesDirectory() {
    std::error_code ec;

    if (!std::filesystem::exists(savesDirectory_, ec)) {
        if (ec) return;
        std::filesystem::create_directories(savesDirectory_, ec);
        return;
    }

    for (const auto& entry : std::filesystem::directory_iterator(savesDirectory_, ec)) {
        if (ec || !entry.is_directory()) continue;

        const std::filesystem::path levelDatPath = entry.path() / "level.dat";
        if (std::filesystem::exists(levelDatPath, ec)) {
            try {
                LevelSummary summary = parseLevelDat(levelDatPath);
                summary.directory = entry.path();
                summary.levelId = entry.path().filename().string();
                // Java: iconFile = levelStorage.resolveFile(name, "icon.png")
                const std::filesystem::path iconPath = entry.path() / "icon.png";
                summary.hasIconFile =
                    std::filesystem::is_regular_file(iconPath) && hasPngSignature(iconPath);
                levels_.push_back(summary);
            } catch (...) {
                // Skip corrupted saves
            }
        }
    }

    // Java: Collections.sort(levels) — LevelSummary sorts by lastPlayed desc.
    std::sort(levels_.begin(), levels_.end(), [](const LevelSummary& a, const LevelSummary& b) {
        return a.lastPlayed > b.lastPlayed;
    });
}

LevelSummary SingleplayerScreen::parseLevelDat(const std::filesystem::path& levelDatPath) {
    LevelSummary summary;

    std::ifstream file(levelDatPath, std::ios::binary);
    if (!file.is_open()) {
        summary.name = "Unknown World";
        summary.gameMode = "survival";
        summary.hardcore = false;
        summary.cheatsEnabled = false;
        summary.lastPlayed = 0;
        summary.version = 0;
        return summary;
    }

    world::SavedWorldMetadata metadata;
    if (world::WorldSaveHandler::readWorldMetadataFile(levelDatPath, metadata)) {
        summary.name = metadata.levelName;
        summary.gameMode = metadata.gameMode;
        summary.lastPlayed = metadata.lastPlayed;
        summary.version = metadata.dataVersion;
        summary.hardcore = metadata.hardcore;
        summary.cheatsEnabled = metadata.allowCommands;
        summary.seed = metadata.seed;
        summary.difficulty = metadata.difficulty;
        summary.structures = metadata.structures;
        summary.bonusChest = metadata.bonusChest;
        summary.generatorType = metadata.generatorType;
        summary.flatOptions = metadata.flatOptions;
        summary.buffetOptions = metadata.buffetOptions;
    } else {
        summary.name = levelDatPath.parent_path().filename().string();
        summary.gameMode = "survival";
        summary.lastPlayed = 0;
        summary.version = 0;
    }

    if (summary.name.empty()) summary.name = levelDatPath.parent_path().filename().string();

    return summary;
}

void SingleplayerScreen::selectLevel(int index) {
    if (index >= 0 && index < static_cast<int>(entries_.size())) {
        selectedEntry_ = index;
        worldSelected(true);
    }
}

void SingleplayerScreen::createNewWorld() {
    if (openScreenHandler_) {
        // Capture startNewWorldHandler_ by value so CreateWorldScreen's lambda
        // does not depend on SingleplayerScreen staying alive — openScreen()
        // destroys SingleplayerScreen before the Create button is ever pressed.
        auto startHandler = startNewWorldHandler_;
        auto openHandler  = openScreenHandler_;
        auto selfWeak     = self_;
        auto savesDir     = savesDirectory_.string();
        auto createWorldScreen = std::make_shared<CreateWorldScreen>(
            [selfWeak, openHandler]() mutable {
                // Back handler - return to the singleplayer screen
                if (openHandler) {
                    if (auto self = selfWeak.lock()) openHandler(self);
                }
            },
            [startHandler](const world::WorldCreationOptions& options) {
                // Delegate to MinecraftClient — use the captured copy, not the
                // member, because SingleplayerScreen is gone by this point.
                if (startHandler) {
                    startHandler(options);
                }
            },
            openHandler,
            savesDir
        );
        createWorldScreen->setSelf(createWorldScreen);
        openHandler(createWorldScreen);
    }
}

void SingleplayerScreen::editWorld() {
    const LevelSummary* level = selectedLevel();
    if (!level || !openScreenHandler_) return;

    // WorldListWidget.Entry.edit(): EditWorldScreen over the level directory;
    // on return the list is reloaded.
    auto selfWeak = self_;
    auto openHandler = openScreenHandler_;
    auto directory = level->directory;
    auto displayName = level->name;
    openHandler(std::make_shared<EditWorldScreen>(
        [selfWeak, openHandler](bool) {
            if (openHandler) {
                if (auto self = selfWeak.lock()) openHandler(self);
            }
        },
        directory, displayName));
}

void SingleplayerScreen::deleteWorld() {
    const LevelSummary* level = selectedLevel();
    if (!level || !openScreenHandler_) return;

    // WorldListWidget.Entry.delete(): ConfirmScreen, then LevelStorage.deleteLevel
    // (recursive directory removal) and a list reload.
    auto selfWeak = self_;
    auto openHandler = openScreenHandler_;
    const std::filesystem::path directory = level->directory;
    const std::string displayName = level->name;
    openHandler(std::make_shared<ConfirmScreen>(
        translated("selectWorld.deleteQuestion"),
        translatedWithArg("selectWorld.deleteWarning", displayName),
        translated("selectWorld.deleteButton"),
        translated("gui.cancel"),
        [selfWeak, openHandler, directory](bool confirmed) {
            if (confirmed) {
                std::error_code ec;
                std::filesystem::remove_all(directory, ec);
                if (ec) {
                    ::util::Logger::warn("World", "Failed to delete world directory: " + ec.message());
                }
            }
            if (openHandler) {
                if (auto self = selfWeak.lock()) openHandler(self);
            }
        }));
}

void SingleplayerScreen::recreateWorld() {
    const LevelSummary* level = selectedLevel();
    if (!level || !openScreenHandler_) return;

    // WorldListWidget.Entry.recreate(): a CreateWorldScreen prefilled with the
    // world's LevelProperties via recreateLevel().
    auto startHandler = startNewWorldHandler_;
    auto openHandler  = openScreenHandler_;
    auto selfWeak     = self_;
    auto savesDir     = savesDirectory_.string();
    auto createWorldScreen = std::make_shared<CreateWorldScreen>(
        [selfWeak, openHandler]() mutable {
            if (openHandler) {
                if (auto self = selfWeak.lock()) openHandler(self);
            }
        },
        [startHandler](const world::WorldCreationOptions& options) {
            if (startHandler) {
                startHandler(options);
            }
        },
        openHandler,
        savesDir
    );
    // Java WorldListWidget.Entry.recreate(): prefill from the world's
    // LevelProperties so Re-Create reproduces its generation options.
    world::WorldCreationOptions options;
    options.levelName = level->name;
    options.seedText = std::to_string(level->seed);
    options.gameMode = level->gameMode;
    options.hardcore = level->hardcore;
    options.difficulty = level->difficulty;
    options.allowCommands = level->cheatsEnabled;
    options.structures = level->structures;
    options.bonusChest = level->bonusChest;
    options.generatorType = level->generatorType;
    options.flat = level->flatOptions;
    options.buffet = level->buffetOptions;
    createWorldScreen->recreateLevel(options);
    createWorldScreen->setSelf(createWorldScreen);
    openHandler(createWorldScreen);
}

void SingleplayerScreen::playSelectedWorld() {
    const LevelSummary* level = selectedLevel();
    if (level && selectHandler_) {
        selectHandler_(*level);
    }
}

void SingleplayerScreen::worldSelected(bool active) {
    // SelectWorldScreen.worldSelected(): the four world actions are only
    // enabled while an entry is selected.
    if (selectButton_) selectButton_->setActive(active);
    if (deleteButton_) deleteButton_->setActive(active);
    if (editButton_) editButton_->setActive(active);
    if (recreateButton_) recreateButton_->setActive(active);
}

const LevelSummary* SingleplayerScreen::selectedLevel() const {
    if (selectedEntry_ < 0 || selectedEntry_ >= static_cast<int>(entries_.size())) {
        return nullptr;
    }
    const int levelIndex = entries_[selectedEntry_];
    if (levelIndex < 0 || levelIndex >= static_cast<int>(levels_.size())) {
        return nullptr;
    }
    return &levels_[levelIndex];
}

int SingleplayerScreen::getRowLeft() const {
    return uiWidth_ / 2 - kRowWidth / 2 + 2;
}

int SingleplayerScreen::getRowWidth() const {
    return kRowWidth;
}

int SingleplayerScreen::getScrollbarPosition() const {
    // WorldListWidget: super.getScrollbarPosition() + 20 -> width/2 + 144.
    return uiWidth_ / 2 + kScrollbarOffset;
}

int SingleplayerScreen::getMaxScroll() const {
    const int listHeight = uiHeight_ - kListBottomOffset - kListTop;
    return std::max(0, static_cast<int>(entries_.size()) * kItemHeight - (listHeight - 4));
}

void SingleplayerScreen::setScrollAmount(double amount) {
    scrollAmount_ = std::clamp(amount, 0.0, static_cast<double>(getMaxScroll()));
}

int SingleplayerScreen::getRowTop(int entryIndex) const {
    return kListTop + 4 - static_cast<int>(scrollAmount_) + entryIndex * kItemHeight;
}

int SingleplayerScreen::getEntryIndexAtPosition(double mouseX, double mouseY) const {
    const int listBottom = uiHeight_ - kListBottomOffset;
    if (mouseY < kListTop || mouseY > listBottom) return -1;
    const int relativeY = static_cast<int>(mouseY - (kListTop + 4) + scrollAmount_);
    const int index = floorDiv(relativeY, kItemHeight);
    if (index < 0 || index >= static_cast<int>(entries_.size())) return -1;

    const int rowTop = getRowTop(index);
    if (mouseY < rowTop || mouseY >= rowTop + kItemHeight) return -1;
    if (mouseX < getRowLeft() - 2 || mouseX > getRowLeft() + kRowWidth + 2) return -1;
    if (mouseX >= getScrollbarPosition()) return -1;
    return index;
}

void SingleplayerScreen::ensureEntryVisible(int entryIndex) {
    const int listTop = kListTop;
    const int listBottom = uiHeight_ - kListBottomOffset;
    const int rowTop = getRowTop(entryIndex);
    if (rowTop < listTop) {
        setScrollAmount(scrollAmount_ + (rowTop - listTop));
    }
    const int rowBottom = rowTop + kItemHeight;
    if (rowBottom > listBottom) {
        setScrollAmount(scrollAmount_ - (rowBottom - listBottom));
    }
}

std::string SingleplayerScreen::formatVersion(const LevelSummary& level) const {
    return formatVersionName(level.version);
}

void SingleplayerScreen::renderWorldList(const DrawContext& context, double mouseX, double mouseY) const {
    const int listBottom = uiHeight_ - kListBottomOffset;
    const int listHeight = listBottom - kListTop;

    // EntryListWidget.render(): options_background tiled over the list area,
    // darkened to 32/255 like Java's color(32,32,32,255).
    if (context.image) {
        for (int y = kListTop; y < listBottom; y += 32) {
            for (int x = 0; x < uiWidth_; x += 32) {
                context.image(kBackgroundTexture, x, y,
                              std::min(32, uiWidth_ - x), std::min(32, listBottom - y),
                              0, 0, 16, 16, 16, 16, 0xff202020u);
            }
        }
    }

    // renderHoleBackground(): 4px black fade at the top and bottom edges.
    if (context.fill) {
        for (int i = 0; i < 4; ++i) {
            const unsigned int topAlpha = static_cast<unsigned int>((3 - i) * 85) << 24;
            context.fill(0, kListTop + i, uiWidth_, 1, topAlpha);
            const unsigned int bottomAlpha = static_cast<unsigned int>(i * 85) << 24;
            context.fill(0, listBottom - 4 + i, uiWidth_, 1, bottomAlpha);
        }
    }

    // Clip the entries to the list rect so rows cut off at the bottom edge do
    // not draw over the buttons (Java's list widgets are scissor-clipped).
    if (context.clip) context.clip(0, kListTop, uiWidth_, listHeight);

    // EntryListWidget.renderList(): selection highlight, then each entry.
    const int rowLeft = getRowLeft();
    for (int i = 0; i < static_cast<int>(entries_.size()); ++i) {
        const int rowTop = getRowTop(i);
        if (rowTop + kItemHeight < kListTop || rowTop > listBottom) continue;

        const bool selected = (i == selectedEntry_);
        if (selected && context.fill) {
            // Java draws a light-gray outer quad with a black inner quad.
            context.fill(rowLeft, rowTop - 2, kRowWidth, kItemHeight,
                         0xff808080u);
            context.fill(rowLeft + 1, rowTop - 1, kRowWidth - 2, kItemHeight - 2,
                         0xff000000u);
        }

        const bool hovered = getEntryIndexAtPosition(mouseX, mouseY) == i;
        renderWorldEntry(context, i, rowLeft, rowTop, mouseX, mouseY, hovered);
    }

    // EntryListWidget scrollbar: only when the list overflows.
    const int maxScroll = getMaxScroll();
    if (maxScroll > 0 && context.fill) {
        const int scrollbarX = getScrollbarPosition();
        const int thumbHeight = std::clamp(
            listHeight * listHeight / (static_cast<int>(entries_.size()) * kItemHeight),
            32, listHeight - 8);
        const int thumbY = kListTop + static_cast<int>(scrollAmount_) *
            (listHeight - thumbHeight) / maxScroll;
        context.fill(scrollbarX, kListTop, 6, listHeight, 0xff000000u);
        context.fill(scrollbarX, thumbY, 6, thumbHeight, 0xff808080u);
        context.fill(scrollbarX, thumbY, 5, thumbHeight - 1, 0xffc0c0c0u);
    }

    if (context.resetClip) context.resetClip();
}

void SingleplayerScreen::renderWorldEntry(const DrawContext& context, int entryIndex,
                                          int rowX, int rowY,
                                          double mouseX, double mouseY,
                                          bool hovered) const {
    const LevelSummary& level = levels_[entries_[entryIndex]];
    const int textX = rowX + 32 + 3;

    // Java Entry.render(): three lines — display name, "id (date)", and
    // game mode / hardcore / cheats / version.
    if (context.text) {
        std::string displayName = level.name;
        if (displayName.empty()) {
            displayName = translated("selectWorld.world") + " " + std::to_string(entryIndex + 1);
        }
        context.text(displayName, textX, rowY + 1, 0xffffffffu, false, 1);

        const std::string nameAndDate =
            level.levelId + " (" + formatTimestamp(level.lastPlayed) + ")";
        context.text(nameAndDate, textX, rowY + 12, 0xff808080u, false, 1);

        // Line 3: gameMode.<name>, replaced by dark-red gameMode.hardcore for
        // hardcore worlds; ", selectWorld.cheats" and ", selectWorld.version X"
        // appended in gray.
        int lineX = textX;
        if (level.hardcore) {
            const std::string hardcoreText = translated("gameMode.hardcore");
            context.text(hardcoreText, lineX, rowY + 21, 0xffaa0000u, false, 1);
            lineX += context.textWidth ? context.textWidth(hardcoreText, 1)
                                       : static_cast<int>(hardcoreText.size()) * 8;
        } else {
            const std::string modeText = formatGameMode(level.gameMode);
            context.text(modeText, lineX, rowY + 21, 0xff808080u, false, 1);
            lineX += context.textWidth ? context.textWidth(modeText, 1)
                                       : static_cast<int>(modeText.size()) * 8;
        }
        std::string suffix;
        if (level.cheatsEnabled) {
            suffix += ", " + translated("selectWorld.cheats");
        }
        suffix += ", " + translated("selectWorld.version") + " " + formatVersion(level);
        context.text(suffix, lineX, rowY + 21, 0xff808080u, false, 1);
    }

    // World icon: Java loads <world>/icon.png (a 64x64 screenshot written by
    // GameRenderer.updateWorldIcon), falling back to
    // textures/misc/unknown_server.png. The icon texture is sampled in full,
    // so any PNG size works.
    if (context.image) {
        if (level.hasIconFile) {
            context.image((level.directory / "icon.png").string(),
                          rowX, rowY, 32, 32,
                          0, 0, 64, 64, 64, 64, 0xffffffffu);
        } else {
            context.image(kUnknownServerTexture, rowX, rowY, 32, 32,
                          0, 0, 128, 128, 128, 128, 0xffffffffu);
        }
    }

    // Java: on hover (or touch) the icon gets a translucent overlay plus a
    // world_selection sprite; v=32 when the mouse is over the icon area.
    if (hovered) {
        if (context.fill) {
            context.fill(rowX, rowY, 32, 32, 0xa0808080u);
        }
        if (context.image) {
            const int v = (mouseX - rowX) < 32 ? 32 : 0;
            context.image(kWorldSelectionTexture, rowX, rowY, 32, 32,
                          0, v, 32, 32, 256, 256, 0xffffffffu);
        }
    }
}

const std::vector<LevelSummary>& SingleplayerScreen::getLevels() const {
    return levels_;
}

}
