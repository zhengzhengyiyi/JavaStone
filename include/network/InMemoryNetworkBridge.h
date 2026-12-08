#pragma once

#include "network/Packet.h"
#include "network/PacketByteBuf.h"
#include "network/NetworkConnection.h"

#include <atomic>
#include <condition_variable>
#include <cstdio>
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
 *  - Server->client packets are encoded on the sending thread and handed
 *    to a dedicated client-dispatch thread, mirroring the C2S direction.
 *    Chunk-data packets are ~130 KB each; decoding them inline on the
 *    sender (server thread, animal-sim, autosave, chunk workers) used to
 *    serialize every other S2C packet — including GUI opens — behind
 *    chunk codec work. Client handlers only push into mutex-protected
 *    queues, so dispatch on its own thread is safe.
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
            clientThread_ = std::thread(&InMemoryNetworkBridge::clientThreadMain, this);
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
            if (clientThread_.joinable()) clientThread_.join();
            return;
        }
        {
            std::lock_guard<std::mutex> lock(inboundMutex_);
            stopping_ = true;
        }
        inboundCv_.notify_all();
        {
            std::lock_guard<std::mutex> lock(clientInboundMutex_);
            clientStopping_ = true;
        }
        clientInboundStopped_.store(true);
        clientCv_.notify_all();
        if (serverThread_.joinable()) serverThread_.join();
        if (clientThread_.joinable()) clientThread_.join();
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

    // Server sends to client: encode on the sending thread, queue the
    // frame, and let the client-dispatch thread decode + dispatch. Senders
    // only pay for the encode — the expensive decode of large chunk
    // packets no longer blocks GUI opens or other small packets behind
    // it. Frames are queued while still holding serverCodecMutex_ so the
    // dispatch order matches encode order across all producer threads.
    void sendServerToClient(const Packet& packet) {
        if (clientInboundStopped_.load()) return;
        std::vector<std::uint8_t> frame;
        {
            std::lock_guard<std::mutex> lock(serverCodecMutex_);
            frame = serverEncoder_.encodePacket(packet);
            {
                std::lock_guard<std::mutex> inboundLock(clientInboundMutex_);
                clientInbound_.push(std::move(frame));
            }
        }
        clientCv_.notify_one();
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
                // Drop the backlog on shutdown: the session is ending, so
                // chewing through queued movement/interact packets (each of
                // which can trigger chunk generation server-side) just
                // stalls world quit.
                if (stopping_) return;
                frame = std::move(inbound_.front());
                inbound_.pop();
            }
            // serverDecoder_ is only ever touched by this thread.
            serverDecoder_.feed(frame.data(), frame.size());
        }
    }

    void clientThreadMain() {
        for (;;) {
            std::vector<std::uint8_t> frame;
            {
                std::unique_lock<std::mutex> lock(clientInboundMutex_);
                clientCv_.wait(lock, [this]() {
                    return clientStopping_ || !clientInbound_.empty();
                });
                // Same drop-on-stop: queued S2C frames (chunk streams can
                // backlog hundreds of ~130 KB packets on world entry)
                // would otherwise all be decoded during quit.
                if (clientStopping_) return;
                frame = std::move(clientInbound_.front());
                clientInbound_.pop();
            }
            // clientDecoder_ is only ever touched by this thread.
            clientDecoder_.feed(frame.data(), frame.size());
        }
    }

    ClientToServerCallback clientToServerCallback_;
    ServerToClientCallback serverToClientCallback_;

    // clientEncoder_ can be hit by the render thread (input packets) and
    // by server threads (client replies such as TeleportConfirm).
    std::mutex clientEncoderMutex_;
    NetworkConnection clientEncoder_;

    // serverEncoder_ is shared by the server thread, the animal-sim
    // thread, autosave and the chunk workers — serialize encodes. The
    // mutex is also held while queueing the frame so clientInbound_
    // order matches encode order across producers.
    std::mutex serverCodecMutex_;
    NetworkConnection serverEncoder_;

    // clientDecoder_ + clientInbound_ are owned exclusively by
    // clientThread_; producers only append frames under
    // clientInboundMutex_ while holding serverCodecMutex_.
    std::mutex clientInboundMutex_;
    std::condition_variable clientCv_;
    std::queue<std::vector<std::uint8_t>> clientInbound_;
    bool clientStopping_ = false;
    std::atomic<bool> clientInboundStopped_{false};
    NetworkConnection clientDecoder_;

    // serverDecoder_ is owned exclusively by serverThread_.
    NetworkConnection serverDecoder_;

    std::mutex inboundMutex_;
    std::condition_variable inboundCv_;
    std::queue<std::vector<std::uint8_t>> inbound_;
    bool stopping_ = false;
    std::atomic<bool> inboundStopped_{false};
    std::thread serverThread_;
    std::thread clientThread_;
};

} // namespace network
