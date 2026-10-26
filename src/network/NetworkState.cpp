#include "network/NetworkState.h"

namespace network {

NetworkStateRegistry& NetworkStateRegistry::getInstance() {
    static NetworkStateRegistry instance;
    return instance;
}

void NetworkStateRegistry::registerPacket(NetworkState state, NetworkSide side, int id, PacketFactory factory) {
    packetRegistry_[state][side][id] = std::move(factory);
}

std::optional<int> NetworkStateRegistry::getPacketId(NetworkState state, NetworkSide side, const Packet& packet) const {
    auto stateIt = packetRegistry_.find(state);
    if (stateIt == packetRegistry_.end()) return std::nullopt;

    auto sideIt = stateIt->second.find(side);
    if (sideIt == stateIt->second.end()) return std::nullopt;

    for (const auto& [id, factory] : sideIt->second) {
        auto testPacket = factory();
        if (testPacket && typeid(packet) == typeid(*testPacket)) {
            return id;
        }
    }

    return std::nullopt;
}

std::unique_ptr<Packet> NetworkStateRegistry::createPacket(NetworkState state, NetworkSide side, int id) const {
    auto stateIt = packetRegistry_.find(state);
    if (stateIt == packetRegistry_.end()) return nullptr;

    auto sideIt = stateIt->second.find(side);
    if (sideIt == stateIt->second.end()) return nullptr;

    auto packetIt = sideIt->second.find(id);
    if (packetIt == sideIt->second.end()) return nullptr;

    return packetIt->second();
}

std::optional<NetworkState> NetworkStateRegistry::byId(int id) {
    if (id < -1 || id > 2) return std::nullopt;
    return static_cast<NetworkState>(id);
}

} // namespace network
