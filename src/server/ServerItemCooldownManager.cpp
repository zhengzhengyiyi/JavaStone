#include "server/ServerItemCooldownManager.h"

namespace server {

void ServerItemCooldownManager::onCooldownUpdate(int itemId,
                                                 int durationTicks) {
    entity::player::ItemCooldownManager::onCooldownUpdate(itemId, durationTicks);
    if (sendCallback_) sendCallback_(itemId, durationTicks);
}

void ServerItemCooldownManager::onCooldownUpdate(int itemId) {
    entity::player::ItemCooldownManager::onCooldownUpdate(itemId);
    if (sendCallback_) sendCallback_(itemId, 0);
}

} // namespace server
