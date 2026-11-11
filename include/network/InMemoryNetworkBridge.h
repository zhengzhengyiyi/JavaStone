#pragma once

#include "network/Packet.h"
#include "network/PacketByteBuf.h"
#include "network/NetworkConnection.h"

#include <atomic>
#include <condition_variable>
#include <functional>
#include <memory>
#include <mutex>
#include <queue>
#include <thread>
#include <vector>

namespace network {

/**
 * In-memory network bridge for testing network integration
 * Connects client and server handlers without actual TCP sockets.
 *
 * Threading model (mirrors Java's integrated server):
 *  - Client->server packets are encoded on the caller's thread, queued,
 *    and decoded/dispatched on a dedicated server thread. Server packet
 *    handlers therefore never run on the client's render thread.
 *  - Server->client packets are still dispatched inline on the sending
 *    thread (server thread, animal-sim thread, autosave); client
 *    handlers only push into mutex-protected queues, so this is safe.
 *
 * Lock ordering: codec mutexes are leaf locks. serverCodecMutex_ is
 * always acquired after IntegratedServer::networkSendMutex_, and the
 * client encoder mutex + inbound queue mutex are only ever held alone —
 * so no lock cycle is possible (the previous single sendMutex_ created
 * an AB-BA deadlock with networkSendMutex_).
 */
class InMemoryNetworkBridge {
public:
        InMemoryNetworkBridge() {
            clientEncoder_.setState(NetworkState::PLAY);
            serverDecoder_.setState(NetworkState::PLAY);
            serverDecoder_.setSide(NetworkSide::SERVERBOUND);
            serverDecoder_.setPacketHandler([this](std::unique_ptr<Packet> packet) {
                if (packet && clientToServerCallback_) clientToServerCallback_(*packet);
            });

            serverEncoder_.setState(NetworkState::PLAY);
            clientDecoder_.setState(NetworkState::PLAY);
            clientDecoder_.setSide(NetworkSide::CLIENTBOUND);
            clientDecoder_.setPacketHandler([this](std::unique_ptr<Packet> packet) {
                if (packet && serverToClientCallback_) serverToClientCallback_(*packet);
            });

            serverThread_ = std::thread(&InMemoryNetworkBridge::serverThreadMain, this);
        }

    ~InMemoryNetworkBridge() {
        shutdown();
    }

    // Stop the C2S dispatch thread and drain any queued frames. Must be
    // called while the server/client handlers are still alive — the
    // session calls this before tearing down IntegratedServer, because
    // member destruction order alone would let the server thread
    // dispatch a packet into a half-destroyed IntegratedServer
    // (observed as "mutex lock failed" aborts on world quit).
    void shutdown() {
        if (inboundStopped_.exchange(true)) {
            if (serverThread_.joinable()) serverThread_.join();
            return;
        }
        {
            std::lock_guard<std::mutex> lock(inboundMutex_);
            stopping_ = true;
        }
        inboundCv_.notify_all();
        if (serverThread_.joinable()) serverThread_.join();
    }

    using ClientToServerCallback = std::function<void(const Packet&)>;
    using ServerToClientCallback = std::function<void(const Packet&)>;

    void setClientToServerCallback(ClientToServerCallback callback) {
        clientToServerCallback_ = std::move(callback);
    }

    void setServerToClientCallback(ServerToClientCallback callback) {
        serverToClientCallback_ = std::move(callback);
    }

    // Client sends to server: encode on the caller's thread, then hand
    // the frame to the server thread. Returns immediately — server-side
    // effects (block updates, inventory syncs, chunk streams) arrive as
    // ordinary server->client packets a few ms later.
    void sendClientToServer(const Packet& packet) {
        if (inboundStopped_.load()) return;
        std::vector<std::uint8_t> frame;
        {
            std::lock_guard<std::mutex> lock(clientEncoderMutex_);
            frame = clientEncoder_.encodePacket(packet);
        }
        {
            std::lock_guard<std::mutex> lock(inboundMutex_);
            inbound_.push(std::move(frame));
        }
        inboundCv_.notify_one();
    }

    // Server sends to client: encode + decode + dispatch inline on the
    // sending thread. Client handlers only touch mutex-protected queues,
    // and this lock is always the last one acquired (after
    // networkSendMutex_), keeping lock order acyclic.
    void sendServerToClient(const Packet& packet) {
        std::lock_guard<std::mutex> lock(serverCodecMutex_);
        const auto frame = serverEncoder_.encodePacket(packet);
        clientDecoder_.feed(frame.data(), frame.size());
    }

private:
    void serverThreadMain() {
        for (;;) {
            std::vector<std::uint8_t> frame;
            {
                std::unique_lock<std::mutex> lock(inboundMutex_);
                inboundCv_.wait(lock, [this]() {
                    return stopping_ || !inbound_.empty();
                });
                if (stopping_ && inbound_.empty()) return;
                frame = std::move(inbound_.front());
                inbound_.pop();
            }
            // serverDecoder_ is only ever touched by this thread.
            serverDecoder_.feed(frame.data(), frame.size());
        }
    }

    ClientToServerCallback clientToServerCallback_;
    ServerToClientCallback serverToClientCallback_;

    // clientEncoder_ can be hit by the render thread (input packets) and
    // by server threads (client replies such as TeleportConfirm).
    std::mutex clientEncoderMutex_;
    NetworkConnection clientEncoder_;

    // serverEncoder_ + clientDecoder_ are shared by the server thread,
    // the animal-sim thread and autosave — serialize them together.
    std::mutex serverCodecMutex_;
    NetworkConnection serverEncoder_;
    NetworkConnection clientDecoder_;

    // serverDecoder_ is owned exclusively by serverThread_.
    NetworkConnection serverDecoder_;

    std::mutex inboundMutex_;
    std::condition_variable inboundCv_;
    std::queue<std::vector<std::uint8_t>> inbound_;
    bool stopping_ = false;
    std::atomic<bool> inboundStopped_{false};
    std::thread serverThread_;
};

} // namespace network
