#include "network/packet/PlayerListS2CPacket.h"
#include "network/PacketByteBuf.h"

#include <stdexcept>

namespace network::packet::s2c::play {
namespace {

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
        if (v < 0) continue; // skip whitespace
        accum = (accum << 6) | v;
        bits += 6;
        if (bits >= 8) {
            bits -= 8;
            out.push_back(static_cast<std::uint8_t>((accum >> bits) & 0xFF));
        }
    }
    return out;
}

// The "textures" profile property is base64-encoded JSON containing
// {"textures":{"SKIN":{"url":"https://textures.minecraft.net/texture/..."}}}.
std::string extractSkinUrl(const std::string& base64) {
    const std::vector<std::uint8_t> json = base64Decode(base64);
    const std::string text(json.begin(), json.end());
    const std::size_t urlKey = text.find("\"url\"");
    if (urlKey == std::string::npos) return {};
    const std::size_t colon = text.find(':', urlKey);
    const std::size_t quote1 = text.find('"', colon == std::string::npos ? urlKey : colon + 1);
    if (colon == std::string::npos || quote1 == std::string::npos) return {};
    const std::size_t quote2 = text.find('"', quote1 + 1);
    if (quote2 == std::string::npos) return {};
    return text.substr(quote1 + 1, quote2 - quote1 - 1);
}

} // namespace

void PlayerListS2CPacket::read(PacketByteBuf& buf) {
    action = buf.readVarInt();
    const std::int32_t count = buf.readVarInt();
    if (count < 0 || count > 10000) throw std::runtime_error("PlayerList too large");
    for (std::int32_t i = 0; i < count; ++i) {
        Entry entry;
        switch (action) {
            case 0: { // ADD_PLAYER
                entry.uuidHex = buf.readUuidHex();
                entry.name = buf.readString(16);
                const std::int32_t propCount = buf.readVarInt();
                if (propCount < 0 || propCount > 64) throw std::runtime_error("Too many player properties");
                for (std::int32_t p = 0; p < propCount; ++p) {
                    const std::string propName = buf.readString(32767);
                    const std::string propValue = buf.readString(32767);
                    if (buf.readBoolean()) {
                        (void)buf.readString(32767); // signature — unused
                    }
                    if (propName == "textures" && entry.skinUrl.empty()) {
                        entry.skinUrl = extractSkinUrl(propValue);
                    }
                }
                entry.gameMode = buf.readVarInt();
                entry.latency = buf.readVarInt();
                if (buf.readBoolean()) {
                    (void)buf.readString(262144); // display name JSON — unused for now
                }
                break;
            }
            case 1: { // UPDATE_GAME_MODE
                entry.uuidHex = buf.readUuidHex();
                entry.gameMode = buf.readVarInt();
                break;
            }
            case 2: { // UPDATE_LATENCY
                entry.uuidHex = buf.readUuidHex();
                entry.latency = buf.readVarInt();
                break;
            }
            case 3: { // UPDATE_DISPLAY_NAME
                entry.uuidHex = buf.readUuidHex();
                if (buf.readBoolean()) {
                    (void)buf.readString(262144);
                }
                break;
            }
            case 4: { // REMOVE_PLAYER
                entry.uuidHex = buf.readUuidHex();
                break;
            }
            default:
                throw std::runtime_error("Unknown PlayerList action");
        }
        entries.push_back(std::move(entry));
    }
}

void PlayerListS2CPacket::write(PacketByteBuf& buf) const {
    buf.writeVarInt(action);
    buf.writeVarInt(static_cast<std::int32_t>(entries.size()));
    for (const auto& entry : entries) {
        if (entry.uuidHex.size() == 32) buf.writeUuidHex(entry.uuidHex);
        switch (action) {
            case 0:
                buf.writeString(entry.name, 16);
                buf.writeVarInt(0); // no properties re-encoded
                buf.writeVarInt(entry.gameMode < 0 ? 0 : entry.gameMode);
                buf.writeVarInt(entry.latency);
                buf.writeBoolean(false);
                break;
            case 1:
                buf.writeVarInt(entry.gameMode < 0 ? 0 : entry.gameMode);
                break;
            case 2:
                buf.writeVarInt(entry.latency);
                break;
            default:
                break;
        }
    }
}

} // namespace network::packet::s2c::play
