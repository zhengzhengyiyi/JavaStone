#include "network/packet/AdvancementPackets.h"
#include "network/ItemStackIO.h"
#include "network/PacketByteBuf.h"

namespace network::packet::s2c::play {
namespace {

void writeAdvancementDefinition(PacketByteBuf& buf, const AdvancementDefinition& def) {
    buf.writeBoolean(!def.parentId.empty());
    if (!def.parentId.empty()) buf.writeString(def.parentId, 32767);
    buf.writeBoolean(def.hasDisplay);
    if (def.hasDisplay) {
        const auto& d = def.display;
        buf.writeString(d.titleJson, 262144);
        buf.writeString(d.descriptionJson, 262144);
        // Internal icon serialization (not the Java slot format).
        buf.writeBoolean(!d.icon.isEmpty());
        if (!d.icon.isEmpty()) {
            buf.writeVarInt(d.icon.item);
            buf.writeByte(static_cast<std::int8_t>(d.icon.count));
            buf.writeVarInt(d.icon.damage);
            buf.writeVarInt(d.icon.mapId);
            buf.writeString(d.icon.customName, 32767);
            writeStackEnchants(buf, d.icon);
        }
        buf.writeVarInt(d.frame);
        std::int32_t flags = 0;
        if (d.hasBackground) flags |= 1;
        if (d.showToast) flags |= 2;
        if (d.hidden) flags |= 4;
        buf.writeInt(flags);
        if (d.hasBackground) buf.writeString(d.background, 32767);
        buf.writeFloat(d.x);
        buf.writeFloat(d.y);
    }
    buf.writeVarInt(static_cast<std::int32_t>(def.criteria.size()));
    for (const auto& criterion : def.criteria) buf.writeString(criterion, 32767);
    buf.writeVarInt(static_cast<std::int32_t>(def.requirements.size()));
    for (const auto& row : def.requirements) {
        buf.writeVarInt(static_cast<std::int32_t>(row.size()));
        for (const auto& criterion : row) buf.writeString(criterion, 32767);
    }
}

AdvancementDefinition readAdvancementDefinition(PacketByteBuf& buf) {
    AdvancementDefinition def;
    if (buf.readBoolean()) def.parentId = buf.readString(32767);
    def.hasDisplay = buf.readBoolean();
    if (def.hasDisplay) {
        auto& d = def.display;
        d.titleJson = buf.readString(262144);
        d.descriptionJson = buf.readString(262144);
        if (buf.readBoolean()) {
            d.icon.item = buf.readVarInt();
            d.icon.count = buf.readByte();
            d.icon.damage = buf.readVarInt();
            d.icon.mapId = buf.readVarInt();
            d.icon.customName = buf.readString(32767);
            readStackEnchants(buf, d.icon);
        }
        d.frame = buf.readVarInt();
        const std::int32_t flags = buf.readInt();
        d.hasBackground = (flags & 1) != 0;
        d.showToast = (flags & 2) != 0;
        d.hidden = (flags & 4) != 0;
        if (d.hasBackground) d.background = buf.readString(32767);
        d.x = buf.readFloat();
        d.y = buf.readFloat();
    }
    const std::int32_t criteriaCount = buf.readVarInt();
    def.criteria.reserve(static_cast<std::size_t>(criteriaCount));
    for (std::int32_t i = 0; i < criteriaCount; ++i)
        def.criteria.push_back(buf.readString(32767));
    const std::int32_t requirementCount = buf.readVarInt();
    def.requirements.reserve(static_cast<std::size_t>(requirementCount));
    for (std::int32_t i = 0; i < requirementCount; ++i) {
        const std::int32_t rowSize = buf.readVarInt();
        std::vector<std::string> row;
        row.reserve(static_cast<std::size_t>(rowSize));
        for (std::int32_t j = 0; j < rowSize; ++j)
            row.push_back(buf.readString(32767));
        def.requirements.push_back(std::move(row));
    }
    return def;
}

} // namespace

void AdvancementsS2CPacket::read(PacketByteBuf& buf) {
    clearCurrent = buf.readBoolean();
    const std::int32_t addCount = buf.readVarInt();
    toAdd.reserve(static_cast<std::size_t>(addCount));
    for (std::int32_t i = 0; i < addCount; ++i) {
        const std::string id = buf.readString(32767);
        toAdd.emplace_back(id, readAdvancementDefinition(buf));
    }
    const std::int32_t removeCount = buf.readVarInt();
    toRemove.reserve(static_cast<std::size_t>(removeCount));
    for (std::int32_t i = 0; i < removeCount; ++i)
        toRemove.push_back(buf.readString(32767));
    const std::int32_t progressCount = buf.readVarInt();
    progress.reserve(static_cast<std::size_t>(progressCount));
    for (std::int32_t i = 0; i < progressCount; ++i) {
        const std::string id = buf.readString(32767);
        const std::int32_t criterionCount = buf.readVarInt();
        std::vector<std::pair<std::string, AdvancementCriterionProgress>> entries;
        entries.reserve(static_cast<std::size_t>(criterionCount));
        for (std::int32_t j = 0; j < criterionCount; ++j) {
            const std::string criterion = buf.readString(32767);
            AdvancementCriterionProgress criterionProgress;
            criterionProgress.obtained = buf.readBoolean();
            if (criterionProgress.obtained) criterionProgress.obtainedAt = buf.readLong();
            entries.emplace_back(std::move(criterion), criterionProgress);
        }
        this->progress.emplace_back(std::move(id), std::move(entries));
    }
}

void AdvancementsS2CPacket::write(PacketByteBuf& buf) const {
    buf.writeBoolean(clearCurrent);
    buf.writeVarInt(static_cast<std::int32_t>(toAdd.size()));
    for (const auto& [id, def] : toAdd) {
        buf.writeString(id, 32767);
        writeAdvancementDefinition(buf, def);
    }
    buf.writeVarInt(static_cast<std::int32_t>(toRemove.size()));
    for (const auto& id : toRemove) buf.writeString(id, 32767);
    buf.writeVarInt(static_cast<std::int32_t>(progress.size()));
    for (const auto& [id, entries] : progress) {
        buf.writeString(id, 32767);
        buf.writeVarInt(static_cast<std::int32_t>(entries.size()));
        for (const auto& [criterion, progressEntry] : entries) {
            buf.writeString(criterion, 32767);
            buf.writeBoolean(progressEntry.obtained);
            if (progressEntry.obtained) buf.writeLong(progressEntry.obtainedAt);
        }
    }
}

void SelectAdvancementTabS2CPacket::read(PacketByteBuf& buf) {
    hasTab = buf.readBoolean();
    if (hasTab) tabId = buf.readString(32767);
}

void SelectAdvancementTabS2CPacket::write(PacketByteBuf& buf) const {
    buf.writeBoolean(hasTab);
    if (hasTab) buf.writeString(tabId, 32767);
}

} // namespace network::packet::s2c::play
