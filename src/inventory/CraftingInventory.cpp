#include "inventory/CraftingInventory.h"

namespace inventory {

CraftingInventory::CraftingInventory(ContentChangedHandler onContentChanged,
                                     int width, int height)
    : stacks_(static_cast<std::size_t>(width * height), ItemStack{}),
      width_(width), height_(height),
      onContentChanged_(std::move(onContentChanged)) {}

} // namespace inventory
