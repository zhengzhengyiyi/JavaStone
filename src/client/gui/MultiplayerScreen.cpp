#include "client/gui/MultiplayerScreen.h"
#include "util/Logger.h"
#include "client/gui/screen/DirectConnectScreen.h"
#include "client/gui/screen/EditServerScreen.h"
#include "client/gui/screen/ConnectScreen.h"
#include "client/gui/screen/DisconnectedScreen.h"
#include "util/text/TextPackage.h"

#include <algorithm>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <sstream>
#include <system_error>
#include <thread>

namespace Client::Gui {
namespace {

std::string translated(const std::string& key) {
    return Texts::TranslatableText(key).getString();
}

constexpr const char* kDirtTexture = "minecraft/textures/block/dirt.png";
constexpr const char* kUnknownServerTexture = "minecraft/textures/misc/unknown_server.png";

int floorDiv(int value, int divisor) {
    int quotient = value / divisor;
    if (value % divisor < 0) --quotient;
    return quotient;
}

}

MultiplayerScreen::MultiplayerScreen(BackHandler backHandler, SelectHandler selectHandler, ScreenOpenHandler screenOpenHandler)
    : Screen("menu.multiplayer"), backHandler_(backHandler), selectHandler_(std::move(selectHandler)), screenOpenHandler_(std::move(screenOpenHandler)) {
    serversFile_ = "minecraft/servers.dat";
    ::util::Logger::debug("Net", "MultiplayerScreen constructed, backHandler_: " + std::string(backHandler_ != nullptr ? "true" : "false") + ", screenOpenHandler_: " + std::string(screenOpenHandler_ != nullptr ? "true" : "false"));
}

void MultiplayerScreen::setSelf(std::shared_ptr<Screen> self) {
    self_ = self;
}

void MultiplayerScreen::init(int width, int height) {
    // Java GUI space is 854x480; scale it to the window exactly like
    // SingleplayerScreen so both menus share the same UI scale.
    uiScale_ = std::max(0.5f, std::min(static_cast<float>(width) / kGuiWidth,
                                     static_cast<float>(height) / kGuiHeight));
    uiWidth_ = static_cast<int>(std::lround(width / uiScale_));
    uiHeight_ = static_cast<int>(std::lround(height / uiScale_));
    loadServers();
    needsReload_ = false;
    // Java pings every server when the list opens.
    startServerPings();
    Screen::init(width, height);
    serverSelected(selectedIndex_ >= 0);
    setScrollAmount(scrollAmount_);
}

DrawContext MultiplayerScreen::virtualContext(const DrawContext& context) const {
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

void MultiplayerScreen::tick() {
    if (needsReload_) {
        loadServers();
        needsReload_ = false;
        startServerPings();
    }
    applyPingResults();
}

void MultiplayerScreen::render(const DrawContext& context, double mouseX, double mouseY) {
    // Java MultiplayerScreen.render(): renderBackground() (tiled dirt), then
    // the server list, then the title.
    const DrawContext virtualDraw = virtualContext(context);
    const double virtualMouseX = mouseX / uiScale_;
    const double virtualMouseY = mouseY / uiScale_;

    if (virtualDraw.image) {
        for (int y = 0; y < uiHeight_; y += 32) {
            for (int x = 0; x < uiWidth_; x += 32) {
                virtualDraw.image(kDirtTexture, x, y,
                                  std::min(32, uiWidth_ - x), std::min(32, uiHeight_ - y),
                                  0, 0, 16, 16, 16, 16, 0xffffffffu);
            }
        }
    } else if (virtualDraw.fill) {
        virtualDraw.fill(0, 0, uiWidth_, uiHeight_, 0xff202020u);
    }

    renderServerList(virtualDraw, virtualMouseX, virtualMouseY);

    // Java draws the title after the list, before the buttons.
    if (virtualDraw.text) {
        virtualDraw.text(getTitle(), uiWidth_ / 2, 20, 0xffffffffu, true, 1);
    }

    Screen::render(context, mouseX, mouseY);
}

void MultiplayerScreen::renderServerList(const DrawContext& context, double mouseX, double mouseY) const {
    const int listBottom = uiHeight_ - kListBottomOffset;
    const int listHeight = listBottom - kListTop;

    // Clip entries to the list rect so rows do not draw over the buttons.
    if (context.clip) context.clip(0, kListTop, uiWidth_, listHeight);

    const int rowLeft = getRowLeft();
    for (int i = 0; i < static_cast<int>(servers_.size()); ++i) {
        const int rowTop = getRowTop(i);
        if (rowTop + kItemHeight < kListTop || rowTop > listBottom) continue;

        const bool selected = (i == selectedIndex_);
        if (selected && context.fill) {
            // Same selection chrome as SingleplayerScreen's world list.
            context.fill(rowLeft, rowTop - 2, kRowWidth, kItemHeight,
                         0xff808080u);
            context.fill(rowLeft + 1, rowTop - 1, kRowWidth - 2, kItemHeight - 2,
                         0xff000000u);
        }

        const bool hovered = getEntryIndexAtPosition(mouseX, mouseY) == i;
        renderServerEntry(context, i, rowLeft, rowTop, mouseX, mouseY, hovered);
    }

    // EntryListWidget scrollbar: only when the list overflows.
    const int maxScroll = getMaxScroll();
    if (maxScroll > 0 && context.fill) {
        const int scrollbarX = getScrollbarPosition();
        const int thumbHeight = std::clamp(
            listHeight * listHeight / (static_cast<int>(servers_.size()) * kItemHeight),
            32, listHeight - 8);
        const int thumbY = kListTop + static_cast<int>(scrollAmount_) *
            (listHeight - thumbHeight) / maxScroll;
        context.fill(scrollbarX, kListTop, 6, listHeight, 0xff000000u);
        context.fill(scrollbarX, thumbY, 6, thumbHeight, 0xff808080u);
        context.fill(scrollbarX, thumbY, 5, thumbHeight - 1, 0xffc0c0c0u);
    }

    if (context.resetClip) context.resetClip();
}

void MultiplayerScreen::renderServerEntry(const DrawContext& context, int index,
                                          int rowX, int rowY,
                                          double mouseX, double mouseY,
                                          bool hovered) const {
    const ServerInfo& server = servers_[index];
    const int textX = rowX + 32 + 3;

    // Java ServerEntry.render(): server icon, name, MOTD, and a status line
    // with player count / ping / version.
    if (context.image) {
        // Java ServerListEntry: the server's favicon from the status ping,
        // falling back to the unknown-server placeholder.
        std::error_code iconEc;
        if (!server.iconPath.empty() &&
            std::filesystem::exists(server.iconPath, iconEc)) {
            context.image(server.iconPath, rowX, rowY, 32, 32,
                          0, 0, 64, 64, 64, 64, 0xffffffffu);
        } else {
            context.image(kUnknownServerTexture, rowX, rowY, 32, 32,
                          0, 0, 64, 64, 64, 64, 0xffffffffu);
        }
    }
    if (context.text) {
        std::string displayName = server.name;
        if (displayName.empty()) displayName = server.ip;
        context.text(displayName, textX, rowY + 1, 0xffffffffu, false, 1);

        context.text(server.motd, textX, rowY + 11, 0xff808080u, false, 1);

        std::string status;
        if (server.online) {
            status = std::to_string(server.playerCount) + "/" +
                     std::to_string(server.maxPlayers) + " players";
        }
        if (server.ping >= 0) {
            if (!status.empty()) status += ", ";
            status += std::to_string(server.ping) + "ms";
        }
        if (!server.versionString.empty()) {
            if (!status.empty()) status += ", ";
            status += server.versionString;
        }
        context.text(status, textX, rowY + 21, 0xff808080u, false, 1);
    }

    if (hovered && context.fill) {
        context.fill(rowX, rowY, 32, 32, 0xa0808080u);
    }
}

void MultiplayerScreen::removed() {
    saveServers();
    // Don't call backHandler_ here - it's called by the parent screen management
}

int MultiplayerScreen::getRowLeft() const {
    return uiWidth_ / 2 - kRowWidth / 2;
}

int MultiplayerScreen::getRowWidth() const {
    return kRowWidth;
}

int MultiplayerScreen::getScrollbarPosition() const {
    // EntryListWidget: width/2 + 124, MultiplayerServerListWidget adds 30.
    return uiWidth_ / 2 + kScrollbarOffset;
}

int MultiplayerScreen::getMaxScroll() const {
    const int listHeight = uiHeight_ - kListBottomOffset - kListTop;
    return std::max(0, static_cast<int>(servers_.size()) * kItemHeight - (listHeight - 4));
}

void MultiplayerScreen::setScrollAmount(double amount) {
    scrollAmount_ = std::clamp(amount, 0.0, static_cast<double>(getMaxScroll()));
}

int MultiplayerScreen::getRowTop(int index) const {
    return kListTop + 4 - static_cast<int>(scrollAmount_) + index * kItemHeight;
}

int MultiplayerScreen::getEntryIndexAtPosition(double mouseX, double mouseY) const {
    const int listBottom = uiHeight_ - kListBottomOffset;
    if (mouseY < kListTop || mouseY > listBottom) return -1;
    const int relativeY = static_cast<int>(mouseY - (kListTop + 4) + scrollAmount_);
    const int index = floorDiv(relativeY, kItemHeight);
    if (index < 0 || index >= static_cast<int>(servers_.size())) return -1;

    const int rowTop = getRowTop(index);
    if (mouseY < rowTop || mouseY >= rowTop + kItemHeight) return -1;
    if (mouseX < getRowLeft() - 2 || mouseX > getRowLeft() + kRowWidth + 2) return -1;
    if (mouseX >= getScrollbarPosition()) return -1;
    return index;
}

void MultiplayerScreen::ensureEntryVisible(int index) {
    const int listTop = kListTop;
    const int listBottom = uiHeight_ - kListBottomOffset;
    const int rowTop = getRowTop(index);
    if (rowTop < listTop) {
        setScrollAmount(scrollAmount_ + (rowTop - listTop));
    }
    const int rowBottom = rowTop + kItemHeight;
    if (rowBottom > listBottom) {
        setScrollAmount(scrollAmount_ - (rowBottom - listBottom));
    }
}

void MultiplayerScreen::serverSelected(bool active) {
    // MultiplayerScreen.setSelected: join/edit/delete need a selection.
    if (selectButton_) selectButton_->setActive(active);
    if (editButton_) editButton_->setActive(active);
    if (deleteButton_) deleteButton_->setActive(active);
}

bool MultiplayerScreen::mouseClicked(double mouseX, double mouseY, int button) {
    if (button != 0) return Screen::mouseClicked(mouseX, mouseY, button);

    const double virtualMouseX = mouseX / uiScale_;
    const double virtualMouseY = mouseY / uiScale_;
    const int entryIndex = getEntryIndexAtPosition(virtualMouseX, virtualMouseY);
    if (entryIndex >= 0) {
        selectedIndex_ = entryIndex;
        serverSelected(true);
        return true;
    }

    return Screen::mouseClicked(mouseX, mouseY, button);
}

bool MultiplayerScreen::mouseScrolled(double amount) {
    if (getMaxScroll() <= 0) return false;
    // EntryListWidget.mouseScrolled(): scrollAmount -= amount * itemHeight / 2.
    setScrollAmount(getScrollAmount() - amount * kItemHeight / 2.0);
    return true;
}

bool MultiplayerScreen::keyPressed(int key) {
    // Java: up/down moves the selection, Enter joins, ESC goes back.
    if ((key == 265 || key == 264) && !servers_.empty()) {
        const int direction = key == 265 ? -1 : 1;
        int index = selectedIndex_ < 0
            ? (direction > 0 ? 0 : static_cast<int>(servers_.size()) - 1)
            : selectedIndex_ + direction;
        index = std::clamp(index, 0, static_cast<int>(servers_.size()) - 1);
        selectedIndex_ = index;
        serverSelected(true);
        ensureEntryVisible(index);
        return true;
    }
    if ((key == 257 || key == 335) && selectedIndex_ >= 0) {
        joinSelectedServer();
        return true;
    }
    if (key == 256) {
        if (backHandler_) backHandler_();
        return true;
    }
    return Screen::keyPressed(key);
}

void MultiplayerScreen::initWidgets() {
    // Widgets use real pixels: virtual (854x480-space) coords scaled by uiScale_.
    const auto S = [this](double v) { return static_cast<int>(std::lround(v * uiScale_)); };
    const int textScale = uiTextScale();
    const int w = uiWidth_;
    const int h = uiHeight_;

    // Java MultiplayerScreen.init() button layout. Buttons are 16px tall to
    // match SingleplayerScreen's rows.
    selectButton_ = std::make_shared<ButtonWidget>(
        S(w / 2.0 - 154), S(h - 52), S(100), S(16),
        translated("selectServer.select"),
        [this] { joinSelectedServer(); });
    selectButton_->setTextScale(textScale);
    selectButton_->setActive(false);
    addButton(selectButton_);

    auto directButton = std::make_shared<ButtonWidget>(
        S(w / 2.0 - 50), S(h - 52), S(100), S(16),
        translated("selectServer.direct"),
        [this] { directConnect(); });
    directButton->setTextScale(textScale);
    addButton(directButton);

    auto addButtonWidget = std::make_shared<ButtonWidget>(
        S(w / 2.0 + 54), S(h - 52), S(100), S(16),
        translated("selectServer.add"),
        [this] { addServer(); });
    addButtonWidget->setTextScale(textScale);
    addButton(addButtonWidget);

    editButton_ = std::make_shared<ButtonWidget>(
        S(w / 2.0 - 154), S(h - 28), S(70), S(16),
        translated("selectServer.edit"),
        [this] { editServer(); });
    editButton_->setTextScale(textScale);
    editButton_->setActive(false);
    addButton(editButton_);

    deleteButton_ = std::make_shared<ButtonWidget>(
        S(w / 2.0 - 74), S(h - 28), S(70), S(16),
        translated("selectServer.delete"),
        [this] { deleteServer(); });
    deleteButton_->setTextScale(textScale);
    deleteButton_->setActive(false);
    addButton(deleteButton_);

    auto refreshButton = std::make_shared<ButtonWidget>(
        S(w / 2.0 + 4), S(h - 28), S(70), S(16),
        translated("selectServer.refresh"),
        [this] { refreshServers(); });
    refreshButton->setTextScale(textScale);
    addButton(refreshButton);

    auto cancelButton = std::make_shared<ButtonWidget>(
        S(w / 2.0 + 80), S(h - 28), S(75), S(16),
        translated("gui.cancel"),
        [this] {
            if (backHandler_) backHandler_();
        });
    cancelButton->setTextScale(textScale);
    addButton(cancelButton);

    // Java: focus the server list so up/down selects entries immediately.
    // (Our list is not a focusable widget; keyboard nav is handled in
    // keyPressed regardless of focus.)
}

void MultiplayerScreen::loadServers() {
    servers_.clear();
    scanServersFile();
}

void MultiplayerScreen::scanServersFile() {
    std::error_code ec;
    
    if (!std::filesystem::exists(serversFile_, ec)) {
        if (ec) return;
        // Create default servers file if it doesn't exist
        saveServers();
        return;
    }

    std::ifstream file(serversFile_);
    if (!file.is_open()) {
        return;
    }

    std::string line;
    while (std::getline(file, line)) {
        if (line.empty() || line[0] == '#') continue;
        
        std::istringstream iss(line);
        std::string name, ip;
        int port = 25565;
        
        if (std::getline(iss, name, ',') && std::getline(iss, ip, ',')) {
            iss >> port;
            
            ServerInfo info;
            info.name = name;
            info.ip = ip;
            info.port = port;
            info.motd = "A Minecraft Server";
            info.playerCount = 0;
            info.maxPlayers = 20;
            info.version = 0;
            info.versionString = "Unknown";
            info.ping = -1;
            info.online = false;
            
            servers_.push_back(info);
        }
    }
}

void MultiplayerScreen::saveServers() {
    std::error_code ec;
    const std::filesystem::path parentDir = serversFile_.parent_path();
    if (!std::filesystem::exists(parentDir, ec)) {
        std::filesystem::create_directories(parentDir, ec);
    }
    
    std::ofstream file(serversFile_);
    if (!file.is_open()) {
        return;
    }

    file << "# Minecraft server list\n";
    file << "# Format: name,ip,port\n";
    
    for (const auto& server : servers_) {
        file << server.name << "," << server.ip << "," << server.port << "\n";
    }
}

void MultiplayerScreen::selectServer(int index) {
    if (index >= 0 && index < static_cast<int>(servers_.size())) {
        selectedIndex_ = index;
    }
}

void MultiplayerScreen::addServer() {
    openEditServerScreen(-1);
}

void MultiplayerScreen::editServer() {
    if (selectedIndex_ >= 0 && selectedIndex_ < static_cast<int>(servers_.size())) {
        openEditServerScreen(selectedIndex_);
    }
}

void MultiplayerScreen::openEditServerScreen(int editIndex) {
    // Java: minecraft.setScreen(new EditServerScreen(this, serverInfo, ...)).
    // openScreen() replaces currentScreen_, which would destroy this screen —
    // so the callback keeps it alive via a shared_ptr and reopens it when the
    // dialog closes (same lifetime trick Java gets from the lambda capture).
    const auto self = std::static_pointer_cast<MultiplayerScreen>(self_.lock());
    const auto screenOpenHandler = screenOpenHandler_;

    ServerInfo initial;
    initial.port = 25565;
    initial.motd = "A Minecraft Server";
    initial.playerCount = 0;
    initial.maxPlayers = 20;
    initial.version = 0;
    initial.versionString = "Unknown";
    initial.ping = -1;
    initial.online = false;
    if (editIndex >= 0 && self) initial = self->servers_[editIndex];

    auto screen = std::make_shared<EditServerScreen>(
        [self, screenOpenHandler, editIndex](bool success, const ServerInfo& info) {
            if (self) {
                if (success) {
                    if (editIndex >= 0) {
                        if (editIndex < static_cast<int>(self->servers_.size())) {
                            self->servers_[editIndex] = info;
                        }
                    } else {
                        self->servers_.push_back(info);
                        self->selectedIndex_ =
                            static_cast<int>(self->servers_.size()) - 1;
                        self->serverSelected(true);
                        self->ensureEntryVisible(self->selectedIndex_);
                    }
                    self->saveServers();
                }
                // Return to the server list whether Done or Cancel was pressed.
                if (screenOpenHandler) screenOpenHandler(self);
            }
        },
        initial, editIndex >= 0);

    if (screenOpenHandler_) {
        screenOpenHandler_(screen);
    }
}

void MultiplayerScreen::deleteServer() {
    if (selectedIndex_ >= 0 && selectedIndex_ < static_cast<int>(servers_.size())) {
        servers_.erase(servers_.begin() + selectedIndex_);
        selectedIndex_ = -1;
        serverSelected(false);
        setScrollAmount(scrollAmount_);
        saveServers();
    }
}

void MultiplayerScreen::refreshServers() {
    startServerPings();
}

void MultiplayerScreen::startServerPings() {
    if (servers_.empty()) return;
    // Fresh result queue per round; threads from an older round write into
    // their own (now unreferenced) state and are simply discarded.
    pingState_ = std::make_shared<PingState>();
    for (const auto& server : servers_) {
        const std::string host = server.ip;
        const int port = server.port;
        const auto state = pingState_;
        std::thread([state, host, port]() {
            auto result = network::pingServerStatus(host, port);
            std::lock_guard<std::mutex> lock(state->mutex);
            state->results.push_back(std::move(result));
        }).detach();
    }
}

void MultiplayerScreen::applyPingResults() {
    if (!pingState_) return;
    std::deque<network::ServerPingResult> results;
    {
        std::lock_guard<std::mutex> lock(pingState_->mutex);
        results.swap(pingState_->results);
    }
    for (const auto& result : results) {
        for (auto& server : servers_) {
            if (server.ip + ":" + std::to_string(server.port) != result.key) continue;
            server.online = result.online;
            server.ping = result.pingMs;
            server.iconPath = result.iconPath;
            if (result.online) {
                if (!result.motd.empty()) server.motd = result.motd;
                if (result.playersOnline >= 0) server.playerCount = result.playersOnline;
                if (result.playersMax > 0) server.maxPlayers = result.playersMax;
                if (!result.versionName.empty()) server.versionString = result.versionName;
            } else {
                server.motd = "Can't connect to server";
            }
            break;
        }
    }
}

void MultiplayerScreen::joinSelectedServer() {
    if (selectedIndex_ >= 0 && selectedIndex_ < static_cast<int>(servers_.size())) {
        if (selectHandler_) {
            selectHandler_(servers_[selectedIndex_]);
        }
    }
}

void MultiplayerScreen::directConnect() {
    ::util::Logger::debug("Net", "directConnect() called, backHandler_: " + std::string(backHandler_ != nullptr ? "true" : "false") + ", screenOpenHandler_: " + std::string(screenOpenHandler_ != nullptr ? "true" : "false"));
    // In Java: minecraft.setScreen(new DirectConnectScreen(this::connectToServer, serverEntry))
    // Create ServerInfo for direct connect
    ServerInfo serverInfo;
    serverInfo.ip = "localhost";
    serverInfo.port = 25565;
    serverInfo.name = "Direct Connect";
    serverInfo.motd = "";
    serverInfo.playerCount = 0;
    serverInfo.maxPlayers = 0;
    serverInfo.version = 0;
    serverInfo.versionString = "";
    serverInfo.ping = 0;
    serverInfo.online = false;

    // Capture handlers directly to avoid member variable issues
    auto backHandlerCopy = backHandler_;
    auto screenOpenHandlerCopy = screenOpenHandler_;
    auto selectHandlerCopy = selectHandler_;
    auto selfCopy = self_;

    // Create DirectConnectScreen with callback
    std::shared_ptr<DirectConnectScreen> directScreen;
    directScreen = std::make_shared<DirectConnectScreen>(
        [backHandlerCopy, screenOpenHandlerCopy, selectHandlerCopy, selfCopy, directScreen](bool success, const ServerInfo& info) {
            ::util::Logger::debug("Net", "DirectConnectScreen callback: success=" + std::string(success ? "true" : "false"));
            if (success && selectHandlerCopy) {
                ::util::Logger::info("Net", "Opening ConnectScreen to " + info.ip + ":" + std::to_string(info.port));
                // For now, just call the select handler which will open ConnectScreen
                selectHandlerCopy(info);
            } else {
                // Cancel was pressed - use backHandler to return to title screen
                if (backHandlerCopy) {
                    backHandlerCopy();
                }
            }
        },
        serverInfo
    );

    // Open the DirectConnectScreen using the screen open handler
    if (screenOpenHandler_) {
        // std::cout << "Opening DirectConnectScreen" << std::endl;
        screenOpenHandler_(directScreen);
    } else {
        // std::cout << "ERROR: screenOpenHandler is null" << std::endl;
    }
}

const std::vector<ServerInfo>& MultiplayerScreen::getServers() const {
    return servers_;
}

}
