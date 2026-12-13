#include "client/remote/RemoteControl.h"
#include "client/remote/RemoteControlServer.h"

namespace client::remote {
namespace {
std::atomic<RemoteControlServer*> g_active{nullptr};
}

void installServer(RemoteControlServer* server) {
    g_active.store(server, std::memory_order_release);
}

void uninstallServer() {
    g_active.store(nullptr, std::memory_order_release);
}

RemoteControlServer* activeServer() {
    return g_active.load(std::memory_order_acquire);
}

} // namespace client::remote
