#include "item/ArmorItem.h"

namespace item {

ArmorItem::ArmorItem(int id, int slot, int protection, float toughness)
    : Item(id), slot_(slot), protection_(protection), toughness_(toughness) {
}

} // namespace item
