#include "client/remote/RemoteControlServer.h"

#include "client/ClientPlayerEntity.h"
#include "client/network/ClientPlayNetworkHandler.h"
#include "client/network/ClientPlayerInteractionManager.h"
#include "inventory/ItemRegistry.h"
#include "inventory/PlayerInventory.h"
#include "network/packet/ClientCommandC2SPacket.h"
#include "util/Logger.h"

#include "network/socket_compat.h"

#include <cerrno>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <sstream>
#include <vector>

namespace client::remote {
namespace {

constexpr std::size_t kMaxLine = 4096;
constexpr std::size_t kMaxPending = 1024;

bool parseDouble(const std::string& s, double& out) {
    try {
        std::size_t used = 0;
        out = std::stod(s, &used);
        return used == s.size();
    } catch (...) {
        return false;
    }
}

bool parseOnOff(const std::string& s, bool& out) {
    if (s == "on" || s == "1" || s == "true" || s == "yes") { out = true; return true; }
    if (s == "off" || s == "0" || s == "false" || s == "no") { out = false; return true; }
    return false;
}

std::string fmt3(double v) {
    char buf[64];
    std::snprintf(buf, sizeof(buf), "%.3f", v);
    return buf;
}

// "x=.. y=.. z=.. yaw=.. ..." observation vector shared by the `state`
// command and the unsolicited STATE telemetry lines.
std::string stateFields(
    ClientPlayerEntity& player,
    network::ClientPlayerInteractionManager& interaction,
    const std::string& gameMode,
    float health) {
    const int slot = interaction.inventory()
        ? interaction.inventory()->getSelectedSlot() : -1;
    std::string held = "empty";
    if (interaction.inventory() && slot >= 0) {
        const auto stack = interaction.inventory()->getStack(slot);
        if (!stack.isEmpty()) {
            const auto* def = inventory::ItemRegistry::byId(stack.item);
            held = (def ? def->identifier : std::to_string(stack.item)) +
                   "x" + std::to_string(stack.count);
        }
    }
    return
        "x=" + fmt3(player.getX()) +
        " y=" + fmt3(player.getY()) +
        " z=" + fmt3(player.getZ()) +
        " yaw=" + fmt3(player.getYaw()) +
        " pitch=" + fmt3(player.getPitch()) +
        " onGround=" + (player.isOnGround() ? "1" : "0") +
        " health=" + fmt3(health) +
        " food=" + std::to_string(player.getFoodLevel()) +
        " gamemode=" + gameMode +
        " sprint=" + (player.isSprinting() ? "1" : "0") +
        " sneak=" + (player.isSneaking() ? "1" : "0") +
        " held=" + held;
}

} // namespace

RemoteControlServer::~RemoteControlServer() {
    stop();
}

bool RemoteControlServer::start(int port) {
    if (running_.load()) return true;
    ::network::socketApiInit();
    const ::network::Socket fd = ::socket(AF_INET, SOCK_STREAM, 0);
    if (fd == ::network::kInvalidSocket) return false;

    int yes = 1;
    setsockopt(fd, SOL_SOCKET, SO_REUSEADDR,
               reinterpret_cast<const char*>(&yes),
               static_cast<::network::SockLen>(sizeof(yes)));

    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_port = htons(static_cast<std::uint16_t>(port));
    addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK); // localhost only, never exposed

    if (::bind(fd, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) != 0 ||
        ::listen(fd, 8) != 0) {
        ::network::sockClose(fd);
        return false;
    }

    listenFd_ = fd;
    port_ = port;
    stop_.store(false);
    running_.store(true);
    acceptThread_ = std::thread(&RemoteControlServer::acceptLoop, this);
    return true;
}

void RemoteControlServer::stop() {
    if (!running_.exchange(false)) return;
    stop_.store(true);
    if (listenFd_ != ::network::kInvalidSocket) {
        ::shutdown(listenFd_, SHUT_RDWR);
        ::network::sockClose(listenFd_);
        listenFd_ = ::network::kInvalidSocket;
    }
    {
        std::lock_guard<std::mutex> lock(connsMutex_);
        for (auto& [id, conn] : conns_) {
            conn.alive = false;
            if (conn.fd != ::network::kInvalidSocket)
                ::shutdown(conn.fd, SHUT_RDWR);
        }
    }
    if (acceptThread_.joinable()) acceptThread_.join();
    std::lock_guard<std::mutex> lock(queueMutex_);
    pending_.clear();
}

void RemoteControlServer::acceptLoop() {
    while (!stop_.load()) {
        pollfd pfd{listenFd_, POLLIN, 0};
        const int ready = ::network::sockPoll(&pfd, 1, 100);
        if (ready <= 0) continue;
        const ::network::Socket fd =
            ::accept(listenFd_, nullptr, nullptr);
        if (fd == ::network::kInvalidSocket) continue;

        int id = 0;
        {
            std::lock_guard<std::mutex> lock(connsMutex_);
            id = nextConn_++;
            conns_[id] = Conn{fd, true};
        }
        ::util::Logger::info("RemoteControl", "client connected (conn " +
            std::to_string(id) + ")");
        std::thread(&RemoteControlServer::connLoop, this, id, fd).detach();
    }
}

void RemoteControlServer::connLoop(int connId, ::network::Socket fd) {
    std::string buffer;
    buffer.reserve(512);
    char chunk[2048];
    for (;;) {
        const auto n = ::network::sockRecv(fd, chunk, sizeof(chunk), 0);
        if (n <= 0) break;
        buffer.append(chunk, static_cast<std::size_t>(n));
        std::size_t pos = 0;
        for (;;) {
            const std::size_t nl = buffer.find('\n', pos);
            if (nl == std::string::npos) break;
            std::string line = buffer.substr(pos, nl - pos);
            pos = nl + 1;
            while (!line.empty() && (line.back() == '\r' || line.back() == ' ' || line.back() == '\t'))
                line.pop_back();
            if (!line.empty()) enqueue(connId, line);
        }
        buffer.erase(0, pos);
        if (buffer.size() > kMaxLine) buffer.clear(); // resync on garbage
    }
    {
        std::lock_guard<std::mutex> lock(connsMutex_);
        auto it = conns_.find(connId);
        if (it != conns_.end()) {
            it->second.alive = false;
            conns_.erase(it);
        }
    }
    ::network::sockClose(fd);
    ::util::Logger::info("RemoteControl", "client disconnected (conn " +
        std::to_string(connId) + ")");
}

void RemoteControlServer::enqueue(int connId, const std::string& line) {
    std::lock_guard<std::mutex> lock(queueMutex_);
    if (pending_.size() >= kMaxPending) pending_.pop_front();
    pending_.push_back({connId, line});
}

void RemoteControlServer::respond(int connId, const std::string& text) {
    ::network::Socket fd = ::network::kInvalidSocket;
    {
        std::lock_guard<std::mutex> lock(connsMutex_);
        const auto it = conns_.find(connId);
        if (it == conns_.end() || !it->second.alive) return;
        fd = it->second.fd;
    }
    std::string out = text;
    out.push_back('\n');
    std::lock_guard<std::mutex> lock(sendMutex_);
    std::size_t sent = 0;
    while (sent < out.size()) {
        const auto n = ::network::sockSend(fd, out.data() + sent,
                                           out.size() - sent, 0);
        if (n <= 0) return;
        sent += static_cast<std::size_t>(n);
    }
}

void RemoteControlServer::service(
    ClientPlayerEntity& player,
    network::ClientPlayerInteractionManager& interaction,
    network::ClientPlayNetworkHandler* network,
    const std::string& gameMode,
    float health,
    std::function<void()> requestQuit) {

    servicedThisTick_ = true;

    // 1. Drain queued commands.
    std::deque<Pending> batch;
    {
        std::lock_guard<std::mutex> lock(queueMutex_);
        batch.swap(pending_);
    }
    for (const Pending& p : batch) {
        execute(p.conn, p.line, player, interaction, network, gameMode,
                health, requestQuit);
    }

    // 2. walkto steering — runs every tick while a goal is active.
    if (goalActive_) {
        const double dx = goalX_ - player.getX();
        const double dz = goalZ_ - player.getZ();
        const double dist = std::hypot(dx, dz);
        if (dist <= goalTol_) {
            goalActive_ = false;
            inputs_.forward = false;
            if (goalOwnedJump_) {
                inputs_.jump = false;
                goalOwnedJump_ = false;
            }
        } else {
            const double yawDeg = std::atan2(-dx, dz) * 180.0 / M_PI;
            player.setRotation(static_cast<float>(yawDeg), player.getPitch());
            inputs_.forward = true;
            if (goalJump_ && !inputs_.jump) {
                inputs_.jump = true;
                goalOwnedJump_ = true;
            }
        }
    }

    // 3. Held attack/use actions.
    if (attackHeld_) interaction.doAttack();
    if (useHeld_) interaction.doItemUse();

    // 4. Telemetry push — one STATE line per tick to every connected
    // client (see REMOTE_CONTROL.md). tick= lets controllers measure
    // end-to-end latency against their own clock.
    ++tickCounter_;
    std::vector<int> targets;
    {
        std::lock_guard<std::mutex> lock(connsMutex_);
        targets.reserve(conns_.size());
        for (const auto& [id, conn] : conns_)
            if (conn.alive && conn.fd != ::network::kInvalidSocket)
                targets.push_back(id);
    }
    if (!targets.empty()) {
        const std::string line =
            "STATE tick=" + std::to_string(tickCounter_) + " " +
            stateFields(player, interaction, gameMode, health);
        for (const int id : targets) respond(id, line);
    }
}

void RemoteControlServer::serviceMenu(std::function<void()> requestQuit) {
    if (servicedThisTick_) {
        servicedThisTick_ = false;
        return;
    }
    // No world ticked this frame — release any held inputs/goals so a
    // disconnect or world unload can't leave the player walking forever.
    inputs_ = InputState{};
    goalActive_ = false;
    goalOwnedJump_ = false;
    attackHeld_ = false;
    useHeld_ = false;

    std::deque<Pending> batch;
    {
        std::lock_guard<std::mutex> lock(queueMutex_);
        batch.swap(pending_);
    }
    for (const Pending& p : batch) {
        std::istringstream in(p.line);
        std::string cmd;
        in >> cmd;
        for (char& c : cmd) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        if (cmd == "ping") respond(p.conn, "OK pong");
        else if (cmd == "help") respond(p.conn, helpText());
        else if (cmd == "quit") {
            respond(p.conn, "OK quitting");
            if (requestQuit) requestQuit();
        } else respond(p.conn, "ERR not in a world");
    }
}

void RemoteControlServer::execute(
    int connId, const std::string& line,
    ClientPlayerEntity& player,
    network::ClientPlayerInteractionManager& interaction,
    network::ClientPlayNetworkHandler* network,
    const std::string& gameMode,
    float health,
    std::function<void()>& requestQuit) {

    std::istringstream in(line);
    std::string cmd;
    in >> cmd;
    for (char& c : cmd) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));

    auto ok = [&](const std::string& s = "") {
        respond(connId, s.empty() ? "OK" : "OK " + s);
    };
    auto err = [&](const std::string& s) { respond(connId, "ERR " + s); };
    auto needNetwork = [&]() -> bool {
        if (network) return true;
        err("no network handler");
        return false;
    };

    if (cmd.empty()) { err("empty command"); return; }

    // ---- queries ----
    if (cmd == "help") { respond(connId, helpText()); return; }
    if (cmd == "ping") { ok("pong"); return; }
    if (cmd == "pos") {
        ok("x=" + fmt3(player.getX()) + " y=" + fmt3(player.getY()) +
           " z=" + fmt3(player.getZ()));
        return;
    }
    if (cmd == "state") {
        ok(stateFields(player, interaction, gameMode, health));
        return;
    }

    // ---- movement buttons ----
    if (cmd == "forward" || cmd == "back" || cmd == "left" || cmd == "right" ||
        cmd == "jump" || cmd == "sneak" || cmd == "sprint") {
        std::string value;
        in >> value;
        bool on = false;
        if (!parseOnOff(value, on)) { err("usage: " + cmd + " on|off"); return; }
        if (cmd == "forward") inputs_.forward = on;
        else if (cmd == "back") inputs_.backward = on;
        else if (cmd == "left") inputs_.left = on;
        else if (cmd == "right") inputs_.right = on;
        else if (cmd == "jump") inputs_.jump = on;
        else if (cmd == "sneak") inputs_.sneak = on;
        else inputs_.sprint = on;
        ok();
        return;
    }

    // ---- per-tick input frame (primary protocol; see REMOTE_CONTROL.md) ----
    // One line per tick, key=value fields. Movement keys are absolute —
    // an absent key means "off", so send the full frame every tick.
    // yaw/pitch set absolute view angles, dyaw/dpitch add deltas.
    // atk/use hold the mouse buttons, click=l|r fires a single click.
    if (cmd == "in" || cmd == "input" || cmd == "frame") {
        InputState fr;
        bool hasYaw = false, hasPitch = false, hasDYaw = false, hasDPitch = false;
        bool hasAtk = false, hasUse = false, atk = false, use = false;
        double yaw = 0.0, pitch = 0.0, dYaw = 0.0, dPitch = 0.0;
        std::string tok;
        while (in >> tok) {
            const auto eq = tok.find('=');
            if (eq == std::string::npos) {
                err("bad frame token '" + tok + "' (want key=value)");
                return;
            }
            const std::string k = tok.substr(0, eq);
            const std::string v = tok.substr(eq + 1);
            bool b = false;
            double d = 0.0;
            const bool isBool = parseOnOff(v, b);
            const bool isNum = parseDouble(v, d);
            auto bad = [&](const char* what) {
                err(std::string("bad ") + what + " value '" + v + "'");
            };
            if (k == "f" || k == "forward") {
                if (!isBool) { bad("f"); return; } fr.forward = b;
            } else if (k == "b" || k == "back") {
                if (!isBool) { bad("b"); return; } fr.backward = b;
            } else if (k == "l" || k == "left") {
                if (!isBool) { bad("l"); return; } fr.left = b;
            } else if (k == "r" || k == "right") {
                if (!isBool) { bad("r"); return; } fr.right = b;
            } else if (k == "j" || k == "jump") {
                if (!isBool) { bad("j"); return; } fr.jump = b;
            } else if (k == "sn" || k == "sneak") {
                if (!isBool) { bad("sn"); return; } fr.sneak = b;
            } else if (k == "sp" || k == "sprint") {
                if (!isBool) { bad("sp"); return; } fr.sprint = b;
            } else if (k == "atk" || k == "attack") {
                if (!isBool) { bad("atk"); return; } hasAtk = true; atk = b;
            } else if (k == "use") {
                if (!isBool) { bad("use"); return; } hasUse = true; use = b;
            } else if (k == "yaw") {
                if (!isNum) { bad("yaw"); return; } hasYaw = true; yaw = d;
            } else if (k == "pitch") {
                if (!isNum) { bad("pitch"); return; } hasPitch = true; pitch = d;
            } else if (k == "dyaw") {
                if (!isNum) { bad("dyaw"); return; } hasDYaw = true; dYaw = d;
            } else if (k == "dpitch") {
                if (!isNum) { bad("dpitch"); return; } hasDPitch = true; dPitch = d;
            } else if (k == "click") {
                std::string c = v;
                for (char& ch : c) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
                if (c == "l" || c == "left") interaction.doAttack();
                else if (c == "r" || c == "right") interaction.doItemUse();
                else { err("bad click value '" + v + "' (want l|r)"); return; }
            } else {
                err("unknown frame key '" + k + "'");
                return;
            }
        }
        inputs_ = fr;
        if (hasAtk) attackHeld_ = atk;
        if (hasUse) useHeld_ = use;
        if (hasYaw || hasPitch || hasDYaw || hasDPitch) {
            float ny = hasYaw ? static_cast<float>(yaw) : player.getYaw();
            float np = hasPitch ? static_cast<float>(pitch) : player.getPitch();
            if (hasDYaw) ny += static_cast<float>(dYaw);
            if (hasDPitch) np += static_cast<float>(dPitch);
            player.setRotation(ny, np);
        }
        ok();
        return;
    }

    if (cmd == "stop") {
        inputs_ = InputState{};
        goalActive_ = false;
        goalOwnedJump_ = false;
        attackHeld_ = false;
        useHeld_ = false;
        ok("stopped");
        return;
    }

    // ---- walkto goal ----
    if (cmd == "walkto" || cmd == "goto") {
        std::string a, b, c, d;
        in >> a >> b >> c >> d;
        if (a.empty()) {
            ok(goalActive_
                ? "goal x=" + fmt3(goalX_) + " z=" + fmt3(goalZ_) +
                  " tol=" + fmt3(goalTol_)
                : "no goal");
            return;
        }
        if (a == "off" || a == "stop" || a == "cancel") {
            goalActive_ = false;
            inputs_.forward = false;
            if (goalOwnedJump_) { inputs_.jump = false; goalOwnedJump_ = false; }
            ok("goal cleared");
            return;
        }
        double x, z;
        if (!parseDouble(a, x) || !parseDouble(b, z)) {
            err("usage: walkto <x> <z> [tolerance] [jump on|off]");
            return;
        }
        double tol = 0.6;
        if (!c.empty()) {
            if (!parseDouble(c, tol) || tol < 0.0) {
                err("bad tolerance");
                return;
            }
        }
        bool jump = false;
        if (!d.empty() && !parseOnOff(d, jump)) {
            err("bad jump flag");
            return;
        }
        goalX_ = x;
        goalZ_ = z;
        goalTol_ = tol;
        goalJump_ = jump;
        goalActive_ = true;
        ok("walking to " + fmt3(x) + "," + fmt3(z));
        return;
    }

    // ---- look ----
    if (cmd == "look") {
        std::string a, b;
        in >> a >> b;
        double yaw, pitch;
        if (!parseDouble(a, yaw) || !parseDouble(b, pitch)) {
            err("usage: look <yaw> <pitch>  (degrees)");
            return;
        }
        player.setRotation(static_cast<float>(yaw), static_cast<float>(pitch));
        ok("yaw=" + fmt3(player.getYaw()) + " pitch=" + fmt3(player.getPitch()));
        return;
    }
    if (cmd == "look_at") {
        std::string a, b, c;
        in >> a >> b >> c;
        double tx, ty, tz;
        if (!parseDouble(a, tx) || !parseDouble(b, ty) || !parseDouble(c, tz)) {
            err("usage: look_at <x> <y> <z>");
            return;
        }
        const double eyeY = player.getY() + player.getStandingEyeHeight();
        const double dx = tx - player.getX();
        const double dy = ty - eyeY;
        const double dz = tz - player.getZ();
        const double horiz = std::hypot(dx, dz);
        const double yaw = std::atan2(-dx, dz) * 180.0 / M_PI;
        const double pitch = std::atan2(-dy, horiz) * 180.0 / M_PI;
        player.setRotation(static_cast<float>(yaw), static_cast<float>(pitch));
        ok("yaw=" + fmt3(player.getYaw()) + " pitch=" + fmt3(player.getPitch()));
        return;
    }

    // ---- teleport (client-side; the server may rubber-band it back) ----
    if (cmd == "tp") {
        std::string a, b, c;
        in >> a >> b >> c;
        double x, y, z;
        if (!parseDouble(a, x) || !parseDouble(b, y) || !parseDouble(c, z)) {
            err("usage: tp <x> <y> <z>");
            return;
        }
        player.setPosition(x, y, z);
        ok("tp " + fmt3(x) + " " + fmt3(y) + " " + fmt3(z));
        return;
    }

    // ---- actions ----
    if (cmd == "attack" || cmd == "use") {
        std::string mode;
        in >> mode;
        for (char& ch : mode) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
        bool& held = cmd == "attack" ? attackHeld_ : useHeld_;
        if (mode.empty() || mode == "once") {
            if (cmd == "attack") interaction.doAttack();
            else interaction.doItemUse();
            ok("once");
        } else if (mode == "on") {
            held = true;
            ok("held");
        } else if (mode == "off") {
            held = false;
            ok();
        } else if (mode == "toggle") {
            held = !held;
            ok(held ? "held" : "released");
        } else {
            err("usage: " + cmd + " [on|off|once|toggle]");
        }
        return;
    }

    if (cmd == "held") {
        std::string slotStr;
        in >> slotStr;
        int slot = -1;
        try { slot = std::stoi(slotStr); } catch (...) {}
        if (slot < 0 || slot > 8 || !interaction.inventory()) {
            err("usage: held <0-8>");
            return;
        }
        interaction.inventory()->setSelectedSlot(slot);
        interaction.syncSelectedSlot();
        ok("slot=" + std::to_string(slot));
        return;
    }

    if (cmd == "drop") {
        std::string all;
        in >> all;
        interaction.dropSelectedItem(all == "all" || all == "1");
        ok();
        return;
    }

    if (cmd == "chat") {
        std::string message;
        std::getline(in, message);
        while (!message.empty() && message.front() == ' ') message.erase(message.begin());
        if (message.empty()) { err("usage: chat <message>"); return; }
        if (!needNetwork()) return;
        network->sendChatMessage(message);
        ok();
        return;
    }

    if (cmd == "respawn") {
        if (!needNetwork()) return;
        auto packet = std::make_shared<::network::packet::c2s::play::ClientCommandC2SPacket>();
        packet->mode = ::network::packet::c2s::play::ClientCommandC2SPacket::Mode::PERFORM_RESPAWN;
        network->sendPacket(packet);
        ok();
        return;
    }

    if (cmd == "quit") {
        if (requestQuit) requestQuit();
        ok("quitting");
        return;
    }

    err("unknown command '" + cmd + "' — try 'help'");
}

std::string RemoteControlServer::helpText() {
    return
        "OK commands:\n"
        "  in f=0 b=0 l=0 r=0 j=0 sn=0 sp=0 [yaw=.. pitch=..|dyaw=.. dpitch=..]\n"
        "      [atk=0|1 use=0|1] [click=l|r]   <- per-tick input frame\n"
        "  pos | state\n"
        "  forward|back|left|right|jump|sneak|sprint on|off\n"
        "  stop\n"
        "  walkto <x> <z> [tolerance] [jump on|off] | walkto off\n"
        "  look <yaw> <pitch> | look_at <x> <y> <z>\n"
        "  tp <x> <y> <z>   (client-side, server may correct)\n"
        "  attack [on|off|once|toggle] | use [on|off|once|toggle]\n"
        "  held <0-8> | drop [all] | chat <message> | respawn | quit\n"
        "  ping | help";
}

} // namespace client::remote
