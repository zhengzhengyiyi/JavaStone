#pragma once

#include "inventory/ItemStack.h"

namespace network {

class PacketByteBuf;

// Stack extras appended after the classic stack fields
// (item, count, damage, customName[, mapId]): enchantment lists plus the
// writable/written book payload (pages, title, author, generation).
// Private-protocol extension — both ends are this binary, so the format
// just needs to round-trip.
void writeStackEnchants(PacketByteBuf& buf, const inventory::ItemStack& stack);
void readStackEnchants(PacketByteBuf& buf, inventory::ItemStack& stack);

} // namespace network
