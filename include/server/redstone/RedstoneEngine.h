#pragma once

#include <cstdint>
#include <functional>
#include <memory>
#include <unordered_map>
#include <unordered_set>
#include <map>
#include <vector>
#include <array>

#include "inventory/ItemStack.h"
#include "world/Dimension.h"

namespace server::world { class ServerWorld; }

namespace server::redstone {

// Integer block position used as the engine's map key.
struct Pos {
    int x = 0, y = 0, z = 0;
    bool operator==(const Pos& o) const {
        return x == o.x && y == o.y && z == o.z;
    }
};
struct PosHash {
    std::size_t operator()(const Pos& p) const {
        std::uint64_t h = static_cast<std::uint32_t>(p.x) * 0x9E3779B97F4A7C15ull;
        h ^= (static_cast<std::uint32_t>(p.y) + 0x9E3779B9u) * 0xBF58476D1CE4E5B9ull;
        h ^= (static_cast<std::uint32_t>(p.z) + 0x94D049BBu) * 0x94D049BB133111EBull;
        h ^= h >> 29;
        return static_cast<std::size_t>(h);
    }
};

Pos posAdd(Pos p, int dx, int dy, int dz);
Pos posOffset(Pos p, const std::array<int,3>& d);

} // namespace server::redstone

namespace std {
template<> struct hash<server::redstone::Pos> {
    std::size_t operator()(const server::redstone::Pos& p) const {
        return server::redstone::PosHash{}(p);
    }
};
} // namespace std

namespace server::redstone {

// Callbacks the engine needs from IntegratedServer. Everything is
// dimension-aware; the engine never touches player inventory directly.
struct Callbacks {
    // World access for one dimension (may be null -> skip that dim).
    std::function<server::world::ServerWorld*(::world::Dimension)> worldFor;
    // Read a block without generating chunks; false when unloaded.
    // (Implemented via ServerWorld::getBlockIfLoaded.)
    // Write a block; client sync rides the world's pendingBlockChanges
    // drain, so no extra notify is needed.
    // Overworld time-of-day in ticks (daylight detectors).
    std::function<int64_t()> overworldTimeTicks;
    // Container inventory access for hoppers/dispensers/comparators.
    // Returns {nullptr,0} when the position holds no known container.
    // `data` points at `count` contiguous ItemStack slots (chest=27,
    // furnace=3, dispenser/dropper/hopper=their storage vector).
    struct ContainerSlots {
        inventory::ItemStack* data = nullptr;
        int count = 0;
        bool valid() const { return data != nullptr && count > 0; }
    };
    std::function<ContainerSlots(::world::Dimension, int, int, int)>
        containerItems;
    // Move a container's stored data when a piston pushes it.
    std::function<void(::world::Dimension, int, int, int,
                       int, int, int)> moveContainerData;
    // Spawn a dropped item entity (dispenser drops, hopper excess).
    std::function<void(::world::Dimension, double, double, double,
                       const inventory::ItemStack&, double, double, double)>
        spawnItemDrop;
    // Remove and return one dropped item inside the box, or empty.
    std::function<inventory::ItemStack(
        ::world::Dimension, double, double, double,
        double, double, double)> takeDroppedItem;
    // Entity positions (players + animals) inside the box — tripwires.
    std::function<std::vector<std::array<double,3>>(
        ::world::Dimension, double, double, double,
        double, double, double)> entitiesInBox;
    // Break a block with loot drop (unsupported redstone dust pops off).
    std::function<void(::world::Dimension, int, int, int)> breakBlockWithLoot;
    // Ignite a fire block at pos if possible (flint & steel dispense).
    std::function<void(::world::Dimension, int, int, int)> igniteFire;
    // Spawn a passive animal by registry name (spawn-egg dispense).
    std::function<void(::world::Dimension, const std::string&,
                       double, double, double)> spawnAnimal;
    // Detonate an explosion (primed TNT).
    std::function<void(::world::Dimension, double, double, double, float)> explodeAt;
    // Fired when a hopper (or other redstoneInvs_ container) actually
    // moved an item, so the server can push live slot updates to an
    // open GUI. Args are the container block's position.
    std::function<void(::world::Dimension, int, int, int)> containerChanged;
};

// Scheduled block-tick kinds the engine queues per position.
enum class SchedType : std::uint8_t {
    ButtonUnpower = 1,   // button powered -> false
    RepeaterOutput,      // apply delayed repeater output
    ComparatorOutput,    // apply delayed comparator output
    TorchReevaluate,     // redstone torch burnout re-check
    ObserverOff,         // end the observer pulse
    PistonExtend,        // apply piston extension
    PistonRetract,       // apply piston retraction
    TntFuse,             // detonate primed TNT
    WireSupport,         // redstone dust lost its support
    HopperTransfer,      // periodic hopper item move
};

class RedstoneEngine {
public:
    explicit RedstoneEngine(Callbacks callbacks);
    ~RedstoneEngine();

    // ServerWorld notifies every authoritative block write here.
    void onBlockChanged(::world::Dimension dim, int x, int y, int z);

    // Gameplay events that are not plain block writes.
    void pressButton(::world::Dimension dim, int x, int y, int z, int holdTicks);
    void toggleLever(::world::Dimension dim, int x, int y, int z);

    // Advance one game tick (call once per 50 ms server iteration).
    void tick();

    // Query helpers used by IntegratedServer (e.g. /fill safety).
    int wirePowerAt(::world::Dimension dim, int x, int y, int z) const;

    // Public world accessors (also used by internal free helpers).
    std::uint16_t getBlock(::world::Dimension d, int x, int y, int z) const;
    static bool isImmovable(std::uint16_t id);

private:
    struct DimState;
    DimState& dim(::world::Dimension d);
    const DimState& dim(::world::Dimension d) const;

    // ---- block-state helpers -----------------------------------------
    bool setBlock(::world::Dimension d, int x, int y, int z, std::uint16_t id);
    std::unordered_map<std::string,std::string> propsOf(std::uint16_t id) const;
    std::string propOf(std::uint16_t id, const std::string& key) const;
    std::uint16_t withProps(const std::string& name, std::uint16_t baseId,
                            std::unordered_map<std::string,std::string> props) const;
    // Full default prop set for a stateful redstone block (missing keys
    // filled so the client always sees a complete blockstate).
    std::unordered_map<std::string,std::string> defaultProps(
        const std::string& name) const;

    // ---- power model --------------------------------------------------
    // Strong emission (0-15) from cell p toward receiver at p+dir.
    int strongEmit(::world::Dimension d, Pos p,
                   const std::array<int,3>& dirToReceiver) const;
    // Weak emission (0-15); dirToReceiver as above.
    int weakEmit(::world::Dimension d, Pos p,
                 const std::array<int,3>& dirToReceiver) const;
    // Signal a receiver at p reads from neighbor n (dir n->p).
    int receivedSignal(::world::Dimension d, Pos n,
                       const std::array<int,3>& dirToReceiver) const;
    // Whether receiver at p is powered. pistonMode excludes weak power
    // arriving through solid blocks (Java piston strong-power rule) but
    // still counts powered dust directly adjacent.
    bool isPowered(::world::Dimension d, Pos p, bool pistonMode) const;
    // Recompute a wire cell's power level (0-15).
    int computeWirePower(::world::Dimension d, Pos p) const;
    // Recompute + store a wire cell's state (power + connection shape).
    void updateWire(::world::Dimension d, Pos p, int power);

    // ---- per-cell re-evaluation ---------------------------------------
    void reevaluate(::world::Dimension d, Pos p);
    void enqueue(::world::Dimension d, Pos p);
    void enqueueArea(::world::Dimension d, Pos p);
    void processPending(::world::Dimension d);

    // ---- component behaviors ------------------------------------------
    void applyConsumer(::world::Dimension d, Pos p, const std::string& name,
                       const std::unordered_map<std::string,std::string>& props,
                       std::uint16_t id);
    void applyDoorLike(::world::Dimension d, Pos p, std::uint16_t id,
                       const std::string& name, bool powered);
    void applyRepeater(::world::Dimension d, Pos p, std::uint16_t id,
                       const std::unordered_map<std::string,std::string>& props);
    void applyComparator(::world::Dimension d, Pos p, std::uint16_t id,
                         const std::unordered_map<std::string,std::string>& props);
    void applyPiston(::world::Dimension d, Pos p, std::uint16_t id,
                     const std::unordered_map<std::string,std::string>& props,
                     bool powered);
    void doPistonExtend(::world::Dimension d, Pos p, const std::string& facing,
                        bool sticky);
    void doPistonRetract(::world::Dimension d, Pos p, const std::string& facing,
                         bool sticky);
    void dispense(::world::Dimension d, Pos p, const std::string& facing,
                  bool dropper);
    void detonateTnt(::world::Dimension d, Pos p);
    void tickHopper(::world::Dimension d, Pos p);
    void tickDaylight(::world::Dimension d);
    void tickTripwires(::world::Dimension d);
    void checkWireSupport(::world::Dimension d, Pos p);

    // ---- scheduled ticks ----------------------------------------------
    void schedule(::world::Dimension d, Pos p, SchedType type, int delayTicks);
    void runScheduled(::world::Dimension d);

    // ---- classification helpers ---------------------------------------
    static bool isWireName(const std::string& n);
    static bool isSolidBlock(std::uint16_t id);
    static bool isContainerName(const std::string& n);
    int containerSignal(::world::Dimension d, Pos p) const;
    std::string facingOf(const std::unordered_map<std::string,std::string>& props,
                         const char* fallback) const;

    Callbacks cb_;
    std::array<std::unique_ptr<DimState>, 3> dims_;
};

} // namespace server::redstone
