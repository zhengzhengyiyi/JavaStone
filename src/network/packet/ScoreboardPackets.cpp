#include "network/packet/ScoreboardPackets.h"
#include "network/PacketByteBuf.h"

namespace network::packet::s2c::play {

void ScoreboardDisplayS2CPacket::read(PacketByteBuf& buf) {
    position = buf.readUnsignedByte();
    objectiveName = buf.readString(16);
}

void ScoreboardDisplayS2CPacket::write(PacketByteBuf& buf) const {
    buf.writeByte(static_cast<std::int8_t>(position));
    buf.writeString(objectiveName, 16);
}

void ScoreboardObjectiveS2CPacket::read(PacketByteBuf& buf) {
    name = buf.readString(16);
    action = buf.readUnsignedByte();
    if (action != ACTION_REMOVE) {
        displayTextJson = buf.readString(262144);
        type = buf.readVarInt();
    }
}

void ScoreboardObjectiveS2CPacket::write(PacketByteBuf& buf) const {
    buf.writeString(name, 16);
    buf.writeByte(static_cast<std::int8_t>(action));
    if (action != ACTION_REMOVE) {
        buf.writeString(displayTextJson, 262144);
        buf.writeVarInt(type);
    }
}

void ScoreboardScoreS2CPacket::read(PacketByteBuf& buf) {
    entityName = buf.readString(40);
    action = buf.readUnsignedByte();
    objectiveName = buf.readString(16);
    if (action != ACTION_REMOVE) {
        value = buf.readVarInt();
        hasValue = true;
    }
}

void ScoreboardScoreS2CPacket::write(PacketByteBuf& buf) const {
    buf.writeString(entityName, 40);
    buf.writeByte(static_cast<std::int8_t>(action));
    buf.writeString(objectiveName, 16);
    if (action != ACTION_REMOVE) buf.writeVarInt(value);
}

void TeamsS2CPacket::read(PacketByteBuf& buf) {
    teamName = buf.readString(16);
    action = buf.readUnsignedByte();
    if (action == ACTION_CREATE || action == ACTION_UPDATE) {
        // Java order: displayName, flags, visibility, collisionRule, color,
        // prefix, suffix — text components are JSON strings (262144 max).
        displayNameJson = buf.readString(262144);
        flags = buf.readUnsignedByte();
        const std::string visibility = buf.readString(40);
        nameTagVisibility = visibility == "hideForOtherTeams" ? 1
            : visibility == "hideForOwnTeam" ? 2
            : visibility == "never" ? 3 : 0;
        const std::string collision = buf.readString(40);
        collisionRule = collision == "pushOtherTeams" ? 1
            : collision == "pushOwnTeam" ? 2
            : collision == "never" ? 3 : 0;
        color = buf.readVarInt();
        prefixJson = buf.readString(262144);
        suffixJson = buf.readString(262144);
    }
    if (action == ACTION_CREATE || action == ACTION_ADD_MEMBERS ||
        action == ACTION_REMOVE_MEMBERS) {
        const std::int32_t count = buf.readVarInt();
        players.reserve(static_cast<std::size_t>(count));
        for (std::int32_t i = 0; i < count; ++i)
            players.push_back(buf.readString(40));
    }
}

void TeamsS2CPacket::write(PacketByteBuf& buf) const {
    buf.writeString(teamName, 16);
    buf.writeByte(static_cast<std::int8_t>(action));
    if (action == ACTION_CREATE || action == ACTION_UPDATE) {
        buf.writeString(displayNameJson, 262144);
        buf.writeByte(static_cast<std::int8_t>(flags));
        buf.writeString(nameTagVisibility == 1 ? "hideForOtherTeams"
            : nameTagVisibility == 2 ? "hideForOwnTeam"
            : nameTagVisibility == 3 ? "never" : "always", 40);
        buf.writeString(collisionRule == 1 ? "pushOtherTeams"
            : collisionRule == 2 ? "pushOwnTeam"
            : collisionRule == 3 ? "never" : "always", 40);
        buf.writeVarInt(color);
        buf.writeString(prefixJson, 262144);
        buf.writeString(suffixJson, 262144);
    }
    if (action == ACTION_CREATE || action == ACTION_ADD_MEMBERS ||
        action == ACTION_REMOVE_MEMBERS) {
        buf.writeVarInt(static_cast<std::int32_t>(players.size()));
        for (const auto& player : players) buf.writeString(player, 40);
    }
}

} // namespace network::packet::s2c::play
