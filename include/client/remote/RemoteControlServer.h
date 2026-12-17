#pragma once

#include <atomic>
#include <deque>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <unordered_map>

#include "network/socket_compat.h"

namespace client {
class ClientPlayerEntity;
namespace network {
class ClientPlayerInteractionManager;
class ClientPlayNetworkHandler;
}
}

namespace client::remote {

// Remote-control channel for scripts / trained agents (see REMOTE_CONTROL.md).
//
// A tiny TCP server bound to 127.0.0.1 only. Socket threads never touch game
// state: they move raw command lines into a queue, and service() — called
// once per client tick on the render thread from InGameScreen — executes
// every command against the live player/interactions and answers queries
// with the freshest state. Remote inputs are OR-ed with keyboard input, so
// a human can play at the same time.
class RemoteControlServer {
public:
    RemoteControlServer() = default;
    ~RemoteControlServer();

    RemoteControlServer(const RemoteControlServer&) = delete;
    RemoteControlServer& operator=(const RemoteControlServer&) = delete;

    // Binds 127.0.0.1:port and starts the accept thread. Returns false when
    // the port is unavailable.
    bool start(int port);
    void stop();
    bool running() const { return running_.load(std::memory_order_acquire); }
    int port() const { return port_; }

    // Movement buttons held by remote commands. Read on the game thread in
    // InGameScreen::tick and OR-ed with the keyboard state.
    struct InputState {
        bool forward = false;
        bool backward = false;
        bool left = false;
        bool right = false;
        bool jump = false;
        bool sneak = false;
        bool sprint = false;
    };
    InputState inputState() const { return inputs_; }

    // Game-thread entry point, invoked once per tick before the keyboard
    // setInput call. Drains the command queue (queries are answered from the
    // arguments passed in), steers any active walkto goal, and runs held
    // attack/use actions.
    void service(ClientPlayerEntity& player,
                 network::ClientPlayerInteractionManager& interaction,
                 network::ClientPlayNetworkHandler* network,
                 const std::string& gameMode,
                 float health,
                 std::function<void()> requestQuit);

    // Called once per client tick when no world is loaded. Releases any
    // held inputs/goals left over from a previous world and answers
    // menu-safe commands (ping/help/quit); world commands get
    // "ERR not in a world".
    void serviceMenu(std::function<void()> requestQuit);

private:
    void acceptLoop();
    void connLoop(int connId, ::network::Socket fd);
    void enqueue(int connId, const std::string& line);
    void respond(int connId, const std::string& text);
    void execute(int connId, const std::string& line,
                 ClientPlayerEntity& player,
                 network::ClientPlayerInteractionManager& interaction,
                 network::ClientPlayNetworkHandler* network,
                 const std::string& gameMode,
                 float health,
                 std::function<void()>& requestQuit);
    static std::string helpText();

    std::atomic<bool> running_{false};
    std::atomic<bool> stop_{false};
    ::network::Socket listenFd_ = ::network::kInvalidSocket;
    int port_ = 0;
    std::thread acceptThread_;

    struct Pending {
        int conn;
        std::string line;
    };
    std::mutex queueMutex_;
    std::deque<Pending> pending_;

    struct Conn {
        ::network::Socket fd = ::network::kInvalidSocket;
        bool alive = true;
    };
    std::mutex connsMutex_;
    std::mutex sendMutex_;
    std::unordered_map<int, Conn> conns_;
    int nextConn_ = 1;

    // ---- game-thread-only state (socket threads never touch these) ----
    InputState inputs_;
    bool goalActive_ = false;
    bool goalOwnedJump_ = false;
    double goalX_ = 0.0;
    double goalZ_ = 0.0;
    double goalTol_ = 0.6;
    bool goalJump_ = false;
    bool attackHeld_ = false;
    bool useHeld_ = false;
    // Set by service() each tick; serviceMenu() uses it to detect that a
    // world tick already ran this frame.
    bool servicedThisTick_ = false;
    // Incremented once per in-world tick; stamped into STATE telemetry.
    unsigned long long tickCounter_ = 0;
};

} // namespace client::remote
