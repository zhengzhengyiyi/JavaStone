#include "network/ItemStackIO.h"
#include "network/PacketByteBuf.h"

#include <algorithm>

namespace network {

namespace {
void writeList(PacketByteBuf& buf,
               const std::vector<enchantment::Slot>& list) {
    buf.writeVarInt(static_cast<int>(list.size()));
    for (const auto& e : list) {
        buf.writeVarInt(e.id);
        buf.writeVarInt(e.level);
    }
}
void readList(PacketByteBuf& buf,
              std::vector<enchantment::Slot>& list) {
    list.clear();
    const int n = buf.readVarInt();
    list.reserve(static_cast<std::size_t>(std::max(0, std::min(n, 64))));
    for (int i = 0; i < n && i < 64; ++i) {
        enchantment::Slot e;
        e.id = buf.readVarInt();
        e.level = buf.readVarInt();
        if (e.id >= 0 && e.id < enchantment::COUNT && e.level > 0)
            list.push_back(e);
    }
}
} // namespace

void writeStackEnchants(PacketByteBuf& buf, const inventory::ItemStack& stack) {
    writeList(buf, stack.enchantments);
    writeList(buf, stack.storedEnchantments);
    // Book payload (writable_book/written_book NBT): page count + strings,
    // title, author, generation. Empty for every other item — one varint.
    buf.writeVarInt(static_cast<int>(stack.bookPages.size()));
    for (const auto& page : stack.bookPages)
        buf.writeString(page, 32767);
    buf.writeString(stack.bookTitle, 32767);
    buf.writeString(stack.bookAuthor, 32767);
    buf.writeVarInt(stack.bookGeneration);
    buf.writeString(stack.potionType, 256);
    // PotionUtil NBT: CustomPotionColor (-1 = unset, shifted +1) and the
    // CustomPotionEffects list ({id, amplifier, duration, particles}).
    buf.writeVarInt(stack.customPotionColor + 1);
    buf.writeVarInt(static_cast<int>(stack.customPotionEffects.size()));
    for (const auto& e : stack.customPotionEffects) {
        buf.writeByte(static_cast<std::uint8_t>(e.id));
        buf.writeVarInt(e.amplifier);
        buf.writeVarInt(e.durationTicks);
        buf.writeBoolean(e.showParticles);
    }
    // Firework NBT: flight level + explosion list (encoded string).
    buf.writeVarInt(stack.fireworkFlight);
    buf.writeString(inventory::encodeFireworkExplosions(stack.fireworkExplosions), 8192);
}

void readStackEnchants(PacketByteBuf& buf, inventory::ItemStack& stack) {
    readList(buf, stack.enchantments);
    readList(buf, stack.storedEnchantments);
    stack.bookPages.clear();
    const int pageCount = buf.readVarInt();
    stack.bookPages.reserve(static_cast<std::size_t>(
        std::max(0, std::min(pageCount, 128))));
    for (int i = 0; i < pageCount && i < 128; ++i)
        stack.bookPages.push_back(buf.readString(32767));
    stack.bookTitle = buf.readString(32767);
    stack.bookAuthor = buf.readString(32767);
    stack.bookGeneration = buf.readVarInt();
    stack.potionType = buf.readString(256);
    stack.customPotionColor = buf.readVarInt() - 1;
    stack.customPotionEffects.clear();
    const int potionEffectCount = std::max(0, buf.readVarInt());
    stack.customPotionEffects.reserve(
        static_cast<std::size_t>(std::min(potionEffectCount, 256)));
    for (int i = 0; i < potionEffectCount && i < 256; ++i) {
        inventory::ItemStack::CustomPotionEffect e;
        const int id = buf.readUnsignedByte();
        if (id >= 1 && id <= 32) e.id = static_cast<effect::Id>(id);
        e.amplifier = buf.readVarInt();
        e.durationTicks = buf.readVarInt();
        e.showParticles = buf.readBoolean();
        stack.customPotionEffects.push_back(e);
    }
    stack.fireworkFlight = buf.readVarInt();
    stack.fireworkExplosions = inventory::decodeFireworkExplosions(
        buf.readString(8192));
}

} // namespace network
