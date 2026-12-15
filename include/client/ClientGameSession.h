#pragma once

#include <cstdint>
#include <string>

namespace client {

/**
 * Immutable snapshot of the current play-session facts, exposed to the
 * GameSession bridge (telemetry/analytics). Mirrors
 * net.minecraft.client.ClientGameSession: playerCount, remoteServer,
 * difficulty, gameMode and sessionId captured at construction.
 */
class ClientGameSession {
public:
    ClientGameSession(int playerCount, bool remoteServer,
                      std::string difficulty, std::string gameMode,
                      std::string sessionId)
        : playerCount_(playerCount), remoteServer_(remoteServer),
          difficulty_(std::move(difficulty)), gameMode_(std::move(gameMode)),
          sessionId_(std::move(sessionId)) {}

    int getPlayerCount() const { return playerCount_; }
    bool isRemoteServer() const { return remoteServer_; }
    const std::string& getDifficulty() const { return difficulty_; }
    const std::string& getGameMode() const { return gameMode_; }
    const std::string& getSessionId() const { return sessionId_; }

private:
    int playerCount_;
    bool remoteServer_;
    std::string difficulty_;
    std::string gameMode_;
    std::string sessionId_;
};

} // namespace client
