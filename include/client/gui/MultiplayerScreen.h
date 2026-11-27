#pragma once

#include "client/gui/Screen.h"
#include "network/ServerPing.h"

#include <deque>
#include <filesystem>
#include <functional>
#include <mutex>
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
    std::string iconPath; // absolute path to the server's favicon PNG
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
    bool mouseScrolled(double amount) override;
    bool keyPressed(int key) override;

    const std::vector<ServerInfo>& getServers() const;

protected:
    void initWidgets() override;

private:
    // The screen is laid out in Java's 854x480 GUI space and scaled to the
    // window exactly like SingleplayerScreen: virtualContext() wraps a
    // DrawContext so draw calls keep using virtual coordinates.
    DrawContext virtualContext(const DrawContext& context) const;
    int uiTextScale() const { return std::max(1, static_cast<int>(std::lround(uiScale_))); }

    void serverSelected(bool active);
    int getRowLeft() const;
    int getRowWidth() const;
    int getScrollbarPosition() const;
    int getMaxScroll() const;
    double getScrollAmount() const { return scrollAmount_; }
    void setScrollAmount(double amount);
    int getRowTop(int index) const;
    int getEntryIndexAtPosition(double mouseX, double mouseY) const;
    void ensureEntryVisible(int index);
    void renderServerList(const DrawContext& context, double mouseX, double mouseY) const;
    void renderServerEntry(const DrawContext& context, int index, int rowX, int rowY,
                           double mouseX, double mouseY, bool hovered) const;
    void loadServers();
    void scanServersFile();
    void saveServers();
    void selectServer(int index);
    void addServer();
    void editServer();
    void openEditServerScreen(int editIndex);
    void deleteServer();
    void refreshServers();
    void joinSelectedServer();
    void directConnect();
    // Real status pings (Java MultiplayerServerListPinger): one detached
    // thread per server, results applied on the next tick().
    void startServerPings();
    void applyPingResults();

    BackHandler backHandler_;
    SelectHandler selectHandler_;
    ScreenOpenHandler screenOpenHandler_;
    std::weak_ptr<Screen> self_;
    std::vector<ServerInfo> servers_;
    int selectedIndex_ = -1;
    double scrollAmount_ = 0.0;
    std::filesystem::path serversFile_;
    bool needsReload_ = true;
    bool scanning_ = false;
    // Ping worker results; replaced on each refresh so stale pings drop out.
    struct PingState {
        std::mutex mutex;
        std::deque<network::ServerPingResult> results;
    };
    std::shared_ptr<PingState> pingState_;
    std::shared_ptr<ButtonWidget> selectButton_;
    std::shared_ptr<ButtonWidget> editButton_;
    std::shared_ptr<ButtonWidget> deleteButton_;
    float uiScale_ = 1.0f;
    int uiWidth_ = 854;
    int uiHeight_ = 480;

    // Java MultiplayerScreen/MultiplayerServerListWidget (EntryListWidget
    // with itemHeight 36): list top 32, bottom height-64, row width
    // 220+85=305, scrollbar at width/2+124+30.
    static constexpr int kGuiWidth = 854;
    static constexpr int kGuiHeight = 480;
    static constexpr int kListTop = 32;
    static constexpr int kListBottomOffset = 64;
    static constexpr int kItemHeight = 36;
    static constexpr int kRowWidth = 305;
    static constexpr int kScrollbarOffset = 154; // width/2 + 124 + 30
};

}
