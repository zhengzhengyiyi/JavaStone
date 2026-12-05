#pragma once

#include "item/Item.h"

namespace item {

// Java WritableBookItem: right-click opens the client-side
// BookEditScreen (ClientPlayerEntity.openEditBookScreen); edits come
// back through BookUpdateC2SPacket. Server-side use() just returns
// SUCCESS like Java's non-client path.
class WritableBookItem final : public Item {
public:
    explicit WritableBookItem(int id) : Item(id) {}
    ActionResult use(ItemUsageContext& context) override;
};

// Java WrittenBookItem: right-click resolves the book (marks it
// "resolved", rewrites pages through the command-source parser) and
// tells the client to open the read-only BookScreen via
// OpenWrittenBookS2CPacket — our openWrittenBook context hook carries
// that signal from use() to the network handler.
class WrittenBookItem final : public Item {
public:
    explicit WrittenBookItem(int id) : Item(id) {}
    ActionResult use(ItemUsageContext& context) override;
};

} // namespace item
