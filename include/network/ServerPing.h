#pragma once

#include <string>

namespace network {

/**
 * Result of a Minecraft "status" ping (the same exchange the server list
 * uses): TCP connect -> handshake (next state = status) -> status request ->
 * JSON response -> ping -> pong (round-trip time).
 */
struct ServerPingResult {
    std::string key;          // "host:port" the result belongs to
    bool online = false;      // TCP + status handshake succeeded
    bool timedOut = false;    // connected but no valid status response
    std::string motd;         // plain/§-formatted description text
    int playersOnline = -1;
    int playersMax = -1;
    std::string versionName;
    int pingMs = -1;          // -1 when the pong never arrived
    std::string iconPath;     // absolute path to the decoded favicon PNG
};

/**
 * Blocking status ping; safe to call from a worker thread. Returns online=false
 * on DNS/connect failure, timedOut=true on protocol/timeout failure.
 */
ServerPingResult pingServerStatus(const std::string& host, int port);

} // namespace network
