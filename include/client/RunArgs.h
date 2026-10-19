#pragma once

#include <string>
#include <vector>

namespace client {

/**
 * RunArgs represents command-line arguments for running the game.
 */
class RunArgs {
public:
    RunArgs() : serverPort_(25565), singlePlayer_(true) {}

    const std::string& getServerAddress() const { return serverAddress_; }
    int getServerPort() const { return serverPort_; }
    bool isSinglePlayer() const { return singlePlayer_; }
    const std::vector<std::string>& getExtraArgs() const { return extraArgs_; }

    void setServerAddress(const std::string& address) { serverAddress_ = address; }
    void setServerPort(int port) { serverPort_ = port; }
    void setSinglePlayer(bool singlePlayer) { singlePlayer_ = singlePlayer; }
    void addExtraArg(const std::string& arg) { extraArgs_.push_back(arg); }

private:
    std::string serverAddress_;
    int serverPort_;
    bool singlePlayer_;
    std::vector<std::string> extraArgs_;
};

} // namespace client
