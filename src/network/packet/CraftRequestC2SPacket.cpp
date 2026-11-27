#include "network/packet/CraftRequestC2SPacket.h"
#include "network/PacketByteBuf.h"

namespace network::packet::c2s::play {

void CraftRequestC2SPacket::read(PacketByteBuf& buf) {
    syncId = buf.readByte();
    recipeId = buf.readString(32767);
    craftAll = buf.readBoolean();
}

void CraftRequestC2SPacket::write(PacketByteBuf& buf) const {
    buf.writeByte(static_cast<std::int8_t>(syncId));
    buf.writeString(recipeId, 32767);
    buf.writeBoolean(craftAll);
}

void PickFromInventoryC2SPacket::read(PacketByteBuf& buf) {
    slot = buf.readVarInt();
}

void PickFromInventoryC2SPacket::write(PacketByteBuf& buf) const {
    buf.writeVarInt(slot);
}

void RecipeBookDataC2SPacket::read(PacketByteBuf& buf) {
    mode = static_cast<Mode>(buf.readVarInt());
    if (mode == Mode::SHOWN) {
        recipeId = buf.readString(32767);
    } else {
        guiOpen = buf.readBoolean();
        filteringCraftable = buf.readBoolean();
        furnaceGuiOpen = buf.readBoolean();
        furnaceFilteringCraftable = buf.readBoolean();
        blastFurnaceGuiOpen = buf.readBoolean();
        blastFurnaceFilteringCraftable = buf.readBoolean();
        smokerGuiOpen = buf.readBoolean();
        smokerFilteringCraftable = buf.readBoolean();
    }
}

void RecipeBookDataC2SPacket::write(PacketByteBuf& buf) const {
    buf.writeVarInt(static_cast<int>(mode));
    if (mode == Mode::SHOWN) {
        buf.writeString(recipeId, 32767);
    } else {
        buf.writeBoolean(guiOpen);
        buf.writeBoolean(filteringCraftable);
        buf.writeBoolean(furnaceGuiOpen);
        buf.writeBoolean(furnaceFilteringCraftable);
        buf.writeBoolean(blastFurnaceGuiOpen);
        buf.writeBoolean(blastFurnaceFilteringCraftable);
        buf.writeBoolean(smokerGuiOpen);
        buf.writeBoolean(smokerFilteringCraftable);
    }
}

} // namespace network::packet::c2s::play
