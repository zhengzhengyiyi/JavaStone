// RedstoneEngine — a vanilla-inspired redstone simulation for JavaStone.
//
// Model (mirrors observed Java 1.14 behaviour, not its exact internals):
//  - Power "sources" (lever, button, plate, torch, redstone block,
//    repeater/comparator output, observer pulse, daylight detector,
//    tripwire hook) emit STRONG power to all neighbours (directional
//    emitters only toward their output face).
//  - Redstone dust stores a 0-15 level per cell, fed only by strong
//    emissions and neighbouring dust (decay 1 per cell, no vertical
//    dust-to-dust transmission). Dust emits WEAK power sideways and down.
//  - Solid blocks track weakPowered (any received signal) and
//    strongPowered (adjacent intrinsic strong source only — strong power
//    does not chain through multiple solid blocks). Powered solids emit
//    weak power to every neighbour; strongly powered solids also emit
//    strong power (this is what lets lever->block->piston work while
//    dust->block->piston does not).
//  - Receivers: most components accept strong OR weak power; pistons
//    accept strong power plus weak power coming directly from dust, but
//    NOT weak power arriving through a solid block.
//  - Delayed behaviours (repeater/comparator delay, observer pulse,
//    piston extend/retract, button hold, torch relight, TNT fuse,
//    hopper transfer) run on the engine's own scheduled-tick queue.

#include "server/redstone/RedstoneEngine.h"

#include "block/Blocks.h"
#include "block/BlockClass.h"
#include "inventory/ItemRegistry.h"
#include "server/world/ServerWorld.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <deque>
#include <set>

namespace server::redstone {

namespace {

// Six neighbour offsets, index order: -x,+x,-y,+y,-z,+z.
constexpr int kDirs[6][3] = {
    {-1,0,0},{1,0,0},{0,-1,0},{0,1,0},{0,0,-1},{0,0,1}};

std::string dirName(const std::array<int,3>& d) {
    if (d[0] < 0) return "west";
    if (d[0] > 0) return "east";
    if (d[1] < 0) return "down";
    if (d[1] > 0) return "up";
    if (d[2] < 0) return "north";
    return "south";
}
std::array<int,3> dirFromName(const std::string& name) {
    if (name == "west")  return {-1,0,0};
    if (name == "east")  return { 1,0,0};
    if (name == "down")  return {0,-1,0};
    if (name == "up")    return {0, 1,0};
    if (name == "north") return {0,0,-1};
    return {0,0,1}; // south/default
}
bool sameDir(const std::array<int,3>& a, const std::array<int,3>& b) {
    return a[0]==b[0] && a[1]==b[1] && a[2]==b[2];
}

// The four horizontal wire-connection directions.
constexpr int kHoriz[4][2] = {{0,-1},{-1,0},{0,1},{1,0}}; // north,west,south,east -> dx,dz
const char* kHorizName[4] = {"north","west","south","east"};

bool endsWith(const std::string& s, const char* suffix) {
    const std::size_t n = std::strlen(suffix);
    return s.size() >= n && s.compare(s.size()-n, n, suffix) == 0;
}
bool startsWith(const std::string& s, const char* prefix) {
    const std::size_t n = std::strlen(prefix);
    return s.size() >= n && s.compare(0, n, prefix) == 0;
}

// Parse "k=v;k=v" state keys.
std::unordered_map<std::string,std::string> parseKey(const std::string& key) {
    std::unordered_map<std::string,std::string> out;
    std::size_t start = 0;
    while (start <= key.size()) {
        const std::size_t sep = key.find(';', start);
        const std::string kv = key.substr(start, sep==std::string::npos
            ? std::string::npos : sep-start);
        const std::size_t eq = kv.find('=');
        if (eq != std::string::npos)
            out[kv.substr(0,eq)] = kv.substr(eq+1);
        if (sep == std::string::npos) break;
        start = sep + 1;
    }
    return out;
}

int propInt(const std::unordered_map<std::string,std::string>& p,
            const char* key, int fallback) {
    auto it = p.find(key);
    if (it == p.end()) return fallback;
    try { return std::stoi(it->second); } catch (...) { return fallback; }
}
bool propBool(const std::unordered_map<std::string,std::string>& p,
              const char* key) {
    auto it = p.find(key);
    return it != p.end() && it->second == "true";
}

// Blocks that can never be pushed by a piston.
bool immovableName(const std::string& n) {
    return n == "minecraft:bedrock" || n == "minecraft:obsidian" ||
           n == "minecraft:crying_obsidian" || n == "minecraft:barrier" ||
           n == "minecraft:end_portal_frame" || n == "minecraft:moving_piston" ||
           n == "minecraft:piston_head" || n == "minecraft:structure_block" ||
           n == "minecraft:jigsaw" || n == "minecraft:command_block" ||
           n == "minecraft:repeating_command_block" ||
           n == "minecraft:chain_command_block";
}

} // namespace

// ---- Pos helpers --------------------------------------------------------

Pos posAdd(Pos p, int dx, int dy, int dz) {
    return {p.x+dx, p.y+dy, p.z+dz};
}
Pos posOffset(Pos p, const std::array<int,3>& d) {
    return {p.x+d[0], p.y+d[1], p.z+d[2]};
}

// ---- DimState -----------------------------------------------------------

struct RedstoneEngine::DimState {
    int tick = 0;
    // Powered dust cells: pos -> level (only >0 stored).
    std::unordered_map<Pos,int> wire;
    // Powered solid cells: pos -> received level (only >0 stored).
    std::unordered_map<Pos,int> strongPow;
    std::unordered_map<Pos,int> weakPow;
    // Analog output level for repeaters/comparators/daylight sensors.
    std::unordered_map<Pos,int> analog;
    // Last powered flag for edge-triggered components.
    std::unordered_map<Pos,bool> poweredState;
    // Tracked component positions discovered through block changes.
    std::unordered_set<Pos> hoppers;
    std::unordered_set<Pos> daylightSensors;
    std::unordered_set<Pos> tripwireStrings;
    std::unordered_set<Pos> tripwireHooks;
    std::unordered_set<Pos> wires;
    // Repeater/comparator pending output level + due tick.
    struct Delayed { Pos pos; int level; };
    std::map<int, std::vector<Delayed>> delayedRepeater;
    std::map<int, std::vector<Delayed>> delayedComparator;
    // Generic scheduled ticks: dueTick -> entries.
    std::map<int, std::vector<std::pair<Pos,SchedType>>> sched;
    // Work queue for power recomputation.
    std::deque<Pos> pending;
    std::unordered_set<Pos> pendingSet;
    // Last computed daylight level per sensor.
    std::unordered_map<Pos,int> daylightLevel;
    // Last tripwire-hook powered state is in poweredState.
};

RedstoneEngine::DimState& RedstoneEngine::dim(::world::Dimension d) {
    const int i = static_cast<int>(d);
    if (!dims_[i]) dims_[i] = std::make_unique<DimState>();
    return *dims_[i];
}
const RedstoneEngine::DimState& RedstoneEngine::dim(::world::Dimension d) const {
    static const DimState kEmpty;
    const int i = static_cast<int>(d);
    return dims_[i] ? *dims_[i] : kEmpty;
}

RedstoneEngine::RedstoneEngine(Callbacks callbacks) : cb_(std::move(callbacks)) {}
RedstoneEngine::~RedstoneEngine() = default;

// ---- world/block access -------------------------------------------------

std::uint16_t RedstoneEngine::getBlock(::world::Dimension d, int x, int y, int z) const {
    auto* w = cb_.worldFor ? cb_.worldFor(d) : nullptr;
    if (!w) return 0;
    std::uint16_t out = 0;
    if (!w->getBlockIfLoaded(x, y, z, out)) return 0;
    return out;
}

bool RedstoneEngine::setBlock(::world::Dimension d, int x, int y, int z,
                              std::uint16_t id) {
    auto* w = cb_.worldFor ? cb_.worldFor(d) : nullptr;
    if (!w) return false;
    // Never write into unloaded chunks (setBlock would generate them).
    std::uint16_t cur = 0;
    if (!w->getBlockIfLoaded(x, y, z, cur)) return false;
    return w->setBlock(x, y, z, id);
}

std::unordered_map<std::string,std::string>
RedstoneEngine::propsOf(std::uint16_t id) const {
    return parseKey(block::Blocks::stateKeyOf(
        static_cast<block::BlockId>(id)));
}

std::string RedstoneEngine::propOf(std::uint16_t id, const std::string& key) const {
    const auto p = propsOf(id);
    auto it = p.find(key);
    return it == p.end() ? std::string() : it->second;
}

std::uint16_t RedstoneEngine::withProps(
    const std::string& name, std::uint16_t, 
    std::unordered_map<std::string,std::string> props) const {
    return static_cast<std::uint16_t>(
        block::Blocks::stateId(name, props));
}

std::unordered_map<std::string,std::string>
RedstoneEngine::defaultProps(const std::string& name) const {
    if (name == "minecraft:lever")
        return {{"face","floor"},{"facing","south"},{"powered","false"}};
    if (name == "minecraft:redstone_torch") return {{"lit","true"}};
    if (name == "minecraft:redstone_wall_torch")
        return {{"facing","north"},{"lit","true"}};
    if (name == "minecraft:redstone_lamp") return {{"lit","false"}};
    if (name == "minecraft:redstone_wire")
        return {{"power","0"},{"north","none"},{"east","none"},
                {"south","none"},{"west","none"}};
    if (name == "minecraft:repeater")
        return {{"facing","north"},{"delay","1"},{"locked","false"},
                {"powered","false"}};
    if (name == "minecraft:comparator")
        return {{"facing","north"},{"mode","compare"},{"powered","false"}};
    if (name == "minecraft:observer")
        return {{"facing","north"},{"powered","false"}};
    if (name == "minecraft:piston" || name == "minecraft:sticky_piston")
        return {{"facing","up"},{"extended","false"}};
    if (name == "minecraft:piston_head")
        return {{"facing","up"},{"short","false"},{"type","normal"}};
    if (name == "minecraft:daylight_detector") return {{"inverted","false"}};
    if (name == "minecraft:dispenser" || name == "minecraft:dropper")
        return {{"facing","down"}};
    if (name == "minecraft:hopper") return {{"facing","down"}};
    if (name == "minecraft:lectern") return {{"facing","north"}};
    if (name == "minecraft:tripwire")
        return {{"attached","false"},{"east","false"},{"north","false"},
                {"south","false"},{"west","false"}};
    if (name == "minecraft:tripwire_hook")
        return {{"attached","false"},{"facing","north"},{"powered","false"}};
    if (endsWith(name, "_pressure_plate") &&
        (name.find("weighted") != std::string::npos))
        return {{"power","0"}};
    if (endsWith(name, "_pressure_plate"))
        return {{"powered","false"}};
    if (endsWith(name, "_button"))
        return {{"face","floor"},{"facing","north"},{"powered","false"}};
    // Doors already place with full props via BlockItem? They may arrive
    // bare too — supply the complete Java default state.
    if (endsWith(name, "_door"))
        return {{"facing","north"},{"half","lower"},{"hinge","left"},
                {"open","false"},{"powered","false"}};
    return {};
}

// ---- classification -----------------------------------------------------

bool RedstoneEngine::isWireName(const std::string& n) {
    return n == "minecraft:redstone_wire";
}
bool RedstoneEngine::isSolidBlock(std::uint16_t id) {
    if (id == 0) return false;
    const auto& def = block::Blocks::fromRawId(id);
    return def.solid && !def.fluid;
}
bool RedstoneEngine::isImmovable(std::uint16_t id) {
    if (id == 0) return false;
    return immovableName(block::Blocks::fromRawId(id).name);
}
bool RedstoneEngine::isContainerName(const std::string& n) {
    return n == "minecraft:chest" || n == "minecraft:trapped_chest" ||
           n == "minecraft:furnace" || n == "minecraft:blast_furnace" ||
           n == "minecraft:smoker" || n == "minecraft:dispenser" ||
           n == "minecraft:dropper" || n == "minecraft:hopper" ||
           n == "minecraft:brewing_stand";
}

std::string RedstoneEngine::facingOf(
    const std::unordered_map<std::string,std::string>& props,
    const char* fallback) const {
    auto it = props.find("facing");
    if (it != props.end() && !it->second.empty()) return it->second;
    return fallback;
}

// ---- emission model -----------------------------------------------------

// "Intrinsic" strong emitters: non-solid components plus redstone_block.
// Used only for computing strongPowered on solid cells (prevents strong
// power from chaining through consecutive solid blocks).
int RedstoneEngine::strongEmit(::world::Dimension d, Pos p,
                               const std::array<int,3>& dirToReceiver) const {
    const std::uint16_t id = getBlock(d, p.x, p.y, p.z);
    if (id == 0) return 0;
    const auto& def = block::Blocks::fromRawId(id);
    const std::string& n = def.name;
    const auto props = propsOf(id);

    if (isWireName(n)) return 0; // dust only emits weak power

    if (def.solid && !def.fluid) {
        // Powered solid: emits its stored strong level (0 when absent).
        if (n == "minecraft:redstone_block") return 15;
        const DimState& ds = dim(d);
        auto it = ds.strongPow.find(p);
        return it == ds.strongPow.end() ? 0 : it->second;
    }

    // Non-solid components.
    if (n == "minecraft:lever" || endsWith(n, "_button") ||
        endsWith(n, "_pressure_plate")) {
        if (propBool(props, "powered")) return 15;
        if (props.count("power")) return propInt(props, "power", 0);
        return 0;
    }
    if (n == "minecraft:redstone_torch" || n == "minecraft:redstone_wall_torch")
        return propBool(props, "lit") ? 15 : 0;
    if (n == "minecraft:repeater") {
        if (!propBool(props, "powered")) return 0;
        const DimState& ds = dim(d);
        auto it = ds.analog.find(p);
        if (it == ds.analog.end()) return 15;
        const int lvl = std::max(0, it->second);
        // Output only toward the facing (output) direction.
        return sameDir(dirToReceiver, dirFromName(facingOf(props, "north")))
            ? lvl : 0;
    }
    if (n == "minecraft:comparator") {
        if (!propBool(props, "powered")) return 0;
        const DimState& ds = dim(d);
        auto it = ds.analog.find(p);
        if (it == ds.analog.end()) return 15;
        const int lvl = std::max(0, it->second);
        return sameDir(dirToReceiver, dirFromName(facingOf(props, "north")))
            ? lvl : 0;
    }
    if (n == "minecraft:observer") {
        if (!propBool(props, "powered")) return 0;
        // Emits everywhere except the sensing (facing) face.
        return sameDir(dirToReceiver, dirFromName(facingOf(props, "north")))
            ? 0 : 15;
    }
    if (n == "minecraft:daylight_detector") {
        const DimState& ds = dim(d);
        auto it = ds.analog.find(p);
        return it == ds.analog.end() ? 0 : it->second;
    }
    if (n == "minecraft:tripwire_hook")
        return propBool(props, "powered") ? 15 : 0;
    return 0;
}

int RedstoneEngine::weakEmit(::world::Dimension d, Pos p,
                             const std::array<int,3>& dirToReceiver) const {
    const std::uint16_t id = getBlock(d, p.x, p.y, p.z);
    if (id == 0) return 0;
    const auto& def = block::Blocks::fromRawId(id);
    const std::string& n = def.name;
    if (isWireName(n)) {
        // Dust emits weak power sideways and downward — never upward.
        if (dirToReceiver[1] > 0) return 0;
        const DimState& ds = dim(d);
        auto it = ds.wire.find(p);
        return it == ds.wire.end() ? 0 : it->second;
    }
    if (def.solid && !def.fluid) {
        if (n == "minecraft:redstone_block") return 15;
        const DimState& ds = dim(d);
        auto it = ds.weakPow.find(p);
        if (it != ds.weakPow.end()) return it->second;
        auto sit = ds.strongPow.find(p);
        return sit == ds.strongPow.end() ? 0 : sit->second;
    }
    return 0;
}

int RedstoneEngine::receivedSignal(::world::Dimension d, Pos n,
                                   const std::array<int,3>& dirToReceiver) const {
    return std::max(strongEmit(d, n, dirToReceiver),
                    weakEmit(d, n, dirToReceiver));
}

bool RedstoneEngine::isPowered(::world::Dimension d, Pos p,
                               bool pistonMode) const {
    bool strong = false, wireWeak = false, otherWeak = false;
    for (const auto& off : kDirs) {
        const Pos n = posAdd(p, off[0], off[1], off[2]);
        const std::array<int,3> back = {-off[0], -off[1], -off[2]};
        if (strongEmit(d, n, back) > 0) { strong = true; continue; }
        const int w = weakEmit(d, n, back);
        if (w <= 0) continue;
        const std::uint16_t nid = getBlock(d, n.x, n.y, n.z);
        if (isWireName(block::Blocks::fromRawId(nid).name)) wireWeak = true;
        else otherWeak = true;
    }
    if (pistonMode) return strong || wireWeak;
    return strong || wireWeak || otherWeak;
}

// ---- wire power ---------------------------------------------------------

int RedstoneEngine::computeWirePower(::world::Dimension d, Pos p) const {
    int best = 0;
    for (const auto& off : kDirs) {
        const Pos n = posAdd(p, off[0], off[1], off[2]);
        const std::array<int,3> back = {-off[0], -off[1], -off[2]};
        best = std::max(best, strongEmit(d, n, back));
    }
    // Horizontal dust neighbours feed at power-1 (no vertical dust links).
    for (const auto& h : kHoriz) {
        const DimState& ds = dim(d);
        auto it = ds.wire.find({p.x+h[0], p.y, p.z+h[1]});
        if (it != ds.wire.end() && it->second - 1 > best)
            best = it->second - 1;
    }
    return std::min(best, 15);
}

void RedstoneEngine::updateWire(::world::Dimension d, Pos p, int power) {
    DimState& ds = dim(d);
    if (power > 0) ds.wire[p] = power;
    else ds.wire.erase(p);
    // Rewrite the blockstate: power + connection shape.
    const std::uint16_t id = getBlock(d, p.x, p.y, p.z);
    if (id == 0) return;
    const auto& def = block::Blocks::fromRawId(id);
    if (def.name != "minecraft:redstone_wire") return;
    auto props = propsOf(id);
    auto def2 = defaultProps("minecraft:redstone_wire");
    for (auto& kv : def2) props.emplace(kv.first, kv.second);
    props["power"] = std::to_string(power);
    // Recompute connections for THIS cell.
    for (int i = 0; i < 4; ++i) {
        const int dx = kHoriz[i][0], dz = kHoriz[i][1];
        // up?
        const std::uint16_t upId = getBlock(d, p.x+dx, p.y+1, p.z+dz);
        if (upId != 0 &&
            block::Blocks::fromRawId(upId).name == "minecraft:redstone_wire") {
            props[kHorizName[i]] = "up";
            continue;
        }
        const std::uint16_t nid = getBlock(d, p.x+dx, p.y, p.z+dz);
        if (nid == 0) { props[kHorizName[i]] = "none"; continue; }
        const auto& ndef = block::Blocks::fromRawId(nid);
        if (ndef.name == "minecraft:redstone_wire") {
            props[kHorizName[i]] = "side"; continue;
        }
        bool connect = false;
        const std::string nn = ndef.name;
        if (nn == "minecraft:lever" || nn == "minecraft:redstone_block" ||
            nn == "minecraft:redstone_torch" || nn == "minecraft:redstone_wall_torch" ||
            nn == "minecraft:repeater" || nn == "minecraft:comparator" ||
            nn == "minecraft:observer" || nn == "minecraft:tripwire_hook" ||
            nn == "minecraft:daylight_detector" || nn == "minecraft:note_block" ||
            nn == "minecraft:tnt" || nn == "minecraft:jukebox" ||
            nn == "minecraft:lectern" || nn == "minecraft:scaffolding" ||
            endsWith(nn, "_button") || endsWith(nn, "_pressure_plate") ||
            nn == "minecraft:dispenser" || nn == "minecraft:dropper" ||
            nn == "minecraft:hopper" || nn == "minecraft:piston" ||
            nn == "minecraft:sticky_piston")
            connect = true;
        else if (ndef.solid && !ndef.fluid) {
            const std::string key = block::Blocks::stateKeyOf(
                static_cast<block::BlockId>(nid));
            connect = key.find("powered=true") != std::string::npos ||
                      key.find("lit=true") != std::string::npos ||
                      key.find("open=true") != std::string::npos;
            // Powered-through-block also connects (weakPowered solids).
            if (!connect) {
                DimState& ds2 = dim(d);
                if (ds2.weakPow.count({p.x+dx,p.y,p.z+dz}) ||
                    ds2.strongPow.count({p.x+dx,p.y,p.z+dz}))
                    connect = true;
            }
        }
        props[kHorizName[i]] = connect ? "side" : "none";
    }
    const std::uint16_t next = withProps("minecraft:redstone_wire", id, props);
    if (next != id) setBlock(d, p.x, p.y, p.z, next);
}

// ---- scheduling ---------------------------------------------------------

void RedstoneEngine::schedule(::world::Dimension d, Pos p, SchedType type,
                              int delayTicks) {
    DimState& ds = dim(d);
    ds.sched[ds.tick + std::max(1, delayTicks)].push_back({p, type});
}

// ---- enqueue / re-evaluation -------------------------------------------

void RedstoneEngine::enqueue(::world::Dimension d, Pos p) {
    DimState& ds = dim(d);
    if (ds.pendingSet.insert(p).second) ds.pending.push_back(p);
}

void RedstoneEngine::enqueueArea(::world::Dimension d, Pos p) {
    for (int dy = -1; dy <= 1; ++dy)
        for (int dz = -1; dz <= 1; ++dz)
            for (int dx = -1; dx <= 1; ++dx)
                enqueue(d, {p.x+dx, p.y+dy, p.z+dz});
}

void RedstoneEngine::onBlockChanged(::world::Dimension d, int x, int y, int z) {
    DimState& ds = dim(d);
    const Pos p{x,y,z};
    const std::uint16_t id = getBlock(d, x, y, z);
    const auto& def = block::Blocks::fromRawId(id);
    const std::string& n = def.name;

    // Track component positions for periodic services.
    if (n == "minecraft:hopper") ds.hoppers.insert(p);
    else if (n == "minecraft:daylight_detector") ds.daylightSensors.insert(p);
    else if (n == "minecraft:tripwire") ds.tripwireStrings.insert(p);
    else if (n == "minecraft:tripwire_hook") ds.tripwireHooks.insert(p);
    else if (isWireName(n)) ds.wires.insert(p);
    else {
        ds.hoppers.erase(p); ds.daylightSensors.erase(p);
        ds.tripwireStrings.erase(p); ds.tripwireHooks.erase(p);
        ds.wires.erase(p);
    }

    enqueueArea(d, p);

    // Observers pulse when the block they watch changes.
    for (const auto& off : kDirs) {
        const Pos np{x+off[0], y+off[1], z+off[2]};
        const std::uint16_t nid = getBlock(d, np.x, np.y, np.z);
        const auto& ndef = block::Blocks::fromRawId(nid);
        if (ndef.name != "minecraft:observer") continue;
        const auto props = propsOf(nid);
        const auto fdir = dirFromName(facingOf(props, "north"));
        // Observer watches the cell in its facing direction; pulse when
        // that cell is the one that changed.
        if (np.x + fdir[0] == x && np.y + fdir[1] == y && np.z + fdir[2] == z) {
            auto nprops = props;
            if (!propBool(nprops, "powered")) {
                nprops["powered"] = "true";
                setBlock(d, np.x, np.y, np.z,
                         withProps("minecraft:observer", nid, nprops));
                schedule(d, np, SchedType::ObserverOff, 2);
                enqueueArea(d, np);
            }
        }
    }
}

void RedstoneEngine::pressButton(::world::Dimension d, int x, int y, int z,
                                 int holdTicks) {
    const Pos p{x,y,z};
    const std::uint16_t id = getBlock(d, x, y, z);
    if (id == 0) return;
    const auto& def = block::Blocks::fromRawId(id);
    if (!endsWith(def.name, "_button")) return;
    auto props = propsOf(id);
    auto defs = defaultProps(def.name);
    for (auto& kv : defs) props.emplace(kv.first, kv.second);
    props["powered"] = "true";
    setBlock(d, x, y, z, withProps(def.name, id, props));
    schedule(d, p, SchedType::ButtonUnpower, holdTicks);
    enqueueArea(d, p);
}

void RedstoneEngine::toggleLever(::world::Dimension d, int x, int y, int z) {
    const Pos p{x,y,z};
    const std::uint16_t id = getBlock(d, x, y, z);
    if (id == 0) return;
    const auto& def = block::Blocks::fromRawId(id);
    if (def.name != "minecraft:lever") return;
    auto props = propsOf(id);
    auto defs = defaultProps(def.name);
    for (auto& kv : defs) props.emplace(kv.first, kv.second);
    props["powered"] = propBool(props, "powered") ? "false" : "true";
    setBlock(d, x, y, z, withProps(def.name, id, props));
    enqueueArea(d, p);
}

// ---- re-evaluation ------------------------------------------------------

void RedstoneEngine::reevaluate(::world::Dimension d, Pos p) {
    const std::uint16_t id = getBlock(d, p.x, p.y, p.z);
    if (id == 0) {
        // Cell became air: clear derived power state and re-evaluate
        // neighbours (a removed source/component may cut power).
        DimState& ds = dim(d);
        if (ds.wire.erase(p) || ds.strongPow.erase(p) || ds.weakPow.erase(p) ||
            ds.analog.erase(p) || ds.poweredState.erase(p))
            enqueueArea(d, p);
        return;
    }
    const auto& def = block::Blocks::fromRawId(id);
    const std::string& n = def.name;
    DimState& ds = dim(d);

    // Clear derived state that no longer matches the block type.
    if (!isWireName(n)) ds.wire.erase(p);
    if (!(def.solid && !def.fluid)) {
        ds.strongPow.erase(p);
        ds.weakPow.erase(p);
    }

    // Stateful redstone blocks placed without props get Java defaults.
    auto props = propsOf(id);
    const auto defs = defaultProps(n);
    bool missing = false;
    for (const auto& kv : defs)
        if (!props.count(kv.first)) { missing = true; break; }
    if (missing) {
        for (auto& kv : defs) props.emplace(kv.first, kv.second);
        setBlock(d, p.x, p.y, p.z, withProps(n, id, props));
        return; // re-queued via the block-change notification
    }

    if (isWireName(n)) {
        const int power = computeWirePower(d, p);
        auto wit = ds.wire.find(p);
        const int old = wit == ds.wire.end() ? 0 : wit->second;
        if (power != old) {
            updateWire(d, p, power);
            // Power change affects all neighbours (consumers, solids,
            // adjacent dust) — enqueue the 6 neighbours plus this cell's
            // wire-shape neighbourhood (3x3x1 around).
            for (const auto& off : kDirs)
                enqueue(d, posAdd(p, off[0], off[1], off[2]));
            for (int dz=-1; dz<=1; ++dz)
                for (int dx=-1; dx<=1; ++dx)
                    if (dx||dz) enqueue(d, {p.x+dx,p.y,p.z+dz});
        } else {
            // Shape may still need an update after neighbour changes.
            updateWire(d, p, power);
        }
        // Support check: dust needs a solid block below.
        const std::uint16_t below = getBlock(d, p.x, p.y-1, p.z);
        const bool supported = below != 0 && isSolidBlock(below);
        if (!supported && p.y > 0)
            schedule(d, p, SchedType::WireSupport, 1);
        return;
    }

    if (def.solid && !def.fluid) {
        // Powered-solid bookkeeping.
        int strong = 0, weak = 0;
        for (const auto& off : kDirs) {
            const Pos np = posAdd(p, off[0], off[1], off[2]);
            const std::array<int,3> back = {-off[0],-off[1],-off[2]};
            // Intrinsic strong sources only (non-solid components +
            // redstone_block) — prevents strong chains through solids.
            const std::uint16_t nid = getBlock(d, np.x, np.y, np.z);
            if (nid != 0) {
                const auto& ndef = block::Blocks::fromRawId(nid);
                if (!ndef.solid || ndef.fluid ||
                    ndef.name == "minecraft:redstone_block") {
                    strong = std::max(strong, strongEmit(d, np, back));
                }
            }
            weak = std::max(weak, receivedSignal(d, np, back));
        }
        auto& sentry = ds.strongPow;
        auto& wentry = ds.weakPow;
        const int oldS = sentry.count(p) ? sentry[p] : 0;
        const int oldW = wentry.count(p) ? wentry[p] : 0;
        if (strong != oldS || weak != oldW) {
            if (strong > 0) sentry[p] = strong; else sentry.erase(p);
            if (weak > 0) wentry[p] = weak; else wentry.erase(p);
            for (const auto& off : kDirs)
                enqueue(d, posAdd(p, off[0], off[1], off[2]));
        }
        // Doors/trapdoors/gates are solid too — still evaluate them.
    }

    applyConsumer(d, p, n, props, id);
}

void RedstoneEngine::processPending(::world::Dimension d) {
    DimState& ds = dim(d);
    int budget = 20000; // cell evaluations per tick per dimension
    while (!ds.pending.empty() && budget-- > 0) {
        const Pos p = ds.pending.front();
        ds.pending.pop_front();
        ds.pendingSet.erase(p);
        reevaluate(d, p);
    }
}

// ---- consumers ----------------------------------------------------------

void RedstoneEngine::applyDoorLike(::world::Dimension d, Pos p,
                                   std::uint16_t id, const std::string& name,
                                   bool powered) {
    DimState& ds = dim(d);
    auto it = ds.poweredState.find(p);
    const bool was = it == ds.poweredState.end() ? false : it->second;
    if (powered == was) return;
    ds.poweredState[p] = powered;

    const bool isDoor = endsWith(name, "_door");
    auto flip = [&](int x, int y, int z, std::uint16_t bid,
                    const std::string& bname) {
        auto props = propsOf(bid);
        auto defs = defaultProps(bname);
        for (auto& kv : defs) props.emplace(kv.first, kv.second);
        if (props.count("open")) props["open"] = powered ? "true" : "false";
        if (props.count("powered")) props["powered"] = powered ? "true" : "false";
        setBlock(d, x, y, z, withProps(bname, bid, props));
    };
    flip(p.x, p.y, p.z, id, name);
    if (isDoor) {
        // Flip the other half too.
        const auto props = propsOf(id);
        const std::string half = props.count("half") ? props.at("half") : "lower";
        const int oy = p.y + (half == "upper" ? -1 : 1);
        const std::uint16_t oid = getBlock(d, p.x, oy, p.z);
        if (oid != 0 &&
            block::Blocks::fromRawId(oid).name == name)
            flip(p.x, oy, p.z, oid, name);
    }
    enqueueArea(d, p);
}

void RedstoneEngine::applyRepeater(::world::Dimension d, Pos p,
                                   std::uint16_t id,
                                   const std::unordered_map<std::string,std::string>& props) {
    DimState& ds = dim(d);
    const std::string facing = facingOf(props, "north");
    const auto fdir = dirFromName(facing);
    // Input comes from behind the repeater (opposite facing).
    const Pos inPos = posOffset(p, {-fdir[0],-fdir[1],-fdir[2]});
    int level = 0;
    for (const auto& off : kDirs) {
        const Pos n = posAdd(inPos, off[0], off[1], off[2]);
        const std::array<int,3> back = {-off[0],-off[1],-off[2]};
        level = std::max(level, receivedSignal(d, n, back));
    }
    // Locking: powered on either side freezes the output.
    // Sides = the two horizontal dirs perpendicular to facing.
    bool locked = false;
    if (fdir[1] == 0) {
        const int sx = -fdir[2], sz = fdir[0]; // perpendicular horizontal
        for (const auto& s : {std::array<int,3>{sx,0,sz}, std::array<int,3>{-sx,0,-sz}}) {
            const Pos sp = posOffset(p, s);
            for (const auto& off : kDirs) {
                const Pos n = posAdd(sp, off[0], off[1], off[2]);
                const std::array<int,3> back = {-off[0],-off[1],-off[2]};
                if (receivedSignal(d, n, back) > 0) { locked = true; break; }
            }
            if (locked) break;
        }
    }
    const int delayTicks = propInt(props, "delay", 1) * 2;
    const int wantLevel = level > 0 ? std::max(1, level) : 0;
    // Only schedule on a change of desired output.
    auto ait = ds.analog.find(p);
    const int curLevel = ait == ds.analog.end() ? -1 : ait->second;
    const bool curPowered = propBool(props, "powered");
    const int wantPowered = wantLevel > 0 ? 1 : 0;
    const int curPoweredInt = curPowered ? 1 : 0;
    // Negative analog value = an output change is already scheduled.
    const bool scheduled = ait != ds.analog.end() && ait->second < 0;
    if (!locked && !scheduled && wantPowered != curPoweredInt) {
        // Rising and falling edges both delayed by `delay` redstone ticks.
        DimState& dsm = dim(d);
        dsm.delayedRepeater[ds.tick + delayTicks].push_back({p, wantLevel});
        ds.analog[p] = -wantLevel - 1; // sentinel: scheduled
    }
}

void RedstoneEngine::applyComparator(::world::Dimension d, Pos p,
                                     std::uint16_t id,
                                     const std::unordered_map<std::string,std::string>& props) {
    DimState& ds = dim(d);
    const std::string facing = facingOf(props, "north");
    const std::string mode = props.count("mode") ? props.at("mode") : "compare";
    const auto fdir = dirFromName(facing);
    const Pos front = posOffset(p, fdir);

    // Front signal: container fullness or dust/power signal at the cell
    // the comparator faces.
    int frontSignal = 0;
    const std::uint16_t fid = getBlock(d, front.x, front.y, front.z);
    if (fid != 0) {
        const auto& fdef = block::Blocks::fromRawId(fid);
        if (isContainerName(fdef.name)) {
            frontSignal = containerSignal(d, front);
        } else {
            // Powered dust / component in front contributes its signal.
            frontSignal = weakEmit(d, front, {-fdir[0],-fdir[1],-fdir[2]});
            if (frontSignal == 0)
                frontSignal = strongEmit(d, front, {-fdir[0],-fdir[1],-fdir[2]});
        }
    }
    // Side inputs (the two directions perpendicular to facing).
    int sideMax = 0;
    if (fdir[1] == 0) {
        const int sx = -fdir[2], sz = fdir[0];
        for (const auto& s : {std::array<int,3>{sx,0,sz}, std::array<int,3>{-sx,0,-sz}}) {
            const Pos sp = posOffset(p, s);
            for (const auto& off : kDirs) {
                const Pos n = posAdd(sp, off[0], off[1], off[2]);
                const std::array<int,3> back = {-off[0],-off[1],-off[2]};
                sideMax = std::max(sideMax, receivedSignal(d, n, back));
            }
        }
    }
    int out;
    if (mode == "subtract")
        out = std::max(0, frontSignal - sideMax);
    else
        out = std::max(frontSignal, sideMax);
    out = std::min(out, 15);

    const int delayTicks = propInt(props, "delay", 1) * 2;
    const bool curPowered = propBool(props, "powered");
    const bool wantPowered = out > 0;
    const auto ait = ds.analog.find(p);
    const bool scheduled = ait != ds.analog.end() && ait->second < 0;
    if (!scheduled && wantPowered != curPowered) {
        DimState& dsm = dim(d);
        dsm.delayedComparator[ds.tick + delayTicks].push_back({p, out});
        ds.analog[p] = -out - 1;
    }
}

int RedstoneEngine::containerSignal(::world::Dimension d, Pos p) const {
    if (!cb_.containerItems) return 0;
    const auto cs = cb_.containerItems(d, p.x, p.y, p.z);
    if (!cs.valid()) return 0;
    long long total = 0;
    for (int i = 0; i < cs.count; ++i)
        if (!cs.data[i].isEmpty()) total += std::min(cs.data[i].count, 64);
    if (total <= 0) return 0;
    const long long denom = static_cast<long long>(cs.count) * 64;
    int sig = static_cast<int>((total * 15 + denom - 1) / denom);
    return std::max(1, std::min(15, sig));
}

void RedstoneEngine::applyPiston(::world::Dimension d, Pos p, std::uint16_t id,
                                const std::unordered_map<std::string,std::string>& props,
                                bool powered) {
    DimState& ds = dim(d);
    const bool extended = propBool(props, "extended");
    if (powered == extended) {
        ds.poweredState[p] = powered;
        return;
    }
    // Edge detection: only schedule on an actual power transition so
    // repeated re-evaluations don't queue duplicate piston ticks.
    const bool was = ds.poweredState.count(p) ? ds.poweredState[p] : false;
    if (powered == was) return;
    ds.poweredState[p] = powered;
    schedule(d, p, powered ? SchedType::PistonExtend : SchedType::PistonRetract, 1);
}

void RedstoneEngine::applyConsumer(::world::Dimension d, Pos p,
                                   const std::string& n, 
                                   const std::unordered_map<std::string,std::string>& props,
                                   std::uint16_t id) {
    DimState& ds = dim(d);

    // Redstone torch: turns off while powered (weak counts), relights on
    // unpower after a short delay.
    if (n == "minecraft:redstone_torch" || n == "minecraft:redstone_wall_torch") {
        const bool lit = propBool(props, "lit");
        const bool powered = isPowered(d, p, false);
        if (powered && lit) {
            auto np = props; np["lit"] = "false";
            setBlock(d, p.x, p.y, p.z, withProps(n, id, np));
            schedule(d, p, SchedType::TorchReevaluate, 160);
            enqueueArea(d, p);
        } else if (!powered && !lit) {
            auto np = props; np["lit"] = "true";
            setBlock(d, p.x, p.y, p.z, withProps(n, id, np));
            enqueueArea(d, p);
        }
        return;
    }

    // Lamp.
    if (n == "minecraft:redstone_lamp") {
        const bool powered = isPowered(d, p, false);
        const bool lit = propBool(props, "lit");
        if (powered != lit) {
            auto np = props; np["lit"] = powered ? "true" : "false";
            setBlock(d, p.x, p.y, p.z, withProps(n, id, np));
        }
        return;
    }

    // Doors / trapdoors / fence gates.
    if (endsWith(n, "_door") || endsWith(n, "_trapdoor") ||
        endsWith(n, "_fence_gate")) {
        const bool powered = isPowered(d, p, false);
        applyDoorLike(d, p, id, n, powered);
        return;
    }

    // Pistons.
    if (n == "minecraft:piston" || n == "minecraft:sticky_piston") {
        const bool powered = isPowered(d, p, true);
        applyPiston(d, p, id, props, powered);
        return;
    }

    // Repeaters / comparators schedule their own outputs.
    if (n == "minecraft:repeater") { applyRepeater(d, p, id, props); return; }
    if (n == "minecraft:comparator") { applyComparator(d, p, id, props); return; }

    // Edge-triggered blocks: dispenser, dropper, note_block, tnt.
    if (n == "minecraft:dispenser" || n == "minecraft:dropper" ||
        n == "minecraft:note_block" || n == "minecraft:tnt") {
        const bool powered = isPowered(d, p, false);
        auto it = ds.poweredState.find(p);
        const bool was = it == ds.poweredState.end() ? false : it->second;
        ds.poweredState[p] = powered;
        if (powered && !was) {
            if (n == "minecraft:tnt") {
                // Prime: replace with air and schedule the fuse.
                setBlock(d, p.x, p.y, p.z, 0);
                schedule(d, p, SchedType::TntFuse, 80);
            } else if (n != "minecraft:note_block") {
                const auto f = facingOf(props, "down");
                dispense(d, p, f, n == "minecraft:dropper");
            }
        }
        return;
    }

    // Tripwire hooks are driven by the tripwire scan, not isPowered.
    if (n == "minecraft:tripwire_hook") return;

    // Daylight detectors emit a time-derived signal; handled in tick.
    if (n == "minecraft:daylight_detector") return;

    // Hoppers transfer on their own schedule.
    if (n == "minecraft:hopper") return;
}

// ---- piston mechanics ---------------------------------------------------

namespace {
struct PushCell { Pos pos; std::uint16_t id; };

// Scan the push direction from `start` for up to `max` movable blocks.
// Returns false when the chain is blocked by an immovable block; the
// cell after the last movable must be air/replaceable.
std::vector<PushCell> scanPush(RedstoneEngine& self, ::world::Dimension d,
                               Pos start, const std::array<int,3>& fdir,
                               int maxLen, bool& tailFree) {
    std::vector<PushCell> cells;
    tailFree = false;
    for (int i = 0; i < maxLen; ++i) {
        const Pos c = posOffset(start, {fdir[0]*(i+1), fdir[1]*(i+1), fdir[2]*(i+1)});
        const std::uint16_t id = self.getBlock(d, c.x, c.y, c.z);
        if (id == 0) { tailFree = true; break; }
        const auto& def = block::Blocks::fromRawId(id);
        if (def.fluid) { tailFree = true; break; } // liquids flow, don't block
        if (block::Blocks::isPlacementReplaceable(id) &&
            !def.solid) { tailFree = true; break; } // plants etc. get replaced
        if (RedstoneEngine::isImmovable(id)) return {};
        cells.push_back({c, id});
    }
    // After the loop the next cell must be free for the last block.
    if (!tailFree && cells.size() < static_cast<std::size_t>(maxLen)) {
        const Pos c = posOffset(start, {fdir[0]*static_cast<int>(cells.size()+1),
                                        fdir[1]*static_cast<int>(cells.size()+1),
                                        fdir[2]*static_cast<int>(cells.size()+1)});
        const std::uint16_t id = self.getBlock(d, c.x, c.y, c.z);
        tailFree = id == 0 || block::Blocks::isPlacementReplaceable(id);
    }
    return cells;
}
} // namespace

void RedstoneEngine::doPistonExtend(::world::Dimension d, Pos p,
                                    const std::string& facing, bool sticky) {
    const auto fdir = dirFromName(facing);
    const std::uint16_t id = getBlock(d, p.x, p.y, p.z);
    const auto& def = block::Blocks::fromRawId(id);
    if (def.name != "minecraft:piston" && def.name != "minecraft:sticky_piston")
        return;
    auto props = propsOf(id);
    if (propBool(props, "extended")) return;
    if (!isPowered(d, p, true)) return; // lost power before the tick

    const Pos headPos = posOffset(p, fdir);
    bool tailFree = false;
    auto cells = scanPush(*this, d, p, fdir, 12, tailFree);
    if (!tailFree) return; // blocked — piston stays retracted (Java)

    // Move blocks farthest-first so nothing is overwritten early.
    for (auto it = cells.rbegin(); it != cells.rend(); ++it) {
        const Pos dst = posOffset(it->pos, fdir);
        // Relocate container data (chests keep their items when pushed).
        if (cb_.moveContainerData)
            cb_.moveContainerData(d, it->pos.x, it->pos.y, it->pos.z,
                                  dst.x, dst.y, dst.z);
        setBlock(d, dst.x, dst.y, dst.z, it->id);
        setBlock(d, it->pos.x, it->pos.y, it->pos.z, 0);
    }
    // Piston base -> extended; head block at the cell in front.
    auto nprops = props;
    nprops["extended"] = "true";
    setBlock(d, p.x, p.y, p.z, withProps(def.name, id, nprops));
    auto hprops = defaultProps("minecraft:piston_head");
    hprops["facing"] = facing;
    hprops["type"] = sticky ? "sticky" : "normal";
    hprops["short"] = cells.size() >= 12 ? "false" : "true";
    setBlock(d, headPos.x, headPos.y, headPos.z,
             withProps("minecraft:piston_head", 0, hprops));
    enqueueArea(d, p);
    enqueueArea(d, headPos);
}

void RedstoneEngine::doPistonRetract(::world::Dimension d, Pos p,
                                     const std::string& facing, bool sticky) {
    const auto fdir = dirFromName(facing);
    const std::uint16_t id = getBlock(d, p.x, p.y, p.z);
    const auto& def = block::Blocks::fromRawId(id);
    if (def.name != "minecraft:piston" && def.name != "minecraft:sticky_piston")
        return;
    auto props = propsOf(id);
    if (!propBool(props, "extended")) return;
    if (isPowered(d, p, true)) return; // re-powered — stay extended

    const Pos headPos = posOffset(p, fdir);
    const std::uint16_t hid = getBlock(d, headPos.x, headPos.y, headPos.z);
    if (hid != 0 &&
        block::Blocks::fromRawId(hid).name == "minecraft:piston_head")
        setBlock(d, headPos.x, headPos.y, headPos.z, 0);

    // Pull pushed blocks back: contiguous movable chain starting one
    // cell beyond the head.
    std::vector<PushCell> cells;
    for (int i = 0; i < 12; ++i) {
        const Pos c = posOffset(p, {fdir[0]*(i+2), fdir[1]*(i+2), fdir[2]*(i+2)});
        const std::uint16_t bid = getBlock(d, c.x, c.y, c.z);
        if (bid == 0) break;
        const auto& bdef = block::Blocks::fromRawId(bid);
        if (bdef.fluid || isImmovable(bid)) break;
        if (!bdef.solid && block::Blocks::isPlacementReplaceable(bid)) break;
        cells.push_back({c, bid});
    }
    // Move farthest-first back toward the piston.
    for (auto it = cells.rbegin(); it != cells.rend(); ++it) {
        const Pos dst = posAdd(it->pos, -fdir[0], -fdir[1], -fdir[2]);
        if (cb_.moveContainerData)
            cb_.moveContainerData(d, it->pos.x, it->pos.y, it->pos.z,
                                  dst.x, dst.y, dst.z);
        setBlock(d, dst.x, dst.y, dst.z, it->id);
        setBlock(d, it->pos.x, it->pos.y, it->pos.z, 0);
    }
    // Sticky piston with nothing pushed pulls the block touching the
    // slime face (one cell beyond where the head was).
    if (sticky && cells.empty()) {
        const Pos pullFrom = posOffset(p, {fdir[0]*2, fdir[1]*2, fdir[2]*2});
        const Pos pullTo = posOffset(p, fdir);
        const std::uint16_t bid = getBlock(d, pullFrom.x, pullFrom.y, pullFrom.z);
        const std::uint16_t tid = getBlock(d, pullTo.x, pullTo.y, pullTo.z);
        if (bid != 0 && (tid == 0 || block::Blocks::isPlacementReplaceable(tid)) &&
            !isImmovable(bid)) {
            const auto& bdef = block::Blocks::fromRawId(bid);
            if (!bdef.fluid) {
                if (cb_.moveContainerData)
                    cb_.moveContainerData(d, pullFrom.x, pullFrom.y, pullFrom.z,
                                          pullTo.x, pullTo.y, pullTo.z);
                setBlock(d, pullTo.x, pullTo.y, pullTo.z, bid);
                setBlock(d, pullFrom.x, pullFrom.y, pullFrom.z, 0);
            }
        }
    }
    auto nprops = props;
    nprops["extended"] = "false";
    setBlock(d, p.x, p.y, p.z, withProps(def.name, id, nprops));
    enqueueArea(d, p);
    enqueueArea(d, headPos);
}

// ---- dispensing ---------------------------------------------------------

void RedstoneEngine::dispense(::world::Dimension d, Pos p,
                              const std::string& facing, bool dropper) {
    if (!cb_.containerItems || !cb_.spawnItemDrop) return;
    const auto cs = cb_.containerItems(d, p.x, p.y, p.z);
    if (!cs.valid()) return;
    // Find the first occupied slot.
    int slot = -1;
    for (int i = 0; i < cs.count; ++i)
        if (!cs.data[i].isEmpty()) { slot = i; break; }
    if (slot < 0) return;
    inventory::ItemStack stack = cs.data[slot];
    const auto* idef = inventory::ItemRegistry::byId(stack.item);
    const std::string iname = idef ? idef->identifier : "";
    const auto fdir = dirFromName(facing);
    const double ex = p.x + 0.5 + fdir[0] * 0.7;
    const double ey = p.y + 0.5 + fdir[1] * 0.7;
    const double ez = p.z + 0.5 + fdir[2] * 0.7;
    const double vx = fdir[0] * 0.3, vy = fdir[1] * 0.3 + 0.2, vz = fdir[2] * 0.3;

    auto consumeOne = [&]() {
        if (stack.count > 1) { stack.count -= 1; cs.data[slot] = stack; }
        else cs.data[slot] = inventory::ItemStack();
    };
    auto dropItem = [&]() {
        consumeOne();
        cb_.spawnItemDrop(d, ex, ey, ez,
                          inventory::itemStackWithCount(stack, 1), vx, vy, vz);
    };

    const Pos target = posOffset(p, fdir);
    if (!dropper) {
        // Dispenser behaviours (Java DispenserBlock).
        if (iname == "minecraft:water_bucket") {
            consumeOne();
            const std::uint16_t wid = static_cast<std::uint16_t>(
                block::Blocks::getId("minecraft:water"));
            setBlock(d, target.x, target.y, target.z, wid);
            // Bucket empties.
            const auto* empty = inventory::ItemRegistry::byIdentifier("minecraft:bucket");
            if (empty) cs.data[slot] = inventory::ItemStack(empty->id, 1);
            return;
        }
        if (iname == "minecraft:lava_bucket") {
            consumeOne();
            const std::uint16_t lid = static_cast<std::uint16_t>(
                block::Blocks::getId("minecraft:lava"));
            setBlock(d, target.x, target.y, target.z, lid);
            const auto* empty = inventory::ItemRegistry::byIdentifier("minecraft:bucket");
            if (empty) cs.data[slot] = inventory::ItemStack(empty->id, 1);
            return;
        }
        if (iname == "minecraft:flint_and_steel") {
            consumeOne();
            if (cb_.igniteFire) cb_.igniteFire(d, target.x, target.y, target.z);
            return;
        }
        if (iname == "minecraft:fire_charge") {
            consumeOne();
            if (cb_.igniteFire) cb_.igniteFire(d, target.x, target.y, target.z);
            return;
        }
        // Spawn eggs: "minecraft:cow_spawn_egg" -> mob "cow".
        if (endsWith(iname, "_spawn_egg")) {
            consumeOne();
            const std::string mob = iname.substr(
                std::string("minecraft:").size(),
                iname.size() - std::string("minecraft:").size() - 10);
            if (cb_.spawnAnimal)
                cb_.spawnAnimal(d, "minecraft:" + mob, ex, ey, ez);
            return;
        }
    }
    dropItem();
}

// ---- scheduled ticks ----------------------------------------------------

void RedstoneEngine::runScheduled(::world::Dimension d) {
    DimState& ds = dim(d);
    auto it = ds.sched.begin();
    while (it != ds.sched.end() && it->first <= ds.tick) {
        auto entries = std::move(it->second);
        ds.sched.erase(it++);
        for (const auto& [pos, type] : entries) {
            switch (type) {
            case SchedType::ButtonUnpower: {
                const std::uint16_t id = getBlock(d, pos.x, pos.y, pos.z);
                const auto& def = block::Blocks::fromRawId(id);
                if (endsWith(def.name, "_button")) {
                    auto props = propsOf(id);
                    auto defs = defaultProps(def.name);
                    for (auto& kv : defs) props[kv.first] = kv.second;
                    props["powered"] = "false";
                    setBlock(d, pos.x, pos.y, pos.z,
                             withProps(def.name, id, props));
                    enqueueArea(d, pos);
                }
                break;
            }
            case SchedType::TorchReevaluate: {
                const std::uint16_t id = getBlock(d, pos.x, pos.y, pos.z);
                const auto& def = block::Blocks::fromRawId(id);
                if (def.name == "minecraft:redstone_torch" ||
                    def.name == "minecraft:redstone_wall_torch") {
                    const bool powered = isPowered(d, pos, false);
                    auto props = propsOf(id);
                    if (powered && propBool(props, "lit")) {
                        props["lit"] = "false";
                        setBlock(d, pos.x, pos.y, pos.z,
                                 withProps(def.name, id, props));
                        enqueueArea(d, pos);
                    } else if (!powered && !propBool(props, "lit")) {
                        props["lit"] = "true";
                        setBlock(d, pos.x, pos.y, pos.z,
                                 withProps(def.name, id, props));
                        enqueueArea(d, pos);
                    }
                }
                break;
            }
            case SchedType::ObserverOff: {
                const std::uint16_t id = getBlock(d, pos.x, pos.y, pos.z);
                const auto& def = block::Blocks::fromRawId(id);
                if (def.name == "minecraft:observer") {
                    auto props = propsOf(id);
                    props["powered"] = "false";
                    setBlock(d, pos.x, pos.y, pos.z,
                             withProps(def.name, id, props));
                    enqueueArea(d, pos);
                }
                break;
            }
            case SchedType::PistonExtend: {
                const std::uint16_t id = getBlock(d, pos.x, pos.y, pos.z);
                const auto& def = block::Blocks::fromRawId(id);
                if (def.name == "minecraft:piston" ||
                    def.name == "minecraft:sticky_piston") {
                    auto props = propsOf(id);
                    const bool sticky = def.name == "minecraft:sticky_piston";
                    doPistonExtend(d, pos, facingOf(props, "up"), sticky);
                }
                break;
            }
            case SchedType::PistonRetract: {
                const std::uint16_t id = getBlock(d, pos.x, pos.y, pos.z);
                const auto& def = block::Blocks::fromRawId(id);
                if (def.name == "minecraft:piston" ||
                    def.name == "minecraft:sticky_piston") {
                    auto props = propsOf(id);
                    const bool sticky = def.name == "minecraft:sticky_piston";
                    doPistonRetract(d, pos, facingOf(props, "up"), sticky);
                }
                break;
            }
            case SchedType::TntFuse:
                detonateTnt(d, pos);
                break;
            case SchedType::WireSupport:
                checkWireSupport(d, pos);
                break;
            case SchedType::HopperTransfer:
                tickHopper(d, pos);
                break;
            case SchedType::RepeaterOutput:
            case SchedType::ComparatorOutput: break; // handled via delayed* maps
            }
        }
    }
    // Delayed repeater outputs.
    auto rit = ds.delayedRepeater.begin();
    while (rit != ds.delayedRepeater.end() && rit->first <= ds.tick) {
        auto entries = std::move(rit->second);
        ds.delayedRepeater.erase(rit++);
        for (const auto& e : entries) {
            const std::uint16_t id = getBlock(d, e.pos.x, e.pos.y, e.pos.z);
            const auto& def = block::Blocks::fromRawId(id);
            if (def.name != "minecraft:repeater") continue;
            auto props = propsOf(id);
            const bool locked = propBool(props, "locked");
            if (locked) continue;
            // Re-verify the input still wants this output.
            props["powered"] = e.level > 0 ? "true" : "false";
            ds.analog[e.pos] = e.level > 0 ? e.level : 0;
            if (e.level <= 0) ds.analog.erase(e.pos);
            setBlock(d, e.pos.x, e.pos.y, e.pos.z,
                     withProps("minecraft:repeater", id, props));
            enqueueArea(d, e.pos);
        }
    }
    auto cit = ds.delayedComparator.begin();
    while (cit != ds.delayedComparator.end() && cit->first <= ds.tick) {
        auto entries = std::move(cit->second);
        ds.delayedComparator.erase(cit++);
        for (const auto& e : entries) {
            const std::uint16_t id = getBlock(d, e.pos.x, e.pos.y, e.pos.z);
            const auto& def = block::Blocks::fromRawId(id);
            if (def.name != "minecraft:comparator") continue;
            auto props = propsOf(id);
            props["powered"] = e.level > 0 ? "true" : "false";
            if (e.level > 0) ds.analog[e.pos] = e.level;
            else ds.analog.erase(e.pos);
            setBlock(d, e.pos.x, e.pos.y, e.pos.z,
                     withProps("minecraft:comparator", id, props));
            enqueueArea(d, e.pos);
        }
    }
}

void RedstoneEngine::detonateTnt(::world::Dimension d, Pos p) {
    // TNT was already replaced by air when primed; explode at its spot.
    if (cb_.explodeAt)
        cb_.explodeAt(d, p.x + 0.5, p.y + 0.5, p.z + 0.5, 4.0f);
}

void RedstoneEngine::checkWireSupport(::world::Dimension d, Pos p) {
    const std::uint16_t id = getBlock(d, p.x, p.y, p.z);
    if (id == 0 || !isWireName(block::Blocks::fromRawId(id).name)) return;
    const std::uint16_t below = getBlock(d, p.x, p.y-1, p.z);
    const bool supported = below != 0 && isSolidBlock(below);
    if (!supported) {
        if (cb_.breakBlockWithLoot) cb_.breakBlockWithLoot(d, p.x, p.y, p.z);
        else setBlock(d, p.x, p.y, p.z, 0);
        enqueueArea(d, p);
    }
}

// ---- periodic services --------------------------------------------------

void RedstoneEngine::tickDaylight(::world::Dimension d) {
    if (!cb_.overworldTimeTicks) return;
    DimState& ds = dim(d);
    if (ds.daylightSensors.empty()) return;
    const int64_t t = cb_.overworldTimeTicks() % 24000;
    // Sun elevation: 1 at noon (6000), 0 at midnight/sunrise/sunset.
    const double ang = (static_cast<double>(t) - 6000.0) / 24000.0 * 6.283185307179586;
    const double elev = std::cos(ang);
    const int day = static_cast<int>(std::lround(15.0 * std::max(0.0, elev)));
    std::vector<Pos> changed;
    for (const Pos& p : ds.daylightSensors) {
        const std::uint16_t id = getBlock(d, p.x, p.y, p.z);
        const auto& def = block::Blocks::fromRawId(id);
        if (def.name != "minecraft:daylight_detector") continue;
        const auto props = propsOf(id);
        const bool inv = propBool(props, "inverted");
        const int level = inv ? 15 - day : day;
        auto it = ds.daylightLevel.find(p);
        if (it == ds.daylightLevel.end() || it->second != level) {
            ds.daylightLevel[p] = level;
            if (level > 0) ds.analog[p] = level; else ds.analog.erase(p);
            changed.push_back(p);
        }
    }
    for (const Pos& p : changed) enqueueArea(d, p);
}

void RedstoneEngine::tickTripwires(::world::Dimension d) {
    if (!cb_.entitiesInBox) return;
    DimState& ds = dim(d);
    if (ds.tripwireStrings.empty() && ds.tripwireHooks.empty()) return;

    // Find active strings: any entity intersecting the cell.
    std::unordered_set<Pos> active;
    for (const Pos& p : ds.tripwireStrings) {
        const auto ents = cb_.entitiesInBox(d,
            p.x - 0.6, p.y - 1.0, p.z - 0.6,
            p.x + 1.6, p.y + 1.0, p.z + 1.6);
        for (const auto& e : ents) {
            if (std::floor(e[0]) == p.x && std::floor(e[2]) == p.z &&
                e[1] >= p.y - 1.0 && e[1] <= p.y + 1.0) {
                active.insert(p);
                break;
            }
        }
    }
    // Hooks: powered while a string in their line is active.
    for (const Pos& p : ds.tripwireHooks) {
        const std::uint16_t id = getBlock(d, p.x, p.y, p.z);
        const auto& def = block::Blocks::fromRawId(id);
        if (def.name != "minecraft:tripwire_hook") continue;
        auto props = propsOf(id);
        auto defs = defaultProps(def.name);
        for (auto& kv : defs) props[kv.first] = kv.second;
        const auto fdir = dirFromName(facingOf(props, "north"));
        bool anyString = false, hookActive = false;
        for (int i = 1; i <= 42; ++i) {
            const Pos c = posOffset(p, {fdir[0]*i, 0, fdir[2]*i});
            const std::uint16_t cid = getBlock(d, c.x, c.y, c.z);
            const auto& cdef = block::Blocks::fromRawId(cid);
            if (cdef.name == "minecraft:tripwire") {
                anyString = true;
                if (active.count(c)) hookActive = true;
            } else break;
        }
        // Also check the opposite direction for two-sided strings.
        for (int i = 1; i <= 42 && !anyString; ++i) {
            const Pos c = posOffset(p, {-fdir[0]*i, 0, -fdir[2]*i});
            const std::uint16_t cid = getBlock(d, c.x, c.y, c.z);
            if (block::Blocks::fromRawId(cid).name == "minecraft:tripwire") {
                anyString = true;
                if (active.count(c)) hookActive = true;
            } else break;
        }
        const std::string wantAttached = anyString ? "true" : "false";
        const std::string wantPowered = hookActive ? "true" : "false";
        if (props["attached"] != wantAttached || props["powered"] != wantPowered) {
            props["attached"] = wantAttached;
            props["powered"] = wantPowered;
            setBlock(d, p.x, p.y, p.z, withProps(def.name, id, props));
            enqueueArea(d, p);
        }
    }
}

void RedstoneEngine::tickHopper(::world::Dimension d, Pos p) {
    // Move up to one stack per call: pull from the container above (or a
    // dropped item), then push into the container it faces.
    DimState& ds = dim(d);
    const std::uint16_t id = getBlock(d, p.x, p.y, p.z);
    const auto& def = block::Blocks::fromRawId(id);
    if (def.name != "minecraft:hopper") return;
    const auto cs = cb_.containerItems ? cb_.containerItems(d, p.x, p.y, p.z)
                                     : Callbacks::ContainerSlots{};
    if (!cs.valid()) return;
    const auto props = propsOf(id);
    const auto fdir = dirFromName(facingOf(props, "down"));
    const Pos outPos = posOffset(p, fdir);
    const auto outCs = cb_.containerItems
        ? cb_.containerItems(d, outPos.x, outPos.y, outPos.z)
        : Callbacks::ContainerSlots{};
    bool changed = false;

    // 1) Suck a dropped item from above.
    if (cb_.takeDroppedItem) {
        inventory::ItemStack got = cb_.takeDroppedItem(d,
            p.x + 0.1, p.y + 1.0, p.z + 0.1, p.x + 0.9, p.y + 2.0, p.z + 0.9);
        if (!got.isEmpty()) {
            for (int i = 0; i < cs.count; ++i) {
                auto& s = cs.data[i];
                if (s.isEmpty()) { s = got; got = inventory::ItemStack(); changed = true; break; }
                if (inventory::itemStackDataEqual(s, got) &&
                    s.count + got.count <= s.getMaxCount()) {
                    s.count += got.count;
                    got = inventory::ItemStack();
                    changed = true;
                    break;
                }
            }
            if (!got.isEmpty() && cb_.spawnItemDrop)
                cb_.spawnItemDrop(d, p.x + 0.5, p.y + 1.5, p.z + 0.5, got,
                                  0, 0.1, 0);
        }
    }
    // 2) Pull one item from the container directly above.
    {
        const auto above = cb_.containerItems
            ? cb_.containerItems(d, p.x, p.y + 1, p.z)
            : Callbacks::ContainerSlots{};
        if (above.valid()) {
            for (int si = 0; si < above.count; ++si) {
                auto& s = above.data[si];
                if (s.isEmpty()) continue;
                // Find a hopper slot that can take one of this stack.
                int dst = -1;
                for (int i = 0; i < cs.count; ++i) {
                    const auto& h = cs.data[i];
                    if (h.isEmpty() ||
                        (inventory::itemStackDataEqual(h, s) &&
                         h.count < h.getMaxCount())) { dst = i; break; }
                }
                if (dst < 0) break; // hopper full — leave source untouched
                auto& h = cs.data[dst];
                if (h.isEmpty()) h = inventory::itemStackWithCount(s, 1);
                else h.count += 1;
                if (s.count > 1) s.count -= 1;
                else s = inventory::ItemStack();
                changed = true;
                break; // one stack per transfer
            }
        }
    }
    // 3) Push one item toward the facing container.
    if (outCs.valid()) {
        for (int hi = 0; hi < cs.count; ++hi) {
            auto& h = cs.data[hi];
            if (h.isEmpty()) continue;
            bool placed = false;
            for (int oi = 0; oi < outCs.count; ++oi) {
                auto& o = outCs.data[oi];
                if (o.isEmpty()) {
                    o = inventory::itemStackWithCount(h, 1);
                    placed = true; break;
                }
                if (inventory::itemStackDataEqual(o, h) &&
                    o.count < o.getMaxCount()) { o.count += 1; placed = true; break; }
            }
            if (placed) {
                if (h.count > 1) h.count -= 1;
                else h = inventory::ItemStack();
                changed = true;
            }
            break; // one stack per transfer
        }
    }
    if (changed && cb_.containerChanged)
        cb_.containerChanged(d, p.x, p.y, p.z);
    (void)ds;
}

// ---- public periodic tick ------------------------------------------------

void RedstoneEngine::tick() {
    for (int i = 0; i < 3; ++i) {
        if (!dims_[i]) continue;
        auto* w = cb_.worldFor ? cb_.worldFor(static_cast<::world::Dimension>(i)) : nullptr;
        if (!w) continue;
        DimState& ds = *dims_[i];
        ++ds.tick;
        runScheduled(static_cast<::world::Dimension>(i));
        // Repeater/comparator delayed outputs use the same tick counter.
        processPending(static_cast<::world::Dimension>(i));
        if (ds.tick % 5 == 0) tickTripwires(static_cast<::world::Dimension>(i));
        tickDaylight(static_cast<::world::Dimension>(i));
        if (ds.tick % 8 == 0) {
            // Hopper transfers: snapshot positions first (set may mutate).
            std::vector<Pos> hs(ds.hoppers.begin(), ds.hoppers.end());
            for (const Pos& p : hs)
                tickHopper(static_cast<::world::Dimension>(i), p);
        }
    }
}

int RedstoneEngine::wirePowerAt(::world::Dimension dim, int x, int y, int z) const {
    const DimState& ds = this->dim(dim);
    auto it = ds.wire.find({x,y,z});
    return it == ds.wire.end() ? 0 : it->second;
}

} // namespace server::redstone
