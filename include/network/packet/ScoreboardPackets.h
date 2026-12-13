#pragma once

#include "network/Packet.h"

#include <cstdint>
#include <string>
#include <vector>

namespace network::packet::s2c::play {

// Java 1.16.1 ClientboundSetDisplayObjectivePacket (0x40): which objective is shown
// in the player list (0), sidebar (1) or below nametags (2).
class ScoreboardDisplayS2CPacket final : public Packet {
public:
    std::int32_t position = 0;
    std::string objectiveName;

    void read(PacketByteBuf& buf) override;
    void write(PacketByteBuf& buf) const override;
    int getId() const override { return 0x40; }
};

// Java 1.16.1 ClientboundSetObjectivePacket (0x47): create/remove/update a
// scoreboard objective. displayTextJson is the raw JSON text component.
class ScoreboardObjectiveS2CPacket final : public Packet {
public:
    static constexpr std::int32_t ACTION_CREATE = 0;
    static constexpr std::int32_t ACTION_REMOVE = 1;
    static constexpr std::int32_t ACTION_UPDATE = 2;
    static constexpr std::int32_t TYPE_INTEGER = 0;
    static constexpr std::int32_t TYPE_HEARTS = 1;

    std::string name;
    std::int32_t action = ACTION_CREATE;
    std::string displayTextJson;
    std::int32_t type = TYPE_INTEGER;

    void read(PacketByteBuf& buf) override;
    void write(PacketByteBuf& buf) const override;
    int getId() const override { return 0x47; }
};

// Java ClientboundSetScorePacket (0x4C): set/remove an entity's score for
// an objective. hasValue=false mirrors action==REMOVE.
class ScoreboardScoreS2CPacket final : public Packet {
public:
    static constexpr std::int32_t ACTION_CREATE = 0;
    static constexpr std::int32_t ACTION_REMOVE = 1;

    std::string entityName;
    std::int32_t action = ACTION_CREATE;
    std::string objectiveName;
    std::int32_t value = 0;
    bool hasValue = false;

    void read(PacketByteBuf& buf) override;
    void write(PacketByteBuf& buf) const override;
    int getId() const override { return 0x4C; }
};

// Java ClientboundSetPlayerTeamPacket (0x4B): team lifecycle + membership.
// displayNameJson/prefixJson/suffixJson are raw JSON text components.
class TeamsS2CPacket final : public Packet {
public:
    static constexpr std::int32_t ACTION_CREATE = 0;
    static constexpr std::int32_t ACTION_REMOVE = 1;
    static constexpr std::int32_t ACTION_UPDATE = 2;
    static constexpr std::int32_t ACTION_ADD_MEMBERS = 3;
    static constexpr std::int32_t ACTION_REMOVE_MEMBERS = 4;

    std::string teamName;
    std::int32_t action = ACTION_CREATE;
    std::string displayNameJson;
    std::string prefixJson;
    std::string suffixJson;
    std::int32_t flags = 0;             // bit0 friendly fire, bit1 see invisible
    std::int32_t nameTagVisibility = 0; // always/hideForOther/hideForOwn/never
    std::int32_t collisionRule = 0;     // always/pushOther/pushOwn/never
    std::int32_t color = 16;            // 0-15 formatting, 16 = reset
    std::vector<std::string> players;

    void read(PacketByteBuf& buf) override;
    void write(PacketByteBuf& buf) const override;
    int getId() const override { return 0x4B; }
};

} // namespace network::packet::s2c::play
