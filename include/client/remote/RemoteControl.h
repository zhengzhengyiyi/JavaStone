#pragma once

#include <atomic>
#include <memory>

namespace client::remote {

class RemoteControlServer;

// Process-wide handle so InGameScreen can reach the server without a
// MinecraftClient pointer. Installed by MinecraftClient at startup when
// --remote-control is passed; nullptr otherwise (feature fully disabled).
void installServer(RemoteControlServer* server);
void uninstallServer();
RemoteControlServer* activeServer();

} // namespace client::remote
