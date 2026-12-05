#pragma once

#include "network/Packet.h"
#include "inventory/ItemStack.h"

namespace network::packet::c2s::play {

// Java BookUpdateC2SPacket: the book-edit screen sends the edited stack
// (pages/title), whether it was signed, and which hand holds the book.
class BookUpdateC2SPacket final : public Packet {
public:
    inventory::ItemStack book;
    bool signedBook = false;
    int hand = 0; // 0 = main hand, 1 = off hand

    void read(PacketByteBuf& buf) override;
    void write(PacketByteBuf& buf) const override;
    int getId() const override { return 0x88; }
};

} // namespace network::packet::c2s::play
