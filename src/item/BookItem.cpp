#include "item/BookItem.h"

namespace item {

ActionResult WritableBookItem::use(ItemUsageContext& /*context*/) {
    // Java: TypedActionResult(SUCCESS, stack). The screen itself opens
    // client-side in ClientPlayerEntity.openEditBookScreen — the client
    // intercepts the held writable_book before sending interactItem.
    return ActionResult::SUCCESS;
}

ActionResult WrittenBookItem::use(ItemUsageContext& context) {
    // Java WrittenBookItem.use -> player.openEditBookScreen ->
    // ServerPlayerEntity.openEditBookScreen: WrittenBookItem.resolve()
    // (resolved flag + page re-serialization — our pages are already
    // stored as JSON from handleBookUpdate, so resolve is a no-op) then
    // OpenWrittenBookS2CPacket(hand).
    if (context.openWrittenBook) context.openWrittenBook();
    return ActionResult::SUCCESS;
}

} // namespace item
