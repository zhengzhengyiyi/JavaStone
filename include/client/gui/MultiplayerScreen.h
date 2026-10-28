#pragma once

#include "client/gui/Screen.h"

#include <filesystem>
#include <functional>
#include <optional>
#include <string>
#include <vector>

namespace Client::Gui {

struct ServerInfo {
    std::string name;
    std::string ip;
    int port;
    std::string motd;
    int playerCount;
    int maxPlayers;
    int version;
    std::string versionString;
    long long ping;
    bool online;
};

class MultiplayerScreen final : public Screen {
public:
    using BackHandler = std::function<void()>;
    using SelectHandler = std::function<void(const ServerInfo&)>;
    using ScreenOpenHandler = std::function<void(std::shared_ptr<Screen>)>;

    explicit MultiplayerScreen(BackHandler backHandler = {}, SelectHandler selectHandler = {}, ScreenOpenHandler screenOpenHandler = {});

    void setSelf(std::shared_ptr<Screen> self);
    void init(int width, int height) override;
    void tick() override;
    void render(const DrawContext& context, double mouseX, double mouseY) override;
    void removed() override;
    bool mouseClicked(double mouseX, double mouseY, int button) override;

    const std::vector<ServerInfo>& getServers() const;

protected:
    void initWidgets() override;

private:
    void loadServers();
    void scanServersFile();
    void saveServers();
    void selectServer(int index);
    void addServer();
    void editServer();
    void deleteServer();
    void refreshServers();
    void joinSelectedServer();
    void directConnect();

    BackHandler backHandler_;
    SelectHandler selectHandler_;
    ScreenOpenHandler screenOpenHandler_;
    std::weak_ptr<Screen> self_;
    std::vector<ServerInfo> servers_;
    int selectedIndex_ = -1;
    int scrollOffset_ = 0;
    std::filesystem::path serversFile_;
    bool needsReload_ = true;
    bool scanning_ = false;
};

}
