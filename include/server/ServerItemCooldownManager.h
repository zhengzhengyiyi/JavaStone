#pragma once

#include <functional>

#include "entity/player/ItemCooldownManager.h"

namespace server {

/**
 * Java net.minecraft.server.network.ServerItemCooldownManager: forwards
 * every cooldown change to the client as CooldownUpdateS2CPacket —
 * duration in ticks on set, 0 when the entry expires or is removed.
 */
class ServerItemCooldownManager : public entity::player::ItemCooldownManager {
public:
    // send(itemId, durationTicks): durationTicks == 0 clears the overlay.
    void setSendCallback(std::function<void(int, int)> callback) {
        sendCallback_ = std::move(callback);
    }

protected:
    void onCooldownUpdate(int itemId, int durationTicks) override;
    void onCooldownUpdate(int itemId) override;

private:
    std::function<void(int, int)> sendCallback_;
};

} // namespace server
