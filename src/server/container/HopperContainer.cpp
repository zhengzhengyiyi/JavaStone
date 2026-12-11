#include "server/IntegratedServer.h"
#include "server/IntegratedServerInternal.h"
#include "network/packet/OpenChestS2CPacket.h"
#include "inventory/ItemStack.h"

#include <mutex>

using namespace ::network::packet::s2c::play;

namespace server {

// ---- Hopper containers -------------------------------------------------
//
// Java HopperBlockEntity is a 5-slot RandomizableContainerBlockEntity and
// HopperContainer is a plain GenericContainer (Registry.CONTAINER "hopper",
// id 15). Storage lives in redstoneInvs_ — the same map
// RedstoneEngine::tickHopper reads and writes — so items moved by hopper
// logic and items moved through the GUI are the same slots.

void IntegratedServer::openHopper(::world::Dimension dimension, int x, int y,
                                  int z) {
    const int dimInt = static_cast<int>(dimension);
    const auto key = std::make_tuple(dimInt, x, y, z);
    std::vector<inventory::ItemStack> snapshot;
    {
        std::lock_guard<std::mutex> lock(redstoneInvMutex_);
        auto& vec = redstoneInvs_[key];
        if (vec.size() != 5) vec.assign(5, inventory::ItemStack{});
        snapshot = vec;
        openHopperKey_ = key;
    }
    // One container at a time (Java closes the previous screen).
    {
        std::lock_guard<std::mutex> lock(chestMutex_);
        openChestKey_.reset();
    }
    {
        std::lock_guard<std::mutex> lock(furnaceMutex_);
        openFurnaceKey_.reset();
    }
    {
        std::lock_guard<std::mutex> lock(anvilMutex_);
        openAnvilKey_.reset();
    }
    {
        std::lock_guard<std::mutex> lock(brewingMutex_);
        openBrewingKey_.reset();
    }

    auto packet = std::make_shared<OpenChestS2CPacket>();
    packet->blockX = x;
    packet->blockY = y;
    packet->blockZ = z;
    packet->syncId = 1;
    packet->containerSlots = 5;
    packet->containerType = 15; // Registry.CONTAINER "hopper"
    packet->title = "Hopper";
    packet->items = snapshot;
    {
        std::lock_guard<std::mutex> lock(networkSendMutex_);
        if (networkHandler_) networkHandler_->sendPacket(packet);
    }
}

} // namespace server
