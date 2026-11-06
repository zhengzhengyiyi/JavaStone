#include "client/gui/MultiplayerScreen.h"
#include "util/Logger.h"
#include "client/gui/screen/DirectConnectScreen.h"
#include "client/gui/screen/ConnectScreen.h"
#include "client/gui/screen/DisconnectedScreen.h"
#include "util/text/TextPackage.h"

#include <algorithm>
#include <cstdlib>
#include <fstream>
#include <iostream>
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

std::string formatPing(long long ping) {
    if (ping < 0) return "?";
    if (ping < 50) return std::to_string(ping) + "ms";
    if (ping < 150) return std::to_string(ping) + "ms";
    if (ping < 300) return std::to_string(ping) + "ms";
    return std::to_string(ping) + "ms";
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
    Screen::init(width, height);
    loadServers();
}

void MultiplayerScreen::tick() {
    if (needsReload_) {
        loadServers();
        needsReload_ = false;
    }
}

void MultiplayerScreen::render(const DrawContext& context, double mouseX, double mouseY) {
    if (context.fill) {
        context.fill(0, 0, width_, height_, 0xffc6c6c6u);
        context.fill(0, 0, width_, height_, 0x60050505u);
    }

    const int listY = 32;
    const int listHeight = height_ - 220;
    const int itemHeight = 68;
    const int visibleItems = listHeight / itemHeight;
    
    const int maxScroll = std::max(0, static_cast<int>(servers_.size()) - visibleItems);
    scrollOffset_ = std::clamp(scrollOffset_, 0, maxScroll);

    if (context.fill) {
        context.fill(width_ / 2 - 200, listY, 400, listHeight, 0xff000000u);
    }

    for (int i = 0; i < visibleItems && (scrollOffset_ + i) < static_cast<int>(servers_.size()); ++i) {
        const int index = scrollOffset_ + i;
        const int itemY = listY + i * itemHeight;
        const bool selected = (index == selectedIndex_);
        
        if (context.fill) {
            const unsigned int bgColor = selected ? 0xff808080u : 0xff404040u;
            context.fill(width_ / 2 - 198, itemY + 1, 396, itemHeight - 2, bgColor);
        }
        
        if (context.text) {
            const ServerInfo& server = servers_[index];
            const int textY = itemY + 10;
            context.text(server.name, width_ / 2 - 180, textY, 0xffffffffu, false, 2);
            
            const std::string pingStr = formatPing(server.ping);
            const std::string playerStr = server.online ? 
                (std::to_string(server.playerCount) + "/" + std::to_string(server.maxPlayers)) : "---";
            
            context.text(playerStr, width_ / 2 + 100, textY, 0xaaaaaau, false, 2);
            context.text(pingStr, width_ / 2 + 180, textY, 0xaaaaaau, false, 2);
        }
    }

    Screen::render(context, mouseX, mouseY);
}

void MultiplayerScreen::removed() {
    saveServers();
    // Don't call backHandler_ here - it's called by the parent screen management
}

bool MultiplayerScreen::mouseClicked(double mouseX, double mouseY, int button) {
    if (button != 0) return false;
    
    const int listY = 32;
    const int listHeight = height_ - 220;
    const int itemHeight = 68;
    const int visibleItems = listHeight / itemHeight;
    
    // Check if click is within the list area
    if (mouseX >= width_ / 2 - 200 && mouseX <= width_ / 2 + 200 &&
        mouseY >= listY && mouseY <= listY + listHeight) {
        const int clickedIndex = static_cast<int>((mouseY - listY) / itemHeight) + scrollOffset_;
        if (clickedIndex >= 0 && clickedIndex < static_cast<int>(servers_.size())) {
            selectedIndex_ = clickedIndex;
            return true;
        }
    }
    
    return Screen::mouseClicked(mouseX, mouseY, button);
}

void MultiplayerScreen::initWidgets() {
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
        translated("selectServer.edit"),
        [this] { editServer(); });
    editButton->setTextScale(2);
    addButton(editButton);

    auto deleteButton = std::make_shared<ButtonWidget>(
        scaleForegroundPosition(scaleAroundCenter(center + 2, center), center),
        buttonY, smallButtonWidth, buttonHeight,
        translated("selectServer.delete"),
        [this] { deleteServer(); });
    deleteButton->setTextScale(2);
    addButton(deleteButton);

    auto refreshButton = std::make_shared<ButtonWidget>(
        scaleForegroundPosition(scaleAroundCenter(center - 100, center), center),
        buttonY - buttonSpacing, smallButtonWidth, buttonHeight,
        translated("selectServer.refresh"),
        [this] { refreshServers(); });
    refreshButton->setTextScale(2);
    addButton(refreshButton);

    auto selectButton = std::make_shared<ButtonWidget>(
        scaleForegroundPosition(scaleAroundCenter(center + 2, center), center),
        buttonY - buttonSpacing, smallButtonWidth, buttonHeight,
        translated("selectServer.select"),
        [this] { joinSelectedServer(); });
    selectButton->setTextScale(2);
    addButton(selectButton);

    auto addServerButton = std::make_shared<ButtonWidget>(
        scaleForegroundPosition(center - 200, center),
        buttonY - buttonSpacing * 2, buttonWidth, buttonHeight,
        translated("selectServer.add"),
        [this] { addServer(); });
    addServerButton->setTextScale(2);
    addButton(addServerButton);

    auto directConnectButton = std::make_shared<ButtonWidget>(
        scaleForegroundPosition(center - 200, center),
        buttonY - buttonSpacing * 3, buttonWidth, buttonHeight,
        translated("selectServer.direct"),
        [this] { directConnect(); });
    directConnectButton->setTextScale(2);
    addButton(directConnectButton);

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
    // TODO: Implement add server dialog
    ServerInfo info;
    info.name = "New Server";
    info.ip = "localhost";
    info.port = 25565;
    info.motd = "A Minecraft Server";
    info.playerCount = 0;
    info.maxPlayers = 20;
    info.version = 0;
    info.versionString = "Unknown";
    info.ping = -1;
    info.online = false;
    servers_.push_back(info);
    saveServers();
}

void MultiplayerScreen::editServer() {
    // TODO: Implement edit server dialog
}

void MultiplayerScreen::deleteServer() {
    if (selectedIndex_ >= 0 && selectedIndex_ < static_cast<int>(servers_.size())) {
        servers_.erase(servers_.begin() + selectedIndex_);
        selectedIndex_ = -1;
        saveServers();
    }
}

void MultiplayerScreen::refreshServers() {
    // TODO: Implement server pinging/refreshing
    scanning_ = true;
    for (auto& server : servers_) {
        // Simulate ping (in real implementation, would actually ping the server)
        server.ping = 50 + (rand() % 100);
        server.online = true;
        server.playerCount = rand() % 20;
    }
    scanning_ = false;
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
