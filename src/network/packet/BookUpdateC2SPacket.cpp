#include "network/packet/BookUpdateC2SPacket.h"
#include "network/ItemStackIO.h"
#include "network/PacketByteBuf.h"

namespace network::packet::c2s::play {

void BookUpdateC2SPacket::read(PacketByteBuf& buf) {
    book.item = buf.readVarInt();
    book.count = buf.readVarInt();
    book.damage = buf.readVarInt();
    book.customName = buf.readString(32767);
    readStackEnchants(buf, book);
    signedBook = buf.readBoolean();
    hand = buf.readVarInt();
}

void BookUpdateC2SPacket::write(PacketByteBuf& buf) const {
    buf.writeVarInt(book.item);
    buf.writeVarInt(book.count);
    buf.writeVarInt(book.damage);
    buf.writeString(book.customName, 32767);
    writeStackEnchants(buf, book);
    buf.writeBoolean(signedBook);
    buf.writeVarInt(hand);
}

} // namespace network::packet::c2s::play
