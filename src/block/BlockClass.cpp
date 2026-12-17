#include "block/BlockClass.h"

#include <algorithm>
#include <cstring>
#include <map>

namespace block {

namespace {

const std::vector<std::string> kCardinals = {"north", "east", "south", "west"};
const std::vector<std::string> kFacings = {"north", "south", "east", "west"};
const std::vector<std::string> kAxes = {"x", "y", "z"};
const std::vector<std::string> kBooleans = {"true", "false"};

std::vector<std::string> rangeStrings(int lo, int hi) {
    std::vector<std::string> out;
    for (int i = lo; i <= hi; ++i) out.push_back(std::to_string(i));
    return out;
}

// ---- Static property tables (one per class) ----

const auto kStairsProps = [] {
    std::vector<std::pair<std::string, std::vector<std::string>>> p;
    p.emplace_back("facing", kFacings);
    p.emplace_back("half", std::vector<std::string>{"top", "bottom"});
    p.emplace_back("shape",
                   std::vector<std::string>{"straight", "inner_left", "inner_right",
                                            "outer_left", "outer_right"});
    return p;
}();

const auto kSlabProps = [] {
    std::vector<std::pair<std::string, std::vector<std::string>>> p;
    p.emplace_back("type", std::vector<std::string>{"top", "bottom", "double"});
    return p;
}();

const auto kPillarProps = [] {
    std::vector<std::pair<std::string, std::vector<std::string>>> p;
    p.emplace_back("axis", kAxes);
    return p;
}();

// Java NetherPortalBlock.AXIS = Properties.HORIZONTAL_AXIS — x|z only,
// never y (the portal plane is always vertical).
const auto kPortalProps = [] {
    std::vector<std::pair<std::string, std::vector<std::string>>> p;
    p.emplace_back("axis", std::vector<std::string>{"x", "z"});
    return p;
}();

const auto kHorizontalProps = [] {
    std::vector<std::pair<std::string, std::vector<std::string>>> p;
    p.emplace_back("facing", kFacings);
    return p;
}();

const auto kDoorProps = [] {
    auto p = kHorizontalProps;
    // Java DoorBlock: HALF=lower/upper, plus HINGE/OPEN/POWERED.
    p.emplace_back("half", std::vector<std::string>{"lower", "upper"});
    p.emplace_back("hinge", std::vector<std::string>{"left", "right"});
    p.emplace_back("open", kBooleans);
    p.emplace_back("powered", kBooleans);
    return p;
}();

const auto kTrapdoorProps = [] {
    auto p = kHorizontalProps;
    p.emplace_back("half", std::vector<std::string>{"top", "bottom"});
    p.emplace_back("open", kBooleans);
    return p;
}();

const auto kFenceGateProps = [] {
    auto p = kHorizontalProps;
    p.emplace_back("in_wall", kBooleans);
    p.emplace_back("open", kBooleans);
    return p;
}();

const auto kWallProps = [] {
    std::vector<std::pair<std::string, std::vector<std::string>>> p;
    p.emplace_back("up", kBooleans);
    for (const auto& d : kCardinals)
        p.emplace_back(d, kBooleans);
    return p;
}();

const auto kPaneProps = [] {
    std::vector<std::pair<std::string, std::vector<std::string>>> p;
    for (const auto& d : kCardinals)
        p.emplace_back(d, kBooleans);
    p.emplace_back("waterlogged", kBooleans);
    return p;
}();

// Java MushroomBlock: ConnectingBlock's six face booleans — walls lack
// "down", so mushrooms need their own table or the bottom face's
// multipart clauses can never match.
const auto kMushroomProps = [] {
    std::vector<std::pair<std::string, std::vector<std::string>>> p;
    p.emplace_back("up", kBooleans);
    p.emplace_back("down", kBooleans);
    for (const auto& d : kCardinals)
        p.emplace_back(d, kBooleans);
    return p;
}();

const auto kButtonProps = [] {
    std::vector<std::pair<std::string, std::vector<std::string>>> p;
    // Java AbstractButtonBlock FACE: floor|wall|ceiling for every button.
    p.emplace_back("face",
                   std::vector<std::string>{"floor", "wall", "ceiling"});
    p.emplace_back("facing", kFacings);
    p.emplace_back("powered", kBooleans);
    return p;
}();

const auto kPressurePlateProps = [] {
    std::vector<std::pair<std::string, std::vector<std::string>>> p;
    p.emplace_back("powered", kBooleans);
    return p;
}();

// Java BedBlock: FACING (horizontal) + PART = head|foot + OCCUPIED.
const auto kBedProps = [] {
    auto p = kHorizontalProps;
    p.emplace_back("occupied", kBooleans);
    p.emplace_back("part", std::vector<std::string>{"head", "foot"});
    return p;
}();

const auto kSnowProps = [] {
    std::vector<std::pair<std::string, std::vector<std::string>>> p;
    p.emplace_back("layers", rangeStrings(1, 8));
    return p;
}();

const auto kTallPlantProps = [] {
    std::vector<std::pair<std::string, std::vector<std::string>>> p;
    p.emplace_back("half", std::vector<std::string>{"lower", "upper"});
    return p;
}();

const auto kEndPortalFrameProps = [] {
    std::vector<std::pair<std::string, std::vector<std::string>>> p;
    p.emplace_back("eye", kBooleans);
    p.emplace_back("facing", kFacings);
    return p;
}();

// Java: monster_spawner — our "mob" state picks which entity the
// spawner logic summons (Java stores this in block-entity NBT instead).
const auto kSpawnerProps = [] {
    std::vector<std::pair<std::string, std::vector<std::string>>> p;
    p.emplace_back("mob",
                   std::vector<std::string>{
                       "silverfish", "zombie_pigman", "blaze", "enderman",
                       "zombie", "skeleton", "spider"});
    return p;
}();

// ---- Redstone component property tables ---------------------------------

const auto kLeverProps = [] {
    std::vector<std::pair<std::string, std::vector<std::string>>> p;
    p.emplace_back("face",
                   std::vector<std::string>{"floor", "wall", "ceiling"});
    p.emplace_back("facing", kFacings);
    p.emplace_back("powered", kBooleans);
    return p;
}();

const auto kWeightedPlateProps = [] {
    std::vector<std::pair<std::string, std::vector<std::string>>> p;
    p.emplace_back("power", rangeStrings(0, 15));
    return p;
}();

const auto kWireProps = [] {
    std::vector<std::pair<std::string, std::vector<std::string>>> p;
    const std::vector<std::string> kConn = {"none", "side", "up"};
    p.emplace_back("east", kConn);
    p.emplace_back("north", kConn);
    p.emplace_back("south", kConn);
    p.emplace_back("west", kConn);
    p.emplace_back("power", rangeStrings(0, 15));
    return p;
}();

// Facing for blocks that can point vertically too (pistons, dispensers,
// hoppers, observers) — Java DirectionProperty.all().
const auto kAllDirections = [] {
    return std::vector<std::string>{"north", "south", "east", "west",
                                    "up", "down"};
}();
const auto kAllFacingProps = [] {
    std::vector<std::pair<std::string, std::vector<std::string>>> p;
    p.emplace_back("facing", kAllDirections);
    return p;
}();

const auto kRepeaterProps = [] {
    auto p = kHorizontalProps;
    p.emplace_back("delay", std::vector<std::string>{"1", "2", "3", "4"});
    p.emplace_back("locked", kBooleans);
    p.emplace_back("powered", kBooleans);
    return p;
}();

const auto kComparatorProps = [] {
    auto p = kHorizontalProps;
    p.emplace_back("mode", std::vector<std::string>{"compare", "subtract"});
    p.emplace_back("powered", kBooleans);
    return p;
}();

const auto kObserverProps = [] {
    auto p = kAllFacingProps;
    p.emplace_back("powered", kBooleans);
    return p;
}();

const auto kPistonProps = [] {
    auto p = kAllFacingProps;
    p.emplace_back("extended", kBooleans);
    return p;
}();

const auto kPistonHeadProps = [] {
    auto p = kAllFacingProps;
    p.emplace_back("short", kBooleans);
    p.emplace_back("type", std::vector<std::string>{"normal", "sticky"});
    return p;
}();

// FacingBlock (dispenser/dropper/hopper) shares the six-direction facing.
const auto kFacingBlockProps = [] {
    return kAllFacingProps;
}();

const auto kRespawnAnchorProps = [] {
    std::vector<std::pair<std::string, std::vector<std::string>>> p;
    p.emplace_back("charges", std::vector<std::string>{"0", "1", "2", "3", "4"});
    return p;
}();

const auto kLitProps = [] {
    std::vector<std::pair<std::string, std::vector<std::string>>> p;
    p.emplace_back("lit", kBooleans);
    return p;
}();

const auto kWallTorchLitProps = [] {
    auto p = kHorizontalProps;
    p.emplace_back("lit", kBooleans);
    return p;
}();

const auto kDaylightProps = [] {
    std::vector<std::pair<std::string, std::vector<std::string>>> p;
    p.emplace_back("inverted", kBooleans);
    return p;
}();

const auto kTripwireProps = [] {
    std::vector<std::pair<std::string, std::vector<std::string>>> p;
    p.emplace_back("attached", kBooleans);
    for (const char* d : {"east", "north", "south", "west"})
        p.emplace_back(d, kBooleans);
    return p;
}();

const auto kTripwireHookProps = [] {
    auto p = kHorizontalProps;
    p.emplace_back("attached", kBooleans);
    p.emplace_back("powered", kBooleans);
    return p;
}();

const auto kFluidProps = [] {
    std::vector<std::pair<std::string, std::vector<std::string>>> p;
    p.emplace_back("level", rangeStrings(0, 15));
    p.emplace_back("falling", kBooleans);
    return p;
}();

const auto kRailProps = [] {
    std::vector<std::pair<std::string, std::vector<std::string>>> p;
    p.emplace_back("shape",
                   std::vector<std::string>{
                       "north_south", "east_west",
                       "ascending_east", "ascending_west",
                       "ascending_north", "ascending_south",
                       "south_east", "south_west",
                       "north_east", "north_west"});
    return p;
}();

const auto kFireProps = [] {
    std::vector<std::pair<std::string, std::vector<std::string>>> p;
    for (const char* d : {"north", "east", "south", "west", "up"})
        p.emplace_back(d, kBooleans);
    return p;
}();

bool nameEndsWith(const std::string& name, const char* suffix) {
    const std::size_t n = std::strlen(suffix);
    return name.size() >= n && name.compare(name.size() - n, n, suffix) == 0;
}

// Matches Java-style "prefix_" names ("oak_" style), not bare prefixes.
bool nameStartsWith(const std::string& name, const char* prefix) {
    const std::size_t n = std::strlen(prefix);
    return name.size() > n && name.compare(0, n, prefix) == 0 && name[n] == '_';
}

class DefaultBlockClass : public BlockClass {};

} // namespace

// ---- BlockClass --------------------------------------------------------

const std::vector<std::pair<std::string, std::vector<std::string>>>
BlockClass::g_none;

std::string BlockClass::stateKey(const Properties& props) const {
    if (properties().empty() || props.empty()) return {};
    return makeKey(props);
}

std::string BlockClass::makeKey(const Properties& props) const {
    // Keep only properties this class defines, then emit sorted "k=v;k=v".
    std::map<std::string, std::string> kept;
    for (const auto& [name, values] : properties()) {
        auto it = props.find(name);
        if (it == props.end()) continue;
        if (std::find(values.begin(), values.end(), it->second) == values.end())
            continue; // invalid value -> treat as absent
        kept[name] = it->second;
    }
    if (kept.empty()) return {};
    std::string key;
    for (const auto& [k, v] : kept) {
        if (!key.empty()) key += ';';
        key += k;
        key += '=';
        key += v;
    }
    return key;
}

// ---- Leaf property tables ----------------------------------------------

#define PROPS_TABLE(cls, table) \
    const std::vector<std::pair<std::string, std::vector<std::string>>>& \
    cls::properties() const { return table; }

PROPS_TABLE(HorizontalBlock, kHorizontalProps)
PROPS_TABLE(StairsBlock, kStairsProps)
PROPS_TABLE(SlabBlock, kSlabProps)
PROPS_TABLE(PillarBlock, kPillarProps)
PROPS_TABLE(DoorBlock, kDoorProps)
PROPS_TABLE(TrapdoorBlock, kTrapdoorProps)
PROPS_TABLE(FenceGateBlock, kFenceGateProps)
PROPS_TABLE(WallBlock, kWallProps)
PROPS_TABLE(MushroomBlock, kMushroomProps)
PROPS_TABLE(PaneBlock, kPaneProps)
PROPS_TABLE(SnowLayerBlock, kSnowProps)
PROPS_TABLE(TallPlantBlock, kTallPlantProps)
PROPS_TABLE(FluidBlock, kFluidProps)
PROPS_TABLE(RailBlock, kRailProps)
PROPS_TABLE(EndPortalFrameBlock, kEndPortalFrameProps)
PROPS_TABLE(ButtonBlock, kButtonProps)
PROPS_TABLE(PressurePlateBlock, kPressurePlateProps)
PROPS_TABLE(SpawnerBlock, kSpawnerProps)
PROPS_TABLE(BedBlock, kBedProps)
PROPS_TABLE(LeverBlock, kLeverProps)
PROPS_TABLE(WeightedPressurePlateBlock, kWeightedPlateProps)
PROPS_TABLE(WireBlock, kWireProps)
PROPS_TABLE(RepeaterBlock, kRepeaterProps)
PROPS_TABLE(ComparatorBlock, kComparatorProps)
PROPS_TABLE(ObserverBlock, kObserverProps)
PROPS_TABLE(PistonBlock, kPistonProps)
PROPS_TABLE(PistonHeadBlock, kPistonHeadProps)
PROPS_TABLE(RedstoneTorchBlock, kLitProps)
PROPS_TABLE(RedstoneWallTorchBlock, kWallTorchLitProps)
PROPS_TABLE(RespawnAnchorBlock, kRespawnAnchorProps)
PROPS_TABLE(LitBlock, kLitProps)
PROPS_TABLE(DaylightDetectorBlock, kDaylightProps)
PROPS_TABLE(TripwireBlock, kTripwireProps)
PROPS_TABLE(TripwireHookBlock, kTripwireHookProps)
PROPS_TABLE(FacingBlock, kFacingBlockProps)

#undef PROPS_TABLE

// ---- Rotation (Java BlockState.rotate) ----------------------------------

namespace {

// Cardinal order matching StructureTemplate::place()'s clockwise rotation:
// one +90 step maps north -> east -> south -> west.
std::string rotateDirName(const std::string& dir, int turns) {
    static const char* kDirs[] = {"north", "east", "south", "west"};
    for (int i = 0; i < 4; ++i) {
        if (dir == kDirs[i]) return kDirs[(i + turns) & 3];
    }
    return dir; // up/down and unknown values pass through
}

Properties rotateFacing(const Properties& props, int turns) {
    Properties out = props;
    auto it = out.find("facing");
    if (it != out.end()) it->second = rotateDirName(it->second, turns);
    return out;
}

// Rotates the four horizontal connection properties (walls, fences, panes).
Properties rotateConnections(const Properties& props, int turns) {
    Properties out = props;
    static const char* kDirs[] = {"north", "east", "south", "west"};
    for (const char* d : kDirs) {
        const std::string from = d;
        const std::string to = rotateDirName(from, turns);
        auto it = props.find(from);
        if (it != props.end()) out[to] = it->second;
    }
    return out;
}

} // namespace

Properties HorizontalBlock::rotate(const Properties& props, int quarterTurns) const {
    return rotateFacing(props, quarterTurns & 3);
}

Properties StairsBlock::rotate(const Properties& props, int quarterTurns) const {
    // Java StairsBlock.rotate() only rotates FACING; SHAPE is a
    // placement/mirror property and is left untouched.
    return rotateFacing(props, quarterTurns & 3);
}

Properties EndPortalFrameBlock::rotate(const Properties& props, int quarterTurns) const {
    Properties out = rotateFacing(props, quarterTurns & 3);
    return out;
}

Properties PillarBlock::rotate(const Properties& props, int quarterTurns) const {
    Properties out = props;
    auto it = out.find("axis");
    if (it != out.end() && (quarterTurns & 1) != 0) {
        if (it->second == "x") it->second = "z";
        else if (it->second == "z") it->second = "x";
    }
    return out;
}

Properties WallBlock::rotate(const Properties& props, int quarterTurns) const {
    return rotateConnections(props, quarterTurns & 3);
}

Properties PaneBlock::rotate(const Properties& props, int quarterTurns) const {
    return rotateConnections(props, quarterTurns & 3);
}

// Redstone classes: facing rotates like HorizontalBlock; wire rotates its
// four connection props like walls.
Properties LeverBlock::rotate(const Properties& props, int quarterTurns) const {
    return rotateFacing(props, quarterTurns & 3);
}
Properties WireBlock::rotate(const Properties& props, int quarterTurns) const {
    return rotateConnections(props, quarterTurns & 3);
}
Properties RepeaterBlock::rotate(const Properties& props, int quarterTurns) const {
    return rotateFacing(props, quarterTurns & 3);
}
Properties ComparatorBlock::rotate(const Properties& props, int quarterTurns) const {
    return rotateFacing(props, quarterTurns & 3);
}
Properties ObserverBlock::rotate(const Properties& props, int quarterTurns) const {
    return rotateFacing(props, quarterTurns & 3);
}
Properties PistonBlock::rotate(const Properties& props, int quarterTurns) const {
    return rotateFacing(props, quarterTurns & 3);
}
Properties PistonHeadBlock::rotate(const Properties& props, int quarterTurns) const {
    return rotateFacing(props, quarterTurns & 3);
}
Properties RedstoneWallTorchBlock::rotate(const Properties& props, int quarterTurns) const {
    return rotateFacing(props, quarterTurns & 3);
}
Properties TripwireBlock::rotate(const Properties& props, int quarterTurns) const {
    return rotateConnections(props, quarterTurns & 3);
}
Properties TripwireHookBlock::rotate(const Properties& props, int quarterTurns) const {
    return rotateFacing(props, quarterTurns & 3);
}
Properties FacingBlock::rotate(const Properties& props, int quarterTurns) const {
    return rotateFacing(props, quarterTurns & 3);
}

// ---- Trait defaults (Java AbstractBlock.Settings analog) ---------------

namespace {

BlockTraits nonSolid() {
    BlockTraits t;
    t.opaqueCube = false;
    return t;
}

} // namespace

BlockTraits HorizontalBlock::traits() const { return nonSolid(); }
BlockTraits MushroomBlock::traits() const { return {}; }
BlockTraits WallBlock::traits() const { return nonSolid(); }
BlockTraits PaneBlock::traits() const { return nonSolid(); }
BlockTraits RailBlock::traits() const { return nonSolid(); }
BlockTraits SnowLayerBlock::traits() const { return nonSolid(); }
BlockTraits CrossPlantBlock::traits() const { return nonSolid(); }
BlockTraits TallPlantBlock::traits() const { return nonSolid(); }
BlockTraits DecorBlock::traits() const { return nonSolid(); }
BlockTraits LeverBlock::traits() const { return nonSolid(); }
BlockTraits WeightedPressurePlateBlock::traits() const { return nonSolid(); }
BlockTraits WireBlock::traits() const { return nonSolid(); }
BlockTraits RepeaterBlock::traits() const { return nonSolid(); }
BlockTraits ComparatorBlock::traits() const { return nonSolid(); }
BlockTraits ObserverBlock::traits() const { return nonSolid(); }
BlockTraits RedstoneTorchBlock::traits() const { return nonSolid(); }
BlockTraits RedstoneWallTorchBlock::traits() const { return nonSolid(); }
BlockTraits TripwireBlock::traits() const { return nonSolid(); }
BlockTraits TripwireHookBlock::traits() const { return nonSolid(); }
BlockTraits ButtonBlock::traits() const { return nonSolid(); }
BlockTraits PressurePlateBlock::traits() const { return nonSolid(); }
BlockTraits TorchBlock::traits() const { return nonSolid(); }

const std::vector<std::pair<std::string, std::vector<std::string>>>&
FireBlock::properties() const { return kFireProps; }
BlockTraits FireBlock::traits() const { return nonSolid(); }

const std::vector<std::pair<std::string, std::vector<std::string>>>&
PortalBlock::properties() const { return kPortalProps; }
BlockTraits PortalBlock::traits() const { return nonSolid(); }

BlockTraits EndPortalFrameBlock::traits() const { return nonSolid(); }

BlockTraits FluidBlock::traits() const {
    BlockTraits t = nonSolid();
    t.fluid = true;
    return t;
}

// ---- Factory ------------------------------------------------------------

namespace {

const BlockClass& pick(const std::string& shortName) {
    static const DefaultBlockClass kDefault; // stateless
    static const HorizontalBlock kHorizontal;
    static const StairsBlock kStairs;
    static const SlabBlock kSlab;
    static const PillarBlock kPillar;
    static const DoorBlock kDoor;
    static const TrapdoorBlock kTrapdoor;
    static const FenceGateBlock kFenceGate;
    static const WallBlock kWall;
    static const FenceBlock kFence;
    static const MushroomBlock kMushroom;
    static const PaneBlock kPane;
    static const SnowLayerBlock kSnow;
    static const FluidBlock kFluid;
    static const RailBlock kRail;
    static const FireBlock kFire;
    static const PortalBlock kPortal;
    static const EndPortalFrameBlock kEndPortalFrame;
    static const CrossPlantBlock kCrossPlant;
    static const TallPlantBlock kTallPlant;
    static const DecorBlock kDecor;
    static const ButtonBlock kButton;
    static const PressurePlateBlock kPressurePlate;
    static const TorchBlock kTorch;
    static const BedBlock kBed;
    static const SpawnerBlock kSpawner;
    static const LeverBlock kLever;
    static const WeightedPressurePlateBlock kWeightedPlate;
    static const WireBlock kWire;
    static const RepeaterBlock kRepeater;
    static const ComparatorBlock kComparator;
    static const ObserverBlock kObserver;
    static const PistonBlock kPiston;
    static const PistonHeadBlock kPistonHead;
    static const RedstoneTorchBlock kTorchLit;
    static const RedstoneWallTorchBlock kWallTorchLit;
    static const LitBlock kLit;
    static const DaylightDetectorBlock kDaylight;
    static const TripwireBlock kTripwire;
    static const TripwireHookBlock kTripwireHook;
    static const FacingBlock kFacingBlock;

    // Air variants must never be solid/occluding — the default class would
    // mark them opaqueCube, which made every face adjacent to cave_air
    // (stronghold interiors) get culled as if against a full cube.
    if (shortName == "cave_air" || shortName == "void_air") return kDecor;
    // Java MushroomBlock (Material.WOOD): six exposure booleans drive the
    // multipart blockstate; must win over the "_stem" pillar rule and the
    // "brown_mushroom"/"red_mushroom" plant prefixes below.
    if (shortName == "brown_mushroom_block" || shortName == "red_mushroom_block" ||
        shortName == "mushroom_stem")
        return kMushroom;
    if (shortName == "snow") return kSnow;

    // ---- Redstone components (must precede the generic torch/plate/door
    // suffix rules below) ----------------------------------------------
    if (shortName == "lever") return kLever;
    if (shortName == "light_weighted_pressure_plate" ||
        shortName == "heavy_weighted_pressure_plate") return kWeightedPlate;
    if (shortName == "redstone_wire") return kWire;
    if (shortName == "repeater") return kRepeater;
    if (shortName == "comparator") return kComparator;
    if (shortName == "observer") return kObserver;
    if (shortName == "piston" || shortName == "sticky_piston") return kPiston;
    if (shortName == "piston_head") return kPistonHead;
    if (shortName == "redstone_torch") return kTorchLit;
    if (shortName == "redstone_wall_torch") return kWallTorchLit;
    if (shortName == "redstone_lamp") return kLit;
    if (shortName == "respawn_anchor") {
        static const RespawnAnchorBlock kRespawnAnchor;
        return kRespawnAnchor;
    }
    if (shortName == "daylight_detector") return kDaylight;
    if (shortName == "tripwire") return kTripwire;
    if (shortName == "tripwire_hook") return kTripwireHook;
    if (shortName == "dispenser" || shortName == "dropper" ||
        shortName == "hopper") return kFacingBlock;
    if (shortName == "lectern") return kHorizontal;

    if (shortName == "rail" || nameEndsWith(shortName, "_rail")) return kRail;
    if (shortName == "wall_torch" || nameEndsWith(shortName, "_wall_torch"))
        return kHorizontal;
    if (shortName == "torch" || shortName == "redstone_torch" ||
        nameEndsWith(shortName, "_torch"))
        return kTorch;
    if (shortName == "water" || shortName == "lava" ||
        shortName == "flowing_water" || shortName == "flowing_lava" ||
        shortName == "bubble_column")
        return kFluid;
    if (shortName == "fire") return kFire;
    if (shortName == "nether_portal" || shortName == "end_portal" ||
        shortName == "end_gateway")
        return kPortal;
    if (shortName == "end_portal_frame") return kEndPortalFrame;
    if (nameEndsWith(shortName, "_stairs") || shortName == "stairs")
        return kStairs;
    if (nameEndsWith(shortName, "_slab")) return kSlab;
    if (nameEndsWith(shortName, "_door")) return kDoor;
    if (nameEndsWith(shortName, "_trapdoor")) return kTrapdoor;
    if (nameEndsWith(shortName, "_fence_gate")) return kFenceGate;
    if (nameEndsWith(shortName, "_fence")) return kFence;
    if (nameEndsWith(shortName, "_wall")) return kWall;
    if (nameEndsWith(shortName, "_pane") ||
        nameEndsWith(shortName, "_bars")) return kPane;
    if (nameEndsWith(shortName, "_log") || nameEndsWith(shortName, "_stem") ||
        nameEndsWith(shortName, "_hyphae") || nameEndsWith(shortName, "_wood") ||
        shortName == "basalt" || shortName == "quartz_block")
        return kPillar;

    // Two-block-tall plants (Java TallPlantBlock/DoublePlantBlock): their
    // blockstates key models off "half"=lower/upper.
    static const char* kTallPlantNames[] = {
        "tall_grass", "large_fern", "sunflower", "lilac", "rose_bush", "peony"};
    for (const char* p : kTallPlantNames) {
        if (shortName == p) return kTallPlant;
    }

    // Cross-shaped plants (Java: PlantBlock/TallPlantBlock family).
    static const char* kPlantPrefixes[] = {
        "seagrass", "tall_seagrass", "kelp", "kelp_plant", "grass", "fern",
        "dead_bush", "dandelion", "poppy", "blue_orchid", "allium",
        "azure_bluet", "tulip", "oxeye_daisy", "cornflower", "wither_rose",
        "lily_of_the_valley", "sapling", "flower", "sunflower", "peony",
        "vine", "cobweb", "sweet_berry_bush", "torchflower", "pitcher_plant",
        "bamboo", "sugar_cane", "cactus", "brown_mushroom", "red_mushroom",
        "crimson_fungus", "warped_fungus", "nether_sprouts", "hanging_roots",
        "spore_blossom", "small_dripleaf", "big_dripleaf", "pink_petals"};
    for (const char* p : kPlantPrefixes) {
        if (shortName == p || nameStartsWith(shortName, p)) {
            // "grass_block"/"grass_path" are solid terrain, not plants.
            if (shortName == "grass_block" || shortName == "grass_path") break;
            return kCrossPlant;
        }
    }

    // Ladders carry a facing state like Java's HorizontalFacingBlock.
    if (shortName == "ladder") return kHorizontal;
    if (shortName == "spawner") return kSpawner;
    if (nameEndsWith(shortName, "_button")) return kButton;
    if (nameEndsWith(shortName, "_pressure_plate")) return kPressurePlate;

    // Beds carry facing+part state (Java BedBlock) and get a procedural
    // model in BlockModelResolver — must win over the "_bed" decor rule.
    if (nameEndsWith(shortName, "_bed")) return kBed;

    // Small decor blocks (Java: SignBlock, ButtonBlock, CarpetBlock, ...).
    if (nameStartsWith(shortName, "lantern") ||
        nameEndsWith(shortName, "_sign") || nameEndsWith(shortName, "_wall_sign") ||
        nameEndsWith(shortName, "_button") ||
        nameEndsWith(shortName, "_carpet") ||
        nameEndsWith(shortName, "_wall_head") || nameEndsWith(shortName, "_wall_skull"))
        return kDecor;

    return kDefault;
}

} // namespace

const BlockClass* blockClassFor(const std::string& namespacedName) {
    std::string shortName = namespacedName;
    const auto colon = shortName.find(':');
    if (colon != std::string::npos) shortName = shortName.substr(colon + 1);
    return &pick(shortName);
}

BlockTraits traitsFor(const std::string& namespacedName) {
    std::string shortName = namespacedName;
    const auto colon = shortName.find(':');
    if (colon != std::string::npos) shortName = shortName.substr(colon + 1);

    // Class-level traits (opaque cube, fluid) come from the block class —
    // the analogue of Java's block subclass + AbstractBlock.Settings.
    BlockTraits traits = pick(shortName).traits();

    // Material-level properties (Java's Material.* flags): which "material"
    // family the block belongs to and its slipperiness.
    if (shortName == "stone" || shortName == "granite" || shortName == "diorite" ||
        shortName == "andesite")
        traits.naturalStone = true;
    if (shortName == "dirt" || shortName == "coarse_dirt" || shortName == "podzol" ||
        shortName == "grass_block" || shortName == "mycelium")
        traits.naturalDirt = true;
    if (shortName == "ice" || shortName == "packed_ice" || shortName == "frosted_ice")
        traits.slipperiness = 0.98f;
    else if (shortName == "blue_ice") traits.slipperiness = 0.989f;
    else if (shortName == "slime_block") traits.slipperiness = 0.8f;
    else if (shortName == "honey_block") traits.slipperiness = 0.4f;
    return traits;
}

namespace {

std::string shortNameOf(const std::string& namespacedName) {
    std::string shortName = namespacedName;
    const auto colon = shortName.find(':');
    if (colon != std::string::npos) shortName = shortName.substr(colon + 1);
    return shortName;
}

// Java Material families with blocksMovement()==false (Builder.allowsMovement()):
// AIR, STRUCTURE_VOID, PORTAL, PLANT, UNDERWATER_PLANT, REPLACEABLE_PLANT,
// SEAGRASS, WATER, LAVA, BUBBLE_COLUMN, PART, CARPET, SNOW, COBWEB,
// BAMBOO_SAPLING. Bamboo and cactus use solid materials (BAMBOO/CACTUS) and
// are deliberately absent.
bool isMovementAllowingName(const std::string& n) {
    if (n == "air" || n == "cave_air" || n == "void_air" ||
        n == "water" || n == "flowing_water" || n == "lava" ||
        n == "flowing_lava" || n == "bubble_column" ||
        n == "fire" || n == "soul_fire" ||
        n == "nether_portal" || n == "end_portal" || n == "end_gateway" ||
        n == "structure_void")
        return true;
    if (nameEndsWith(n, "_carpet") || n == "snow_layer" || n == "cobweb" ||
        n == "bamboo_sapling")
        return true;
    // Material.PART — torches, buttons, rails, levers and redstone parts.
    if (n == "torch" || nameEndsWith(n, "_torch") ||
        n == "lever" || nameEndsWith(n, "_button") ||
        n == "rail" || nameEndsWith(n, "_rail") ||
        n.find("tripwire") != std::string::npos ||
        n == "daylight_detector" || n == "observer" ||
        nameEndsWith(n, "_observer") || n == "repeater" || n == "comparator" ||
        n == "redstone_wire" || n.find("sculk_sensor") != std::string::npos ||
        n.find("calibrated_observer") != std::string::npos)
        return true;
    // PLANT / REPLACEABLE_PLANT / UNDERWATER_PLANT / SEAGRASS families.
    static const char* kPlantNames[] = {
        "seagrass", "tall_seagrass", "kelp", "kelp_plant", "grass", "fern",
        "tall_grass", "large_fern", "dead_bush", "dandelion", "poppy",
        "blue_orchid", "allium", "azure_bluet", "tulip", "oxeye_daisy",
        "cornflower", "wither_rose", "lily_of_the_valley", "sapling",
        "flower", "sunflower", "peony", "vine", "sweet_berry_bush",
        "torchflower", "pitcher_plant", "sugar_cane", "brown_mushroom",
        "red_mushroom", "crimson_fungus", "warped_fungus", "nether_sprouts",
        "hanging_roots", "spore_blossom", "small_dripleaf", "big_dripleaf",
        "pink_petals"};
    for (const char* p : kPlantNames) {
        if (n == p || nameStartsWith(n, p) || nameEndsWith(n, p)) {
            // Solid terrain/plant lookalikes are not plants.
            if (n == "grass_block" || n == "grass_path" || n == "dirt_path")
                return false;
            // Bamboo/cactus have solid materials — never movement-allowing.
            if (n == "bamboo" || n == "cactus") return false;
            return true;
        }
    }
    return false;
}

} // namespace

bool materialAllowsMovement(const std::string& namespacedName) {
    return isMovementAllowingName(shortNameOf(namespacedName));
}

bool materialIsSolid(const std::string& namespacedName) {
    const std::string n = shortNameOf(namespacedName);
    // COBWEB's material is solid (no notSolid()) even though it allows
    // movement; every other movement-allowing material is non-solid.
    if (n == "cobweb") return true;
    return !isMovementAllowingName(n);
}

bool materialIsReplaceable(const std::string& namespacedName) {
    const std::string n = shortNameOf(namespacedName);
    // Material.AIR/STRUCTURE_VOID/WATER/LAVA/BUBBLE_COLUMN/FIRE are
    // replaceable; SNOW and the plant/seagrass families are handled below.
    if (n == "air" || n == "cave_air" || n == "void_air" ||
        n == "structure_void" ||
        n == "water" || n == "flowing_water" || n == "lava" ||
        n == "flowing_lava" || n == "bubble_column" || n == "fire" ||
        n == "soul_fire" ||
        n == "seagrass" || n == "tall_seagrass")
        return true;
    // Material.REPLACEABLE_PLANT blocks using the default
    // Block.canReplace (FernBlock, DeadBushBlock, VineBlock, TallPlantBlock).
    // TallFlowerBlock (sunflower/lilac/rose_bush/peony) overrides
    // canReplace to false and is intentionally absent.
    static const char* kReplaceablePlants[] = {
        "grass", "fern", "dead_bush", "tall_grass", "large_fern", "vine"};
    for (const char* p : kReplaceablePlants) {
        if (n == p) return true;
    }
    return false;
}

bool fluidCanEnter(const std::string& namespacedName) {
    const std::string n = shortNameOf(namespacedName);
    if (!isMovementAllowingName(n)) return false;
    // BaseFluid.canFill explicit exclusions.
    if (n.find("door") != std::string::npos || n.find("sign") != std::string::npos ||
        n == "ladder" || n == "sugar_cane" || n == "bubble_column" ||
        n.find("portal") != std::string::npos || n == "structure_void" ||
        n == "seagrass" || n == "tall_seagrass" ||
        n.find("kelp") != std::string::npos)
        return false;
    return true;
}

} // namespace block
