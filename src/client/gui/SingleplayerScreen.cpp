#include "client/gui/SingleplayerScreen.h"
#include "client/gui/CreateWorldScreen.h"
#include "client/gui/LevelLoadingScreen.h"
#include "client/MinecraftClient.h"
#include "nbt/NbtIo.h"
#include "util/FileNameUtil.h"
#include "util/text/TextPackage.h"
#include "world/GameMode.h"
#include "world/level/LevelGeneratorType.h"
#include "world/level/LevelInfo.h"

#include <iostream>
#include <memory>

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <ctime>
#include <fstream>
#include <iostream>
#include <random>
#include <sstream>
#include <system_error>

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

std::string formatGameMode(const std::string& gameMode) {
    if (gameMode == "survival") return translated("gameMode.survival");
    if (gameMode == "creative") return translated("gameMode.creative");
    if (gameMode == "adventure") return translated("gameMode.adventure");
    if (gameMode == "spectator") return translated("gameMode.spectator");
    return gameMode;
}

std::string formatTimestamp(long long timestamp) {
    if (timestamp <= 0) return translated("selectWorld.lastPlayed");
    
    const std::time_t time = static_cast<std::time_t>(timestamp / 1000);
    const std::tm* tm = std::localtime(&time);
    if (!tm) return translated("selectWorld.lastPlayed");
    
    char buffer[64];
    std::strftime(buffer, sizeof(buffer), "%Y-%m-%d %H:%M", tm);
    return std::string(buffer);
}

}

SingleplayerScreen::SingleplayerScreen(BackHandler backHandler, SelectHandler selectHandler,
                                       OpenScreenHandler openScreenHandler, MinecraftClient* client)
    : Screen("menu.singleplayer")
    , backHandler_(std::move(backHandler))
    , selectHandler_(std::move(selectHandler))
    , openScreenHandler_(std::move(openScreenHandler))
    , client_(client) {
    if (client_ != nullptr) {
        savesDirectory_ = client_->getLevelStorage().getSavesDirectory();
    } else {
        savesDirectory_ = "minecraft/saves";
    }
}

void SingleplayerScreen::setSelf(std::shared_ptr<Screen> self) {
    self_ = self;
}

void SingleplayerScreen::init(int width, int height) {
    Screen::init(width, height);
    loadLevels();
}

void SingleplayerScreen::tick() {
    if (needsReload_) {
        loadLevels();
        needsReload_ = false;
    }
}

void SingleplayerScreen::render(const DrawContext& context, double mouseX, double mouseY) {
    if (context.fill) {
        context.fill(0, 0, width_, height_, 0xffc6c6c6u);
        context.fill(0, 0, width_, height_, 0x60050505u);
    }

    const int listY = 32;
    const int listHeight = height_ - 220;
    const int itemHeight = 68;
    const int visibleItems = listHeight / itemHeight;
    
    const int maxScroll = std::max(0, static_cast<int>(levels_.size()) - visibleItems);
    scrollOffset_ = std::clamp(scrollOffset_, 0, maxScroll);

    if (context.fill) {
        context.fill(width_ / 2 - 200, listY, 400, listHeight, 0xff000000u);
    }

    for (int i = 0; i < visibleItems && (scrollOffset_ + i) < static_cast<int>(levels_.size()); ++i) {
        const int index = scrollOffset_ + i;
        const int itemY = listY + i * itemHeight;
        const bool selected = (index == selectedIndex_);
        
        if (context.fill) {
            const unsigned int bgColor = selected ? 0xff808080u : 0xff404040u;
            context.fill(width_ / 2 - 198, itemY + 1, 396, itemHeight - 2, bgColor);
        }
        
        if (context.text) {
            const LevelSummary& level = levels_[index];
            const int textY = itemY + itemHeight / 2 - 4;
            context.text(level.name, width_ / 2, textY, 0xffffffffu, true, 2);
        }
    }

    Screen::render(context, mouseX, mouseY);
}

void SingleplayerScreen::removed() {
    // Don't call backHandler_ here - it's called by the parent screen management
}

bool SingleplayerScreen::mouseClicked(double mouseX, double mouseY, int button) {
    if (button != 0) return false;
    
    const int listY = 32;
    const int listHeight = height_ - 220;
    const int itemHeight = 68;
    const int visibleItems = listHeight / itemHeight;
    
    // Check if click is within the list area
    if (mouseX >= width_ / 2 - 200 && mouseX <= width_ / 2 + 200 &&
        mouseY >= listY && mouseY <= listY + listHeight) {
        const int clickedIndex = static_cast<int>((mouseY - listY) / itemHeight) + scrollOffset_;
        if (clickedIndex >= 0 && clickedIndex < static_cast<int>(levels_.size())) {
            selectedIndex_ = clickedIndex;
            return true;
        }
    }
    
    return Screen::mouseClicked(mouseX, mouseY, button);
}

void SingleplayerScreen::initWidgets() {
    const int center = width_ / 2;
    const int verticalCenter = height_ / 2;
    const int buttonWidth = scaleForegroundSize(400);
    const int buttonHeight = scaleForegroundSize(40);
    const int smallButtonWidth = scaleForegroundSize(196);
    const int buttonY = height_ - 140;
    const int buttonSpacing = 56;

    auto editButton = std::make_shared<ButtonWidget>(
        scaleForegroundPosition(scaleAroundCenter(center - 100, center), center),
        buttonY, smallButtonWidth, buttonHeight,
        translated("selectWorld.edit"),
        [this] { editWorld(); });
    editButton->setTextScale(2);
    addButton(editButton);

    auto deleteButton = std::make_shared<ButtonWidget>(
        scaleForegroundPosition(scaleAroundCenter(center + 2, center), center),
        buttonY, smallButtonWidth, buttonHeight,
        translated("selectWorld.delete"),
        [this] { deleteWorld(); });
    deleteButton->setTextScale(2);
    addButton(deleteButton);

    auto recreateButton = std::make_shared<ButtonWidget>(
        scaleForegroundPosition(scaleAroundCenter(center - 100, center), center),
        buttonY - buttonSpacing, smallButtonWidth, buttonHeight,
        translated("selectWorld.recreate"),
        [this] { recreateWorld(); });
    recreateButton->setTextScale(2);
    addButton(recreateButton);

    auto selectButton = std::make_shared<ButtonWidget>(
        scaleForegroundPosition(scaleAroundCenter(center + 2, center), center),
        buttonY - buttonSpacing, smallButtonWidth, buttonHeight,
        translated("selectWorld.select"),
        [this] { playSelectedWorld(); });
    selectButton->setTextScale(2);
    addButton(selectButton);

    auto newButton = std::make_shared<ButtonWidget>(
        scaleForegroundPosition(center - 200, center),
        buttonY - buttonSpacing * 2, buttonWidth, buttonHeight,
        translated("selectWorld.new"),
        [this] { createNewWorld(); });
    newButton->setTextScale(2);
    addButton(newButton);

    auto cancelButton = std::make_shared<ButtonWidget>(
        scaleForegroundPosition(center - 200, center),
        buttonY + buttonSpacing, buttonWidth, buttonHeight,
        translated("gui.cancel"),
        [this] {
            if (backHandler_) backHandler_();
        });
    cancelButton->setTextScale(2);
    addButton(cancelButton);
}

void SingleplayerScreen::loadLevels() {
    levels_.clear();
    scanSavesDirectory();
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
                levels_.push_back(summary);
            } catch (...) {
                // Skip corrupted saves
            }
        }
    }

    std::sort(levels_.begin(), levels_.end(), [](const LevelSummary& a, const LevelSummary& b) {
        return a.lastPlayed > b.lastPlayed;
    });
}

LevelSummary SingleplayerScreen::parseLevelDat(const std::filesystem::path& levelDatPath) {
    LevelSummary summary;
    summary.name = "Unknown World";
    summary.gameMode = "survival";
    summary.hardcore = false;
    summary.cheatsEnabled = false;
    summary.lastPlayed = 0;
    summary.version = 0;

    try {
        nbt::CompoundTag root = nbt::NbtIo::readCompressed(levelDatPath);
        const nbt::CompoundTag* data = root.getCompound("Data");
        if (data == nullptr) return summary;

        summary.name = data->getString("LevelName");
        if (summary.name.empty()) summary.name = "New World";
        summary.gameMode = world::getName(world::byId(data->getInt("GameType")));
        summary.hardcore = data->getBoolean("hardcore");
        summary.cheatsEnabled = data->getBoolean("allowCommands");
        summary.lastPlayed = data->getLong("LastPlayed");
        summary.version = data->getInt("version");
    } catch (const std::exception& ex) {
        std::cerr << "Failed to parse " << levelDatPath << ": " << ex.what() << std::endl;
    }

    return summary;
}

void SingleplayerScreen::selectLevel(int index) {
    if (index >= 0 && index < static_cast<int>(levels_.size())) {
        selectedIndex_ = index;
    }
}

void SingleplayerScreen::createNewWorld() {
    if (!openScreenHandler_) return;

    // Capture everything we need by value to avoid dangling pointers
    auto openScreenHandler = openScreenHandler_;
    auto clientPtr = client_;
    auto savesDir = savesDirectory_;

    std::cout << "SingleplayerScreen::createNewWorld - clientPtr=" << clientPtr << ", savesDir=" << savesDir << std::endl;

    auto createWorldScreen = std::make_shared<CreateWorldScreen>(
        [this, openScreenHandler] {
            needsReload_ = true;
            if (auto self = self_.lock()) {
                openScreenHandler(self);
            }
        },
        [openScreenHandler, clientPtr, savesDir](const std::string& worldName, const std::string& seedText, const std::string& gameMode, bool cheatsEnabled) {
            std::cout << "SingleplayerScreen: Create handler called with worldName=" << worldName << std::endl;
            std::cout << "SingleplayerScreen: clientPtr=" << clientPtr << ", savesDir=" << savesDir << std::endl;

            if (clientPtr == nullptr) {
                std::cout << "SingleplayerScreen: ERROR - client is null, cannot create world!" << std::endl;
                return;
            }

            std::int64_t seed = static_cast<std::int64_t>(std::random_device{}());
            if (!seedText.empty()) {
                try {
                    seed = std::stoll(seedText);
                    if (seed == 0) seed = static_cast<std::int64_t>(std::hash<std::string>{}(seedText));
                } catch (...) {
                    seed = static_cast<std::int64_t>(std::hash<std::string>{}(seedText));
                }
            }

            const std::string folderName =
                util::FileNameUtil::getNextUniqueName(savesDir, worldName.empty() ? "New World" : worldName, "");

            world::level::LevelInfo levelInfo(seed, world::byName(gameMode), true, false,
                                              &world::level::LevelGeneratorType::DEFAULT);
            if (cheatsEnabled) {
                levelInfo.enableCommands();
            }

            std::cout << "SingleplayerScreen: Creating LevelLoadingScreen" << std::endl;
            // Show loading screen while generating world
            auto levelInfoPtr = std::make_shared<world::level::LevelInfo>(levelInfo);

            auto loadingScreen = std::make_shared<LevelLoadingScreen>(
                [openScreenHandler, clientPtr, folderName, worldName, levelInfoPtr]() {
                    // This callback runs after loading screen completes
                    std::cout << "SingleplayerScreen: Loading screen completion callback called, clientPtr=" << clientPtr << std::endl;
                    if (clientPtr != nullptr) {
                        clientPtr->startIntegratedServer(folderName, worldName.empty() ? "New World" : worldName, levelInfoPtr.get());
                    } else {
                        std::cout << "SingleplayerScreen: ERROR - client is null in completion callback!" << std::endl;
                    }
                    // Reload the world list
                    if (openScreenHandler) {
                        // For now, just return to singleplayer screen (in real implementation, would reload)
                    }
                },
                LevelLoadingScreen::Reason::NEW_WORLD
            );

            std::cout << "SingleplayerScreen: Attempting to open LevelLoadingScreen" << std::endl;
            if (openScreenHandler) {
                std::cout << "SingleplayerScreen: Calling openScreenHandler with LevelLoadingScreen" << std::endl;
                openScreenHandler(loadingScreen);
            } else {
                std::cout << "SingleplayerScreen: ERROR - openScreenHandler is null!" << std::endl;
            }
        }
    );
    createWorldScreen->setSelf(createWorldScreen);
    openScreenHandler_(createWorldScreen);
}

void SingleplayerScreen::editWorld() {
    // TODO: Implement world editing screen
}

void SingleplayerScreen::deleteWorld() {
    // TODO: Implement world deletion with confirmation
}

void SingleplayerScreen::recreateWorld() {
    // TODO: Implement world recreation
}

void SingleplayerScreen::playSelectedWorld() {
    if (selectedIndex_ >= 0 && selectedIndex_ < static_cast<int>(levels_.size())) {
        if (selectHandler_) {
            selectHandler_(levels_[selectedIndex_]);
        }
    }
}

const std::vector<LevelSummary>& SingleplayerScreen::getLevels() const {
    return levels_;
}

}
