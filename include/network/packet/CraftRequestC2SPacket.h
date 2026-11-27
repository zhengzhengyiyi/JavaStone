#pragma once

#include "network/Packet.h"

namespace network::packet::c2s::play {

// Java CraftRequestC2SPacket (serverbound 0x18): recipe-book craft request.
class CraftRequestC2SPacket final : public Packet {
public:
    int syncId = 0;
    std::string recipeId;
    bool craftAll = false;

    int getId() const override { return 0x18; }
    void read(PacketByteBuf& buf) override;
    void write(PacketByteBuf& buf) const override;
};

// Java PickFromInventoryC2SPacket (serverbound 0x17): creative pick-block.
class PickFromInventoryC2SPacket final : public Packet {
public:
    int slot = 0;

    int getId() const override { return 0x17; }
    void read(PacketByteBuf& buf) override;
    void write(PacketByteBuf& buf) const override;
};

// Java RecipeBookDataC2SPacket (serverbound 0x1D).
class RecipeBookDataC2SPacket final : public Packet {
public:
    enum class Mode { SHOWN = 0, SETTINGS = 1 };

    Mode mode = Mode::SETTINGS;
    // SHOWN: recipe identifier shown in the recipe book.
    std::string recipeId;
    // SETTINGS: eight gui/filter booleans in Java's field order.
    bool guiOpen = false;
    bool filteringCraftable = false;
    bool furnaceGuiOpen = false;
    bool furnaceFilteringCraftable = false;
    bool blastFurnaceGuiOpen = false;
    bool blastFurnaceFilteringCraftable = false;
    bool smokerGuiOpen = false;
    bool smokerFilteringCraftable = false;

    int getId() const override { return 0x1D; }
    void read(PacketByteBuf& buf) override;
    void write(PacketByteBuf& buf) const override;
};

} // namespace network::packet::c2s::play
