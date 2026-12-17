#include "network/ServerPing.h"
#include "network/ProtocolVersion.h"

#include "util/text/JsonValue.h"

#include "network/socket_compat.h"

#include <cerrno>
#include <chrono>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <functional>
#include <string_view>
#include <vector>

namespace network {
namespace {

constexpr int kRecvTimeoutMs = 4000;

void appendVarInt(std::vector<std::uint8_t>& out, std::uint32_t value) {
    do {
        std::uint8_t byte = static_cast<std::uint8_t>(value & 0x7F);
        value >>= 7;
        if (value != 0) byte |= 0x80;
        out.push_back(byte);
    } while (value != 0);
}

void appendString(std::vector<std::uint8_t>& out, const std::string& value) {
    appendVarInt(out, static_cast<std::uint32_t>(value.size()));
    out.insert(out.end(), value.begin(), value.end());
}

// length-prefixed packet: varint size | varint packetId | payload
void appendPacket(std::vector<std::uint8_t>& stream, int packetId,
                  const std::vector<std::uint8_t>& payload) {
    std::vector<std::uint8_t> body;
    appendVarInt(body, static_cast<std::uint32_t>(packetId));
    body.insert(body.end(), payload.begin(), payload.end());
    appendVarInt(stream, static_cast<std::uint32_t>(body.size()));
    stream.insert(stream.end(), body.begin(), body.end());
}

bool sendAll(Socket fd, const std::uint8_t* data, std::size_t size) {
    std::size_t sent = 0;
    while (sent < size) {
        const auto n = sockSend(fd, data + sent, size - sent, 0);
        if (n <= 0) return false;
        sent += static_cast<std::size_t>(n);
    }
    return true;
}

// Minimal stream reader over a recv buffer.
struct Reader {
    std::vector<std::uint8_t> buf;
    std::size_t pos = 0;

    bool need(std::size_t n) { return buf.size() - pos >= n; }
    std::uint8_t u8() { return buf[pos++]; }
    std::uint16_t u16() {
        const std::uint16_t v = static_cast<std::uint16_t>(buf[pos]) << 8 | buf[pos + 1];
        pos += 2;
        return v;
    }
    std::uint64_t u64() {
        std::uint64_t v = 0;
        for (int i = 0; i < 8; ++i) v = (v << 8) | buf[pos + i];
        pos += 8;
        return v;
    }
    bool varInt(std::uint32_t& out) {
        std::uint32_t value = 0;
        for (int i = 0; i < 5; ++i) {
            if (!need(1)) return false;
            const std::uint8_t b = u8();
            value |= static_cast<std::uint32_t>(b & 0x7F) << (7 * i);
            if (!(b & 0x80)) { out = value; return true; }
        }
        return false;
    }
    bool string(std::string& out, std::size_t maxLen = 1 << 20) {
        std::uint32_t len = 0;
        if (!varInt(len) || len > maxLen || !need(len)) return false;
        out.assign(reinterpret_cast<const char*>(buf.data() + pos), len);
        pos += len;
        return true;
    }
};

// Reads exactly one framed packet payload (packet id + body) into `reader`.
// Returns false on timeout/EOF/malformed frame.
bool readPacket(Socket fd, Reader& reader) {
    reader.buf.clear();
    reader.pos = 0;
    std::vector<std::uint8_t> raw;
    std::uint8_t chunk[4096];
    // Read the varint length first, byte-by-byte.
    std::uint32_t length = 0;
    int shift = 0;
    for (;;) {
        const auto n = sockRecv(fd, chunk, 1, 0);
        if (n <= 0) return false;
        const std::uint8_t b = chunk[0];
        length |= static_cast<std::uint32_t>(b & 0x7F) << shift;
        if (!(b & 0x80)) break;
        shift += 7;
        if (shift > 28 || length > (8u << 20)) return false;
    }
    if (length == 0 || length > (8u << 20)) return false;
    raw.reserve(length);
    while (raw.size() < length) {
        const auto n = sockRecv(fd, chunk, std::min(sizeof(chunk), length - raw.size()), 0);
        if (n <= 0) return false;
        raw.insert(raw.end(), chunk, chunk + n);
    }
    reader.buf = std::move(raw);
    return true;
}

const char* namedColorCode(const std::string& name) {
    static const std::pair<const char*, const char*> colors[] = {
        {"black", "0"}, {"dark_blue", "1"}, {"dark_green", "2"},
        {"dark_aqua", "3"}, {"dark_red", "4"}, {"purple", "5"},
        {"gold", "6"}, {"gray", "7"}, {"dark_gray", "8"}, {"blue", "9"},
        {"green", "a"}, {"aqua", "b"}, {"red", "c"}, {"light_purple", "d"},
        {"yellow", "e"}, {"white", "f"},
    };
    for (const auto& [key, code] : colors) {
        if (name == key) return code;
    }
    return nullptr;
}

// Renders a chat-style JSON text component into §-coded text for the GUI
// text renderer (which already understands § colors/formatting).
void appendTextComponent(const Texts::JsonValue& node, std::string& out) {
    if (node.isString()) {
        out += node.asString();
        return;
    }
    if (!node.isObject()) return;
    if (node.contains("color")) {
        const auto& color = node.at("color");
        if (color.isString()) {
            if (const char* code = namedColorCode(color.asString())) {
                out += "§";
                out += code;
            }
        }
    }
    if (node.contains("bold") && node.at("bold").isBool() && node.at("bold").asBool()) out += "§l";
    if (node.contains("italic") && node.at("italic").isBool() && node.at("italic").asBool()) out += "§o";
    if (node.contains("underlined") && node.at("underlined").isBool() && node.at("underlined").asBool()) out += "§n";
    if (node.contains("strikethrough") && node.at("strikethrough").isBool() && node.at("strikethrough").asBool()) out += "§m";
    if (node.contains("obfuscated") && node.at("obfuscated").isBool() && node.at("obfuscated").asBool()) out += "§k";
    if (node.contains("text")) appendTextComponent(node.at("text"), out);
    if (node.contains("translate")) {
        const auto& tr = node.at("translate");
        if (tr.isString()) out += tr.asString();
    }
    if (node.contains("extra") && node.at("extra").isArray()) {
        for (const auto& child : node.at("extra").asArray()) {
            appendTextComponent(child, out);
        }
    }
}

std::vector<std::uint8_t> base64Decode(const std::string& in) {
    auto val = [](char c) -> int {
        if (c >= 'A' && c <= 'Z') return c - 'A';
        if (c >= 'a' && c <= 'z') return c - 'a' + 26;
        if (c >= '0' && c <= '9') return c - '0' + 52;
        if (c == '+') return 62;
        if (c == '/') return 63;
        return -1;
    };
    std::vector<std::uint8_t> out;
    out.reserve(in.size() * 3 / 4);
    int accum = 0, bits = 0;
    for (char c : in) {
        if (c == '=') break;
        const int v = val(c);
        if (v < 0) continue;
        accum = (accum << 6) | v;
        bits += 6;
        if (bits >= 8) {
            bits -= 8;
            out.push_back(static_cast<std::uint8_t>((accum >> bits) & 0xFF));
        }
    }
    return out;
}

// The status JSON's "favicon" is "data:image/png;base64,<data>". Decode it
// and cache the PNG under minecraft/server_icons/<hash>.png so the GUI can
// blit it through the normal texture path. Returns "" on any failure.
std::string cacheServerIcon(const std::string& favicon) {
    constexpr std::string_view prefix = "data:image/png;base64,";
    if (favicon.rfind(prefix.data(), 0) != 0) return {};
    const std::string encoded = favicon.substr(prefix.size());
    const std::vector<std::uint8_t> png = base64Decode(encoded);
    // PNG magic: 89 50 4E 47 0D 0A 1A 0A
    if (png.size() < 16 || png[0] != 0x89 || png[1] != 'P' || png[2] != 'N' ||
        png[3] != 'G') {
        return {};
    }
    const std::filesystem::path dir =
        std::filesystem::current_path() / "javastone" / "server_icons";
    std::error_code ec;
    std::filesystem::create_directories(dir, ec);
    // Hash the payload so a changed favicon gets a fresh texture key.
    const std::string name = std::to_string(std::hash<std::string>{}(encoded)) + ".png";
    const std::filesystem::path file = dir / name;
    {
        std::ofstream out(file, std::ios::binary | std::ios::trunc);
        if (!out) return {};
        out.write(reinterpret_cast<const char*>(png.data()),
                  static_cast<std::streamsize>(png.size()));
    }
    return file.string();
}

std::string motdFromJson(const Texts::JsonValue& description) {
    std::string out;
    if (description.isString()) out = description.asString();
    else appendTextComponent(description, out);
    // The server list entry has a single MOTD line — keep the first.
    if (const std::size_t nl = out.find('\n'); nl != std::string::npos) {
        out.resize(nl);
    }
    return out;
}

} // namespace

ServerPingResult pingServerStatus(const std::string& host, int port) {
    socketApiInit();

    ServerPingResult result;
    result.key = host + ":" + std::to_string(port);

    addrinfo hints{}, *addresses = nullptr;
    hints.ai_family = AF_UNSPEC;
    hints.ai_socktype = SOCK_STREAM;
    if (::getaddrinfo(host.c_str(), std::to_string(port).c_str(), &hints, &addresses) != 0 ||
        !addresses) {
        return result; // online = false
    }

    Socket fd = kInvalidSocket;
    for (addrinfo* ai = addresses; ai; ai = ai->ai_next) {
        fd = ::socket(ai->ai_family, ai->ai_socktype, ai->ai_protocol);
        if (fd == kInvalidSocket) continue;
        timeval timeout{4, 0};
        setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO,
                   reinterpret_cast<const char*>(&timeout),
                   static_cast<SockLen>(sizeof(timeout)));
        setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO,
                   reinterpret_cast<const char*>(&timeout),
                   static_cast<SockLen>(sizeof(timeout)));
        int noDelay = 1;
        setsockopt(fd, IPPROTO_TCP, TCP_NODELAY,
                   reinterpret_cast<const char*>(&noDelay),
                   static_cast<SockLen>(sizeof(noDelay)));
        if (::connect(fd, ai->ai_addr, ai->ai_addrlen) == 0) break;
        sockClose(fd);
        fd = kInvalidSocket;
    }
    ::freeaddrinfo(addresses);
    if (fd == kInvalidSocket) return result;

    // --- handshake (next state = status) ---
    std::vector<std::uint8_t> hsPayload;
    appendVarInt(hsPayload, static_cast<std::uint32_t>(MINECRAFT_PROTOCOL_VERSION));
    appendString(hsPayload, host);
    hsPayload.push_back(static_cast<std::uint8_t>((port >> 8) & 0xFF));
    hsPayload.push_back(static_cast<std::uint8_t>(port & 0xFF));
    appendVarInt(hsPayload, 1); // next state: status
    std::vector<std::uint8_t> stream;
    appendPacket(stream, 0x00, hsPayload); // handshake packet id
    // status request: packet id 0x00 with empty payload
    appendPacket(stream, 0x00, {});
    if (!sendAll(fd, stream.data(), stream.size())) {
        sockClose(fd);
        return result;
    }

    // --- status response ---
    Reader reader;
    if (!readPacket(fd, reader)) {
        sockClose(fd);
        result.timedOut = true;
        return result;
    }
    std::uint32_t packetId = 0;
    std::string json;
    if (!reader.varInt(packetId) || packetId != 0x00 || !reader.string(json)) {
        sockClose(fd);
        result.timedOut = true;
        return result;
    }

    // --- ping -> pong round trip ---
    const auto pingStart = std::chrono::steady_clock::now();
    const std::uint64_t pingPayload = 0x0123456789ABCDEFULL;
    std::vector<std::uint8_t> pingBody;
    for (int i = 7; i >= 0; --i) {
        pingBody.push_back(static_cast<std::uint8_t>((pingPayload >> (8 * i)) & 0xFF));
    }
    std::vector<std::uint8_t> pingStream;
    appendPacket(pingStream, 0x01, pingBody);
    if (!sendAll(fd, pingStream.data(), pingStream.size()) ||
        !readPacket(fd, reader)) {
        // Ping failure doesn't invalidate the status itself.
    } else {
        std::uint32_t pongId = 0;
        bool pongOk = reader.varInt(pongId) && pongId == 0x01 && reader.need(8);
        if (pongOk) {
            std::uint64_t echoed = 0;
            for (int i = 0; i < 8; ++i) echoed = (echoed << 8) | reader.u8();
            pongOk = echoed == pingPayload;
        }
        if (pongOk) {
            result.pingMs = static_cast<int>(std::chrono::duration_cast<
                std::chrono::milliseconds>(
                std::chrono::steady_clock::now() - pingStart).count());
        }
    }
    sockClose(fd);

    // --- parse the status JSON ---
    try {
        const Texts::JsonValue root = Texts::JsonValue::parse(json);
        if (root.isObject()) {
            if (root.contains("description")) {
                result.motd = motdFromJson(root.at("description"));
            }
            if (root.contains("players") && root.at("players").isObject()) {
                const auto& players = root.at("players");
                if (players.contains("online") && players.at("online").isNumber()) result.playersOnline = static_cast<int>(players.at("online").asNumber());
                if (players.contains("max") && players.at("max").isNumber()) result.playersMax = static_cast<int>(players.at("max").asNumber());
            }
            if (root.contains("version") && root.at("version").isObject()) {
                const auto& version = root.at("version");
                if (version.contains("name") && version.at("name").isString()) {
                    result.versionName = version.at("name").asString();
                }
            }
            // Java MultiplayerServerListPinger: favicon = "data:image/png;base64,..."
            if (root.contains("favicon") && root.at("favicon").isString()) {
                result.iconPath = cacheServerIcon(root.at("favicon").asString());
            }
        }
    } catch (...) {
        // Malformed JSON still counts as online; fields stay at defaults.
    }
    result.online = true;
    return result;
}

} // namespace network
