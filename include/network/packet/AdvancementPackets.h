#pragma once

#include "network/Packet.h"
#include "inventory/ItemStack.h"

#include <cstdint>
#include <string>
#include <utility>
#include <vector>

namespace network::packet::s2c::play {

// Display block of a Java AdvancementDisplay as carried by
// ClientboundUpdateAdvancementsPacket. titleJson/descriptionJson are raw
// JSON text components; icon is already resolved to an internal ItemStack.
struct AdvancementDisplayData {
    std::string titleJson;
    std::string descriptionJson;
    inventory::ItemStack icon;
    std::int32_t frame = 0;          // Java AdvancementFrame: 0 task, 1 challenge, 2 goal
    bool hasBackground = false;      // flags bit0
    bool showToast = false;          // flags bit1
    bool hidden = false;             // flags bit2
    std::string background;          // "namespace:path" texture id
    float x = 0.0f;
    float y = 0.0f;
};

// One entry of the packet's advancement mapping (Java Advancement.Task).
// criteria are names only — 1.14.4 does not serialize their conditions.
struct AdvancementDefinition {
    std::string parentId;            // empty = root advancement
    bool hasDisplay = false;
    AdvancementDisplayData display;
    std::vector<std::string> criteria;
    std::vector<std::vector<std::string>> requirements;
};

struct AdvancementCriterionProgress {
    bool obtained = false;
    std::int64_t obtainedAt = 0;     // epoch millis when obtained
};

// Java ClientboundUpdateAdvancementsPacket (1.14.4 id 0x57).
class AdvancementsS2CPacket final : public Packet {
public:
    bool clearCurrent = false;
    std::vector<std::pair<std::string, AdvancementDefinition>> toAdd;
    std::vector<std::string> toRemove;
    // advancement id -> per-criterion progress updates
    std::vector<std::pair<std::string,
                          std::vector<std::pair<std::string, AdvancementCriterionProgress>>>> progress;

    void read(PacketByteBuf& buf) override;
    void write(PacketByteBuf& buf) const override;
    int getId() const override { return 0x57; }
};

// Java ClientboundSelectAdvancementTabPacket (1.14.4 id 0x3C): server picks
// which advancement tab the screen should show (hasTab=false clears it).
class SelectAdvancementTabS2CPacket final : public Packet {
public:
    bool hasTab = false;
    std::string tabId;

    void read(PacketByteBuf& buf) override;
    void write(PacketByteBuf& buf) const override;
    int getId() const override { return 0x3C; }
};

} // namespace network::packet::s2c::play
