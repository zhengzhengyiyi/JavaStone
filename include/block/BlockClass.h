#pragma once

#include <string>
#include <unordered_map>
#include <vector>
#include <utility>

namespace block {

// Property map as parsed from NBT "Properties" / blockstate variant keys.
using Properties = std::unordered_map<std::string, std::string>;

/**
 * BlockTraits carries a block's physical/render attributes — the C++
 * analogue of the flags Java sets through AbstractBlock.Settings
 * (noCollision, nonOpaque, ...) plus our material properties. Class
 * defaults come from each BlockClass subclass; traitsFor() resolves the
 * final values for a block name (class traits + material overrides).
 */
struct BlockTraits {
    bool opaqueCube = true;    // full opaque cube (BlockDefinition::solid)
    bool fluid = false;
    bool naturalStone = false; // Java Material.STONE family
    bool naturalDirt = false;  // Java Material.DIRT family
    float slipperiness = 0.6f;
};

/**
 * BlockClass describes the state properties a block type can have — the
 * C++ analogue of Java's Block subclasses (StairsBlock, SlabBlock,
 * DoorBlock, ...). Single-state blocks use DefaultBlockClass; classes
 * can extend each other (DoorBlock : HorizontalBlock, FenceBlock :
 * WallBlock) to share property definitions.
 */
class BlockClass {
public:
    virtual ~BlockClass() = default;

    // Class-level trait defaults; non-solid/fluid classes override this.
    // Name-specific material flags are applied by traitsFor(), not here.
    virtual BlockTraits traits() const { return {}; }

    // Ordered property definitions: name -> allowed values. Empty for
    // single-state blocks.
    virtual const std::vector<std::pair<std::string, std::vector<std::string>>>&
    properties() const { return g_none; }

    // Canonical state key "k=v;k=v" (sorted by key, only supported props).
    // Returns "" for single-state blocks or empty property sets.
    virtual std::string stateKey(const Properties& props) const;

    // Java BlockState.rotate(): returns the property set after rotating the
    // block `quarterTurns` 90-degree steps clockwise (seen from above).
    // Stateless classes return props unchanged; classes without directional
    // state (slabs, snow layers, fluids) also return it unchanged.
    virtual Properties rotate(const Properties& props, int quarterTurns) const {
        return props;
    }

    // Whether the class has any state properties at all.
    bool isStateless() const { return properties().empty(); }

protected:
    // Build the canonical key for a supported subset of props.
    std::string makeKey(const Properties& props) const;

    static const std::vector<std::pair<std::string, std::vector<std::string>>> g_none;
};

// ---- Leaf classes -----------------------------------------------------

// Base for blocks with a single horizontal facing (doors, trapdoors,
// fence gates, ...). Java: HorizontalFacingBlock.
class HorizontalBlock : public BlockClass {
public:
    BlockTraits traits() const override;
    const std::vector<std::pair<std::string, std::vector<std::string>>>&
    properties() const override;
    Properties rotate(const Properties& props, int quarterTurns) const override;
};

// Java: StairsBlock — facing/half/shape.
class StairsBlock : public BlockClass {
public:
    const std::vector<std::pair<std::string, std::vector<std::string>>>&
    properties() const override;
    Properties rotate(const Properties& props, int quarterTurns) const override;
};

// Java: SlabBlock — type=top/bottom/double.
class SlabBlock : public BlockClass {
public:
    const std::vector<std::pair<std::string, std::vector<std::string>>>&
    properties() const override;
};

// Java: PillarBlock (logs, stems, basalt, ...) — axis=x/y/z.
class PillarBlock : public BlockClass {
public:
    const std::vector<std::pair<std::string, std::vector<std::string>>>&
    properties() const override;
    Properties rotate(const Properties& props, int quarterTurns) const override;
};

// Java: DoorBlock — facing/half/hinge/open.
class DoorBlock : public HorizontalBlock {
public:
    const std::vector<std::pair<std::string, std::vector<std::string>>>&
    properties() const override;
};

// Java: TrapdoorBlock — facing/half/open.
class TrapdoorBlock : public HorizontalBlock {
public:
    const std::vector<std::pair<std::string, std::vector<std::string>>>&
    properties() const override;
};

// Java: FenceGateBlock — facing/in_wall/open.
class FenceGateBlock : public HorizontalBlock {
public:
    const std::vector<std::pair<std::string, std::vector<std::string>>>&
    properties() const override;
};

// Base for blocks with four horizontal connection states
// (walls, fences). Java: WallBlock/FenceBlock share this shape.
class WallBlock : public BlockClass {
public:
    BlockTraits traits() const override;
    const std::vector<std::pair<std::string, std::vector<std::string>>>&
    properties() const override;
    Properties rotate(const Properties& props, int quarterTurns) const override;
};

// Java: FenceBlock — same connection mask as a wall.
class FenceBlock : public WallBlock {};

// Java: MushroomBlock — the same six neighbour booleans as a wall
// (north/east/south/west/up/down, true = face exposed), but a solid
// full cube for collision like Material.WOOD blocks.
class MushroomBlock : public WallBlock {
public:
    BlockTraits traits() const override;
    const std::vector<std::pair<std::string, std::vector<std::string>>>&
    properties() const override;
};

// Java: PaneBlock (glass_pane, iron_bars, ...) — connections + waterlogged.
class PaneBlock : public BlockClass {
public:
    BlockTraits traits() const override;
    const std::vector<std::pair<std::string, std::vector<std::string>>>&
    properties() const override;
    Properties rotate(const Properties& props, int quarterTurns) const override;
};

// Java: RailBlock — shape=north_south/east_west/ascending_*/corners.
class RailBlock : public BlockClass {
public:
    BlockTraits traits() const override;
    const std::vector<std::pair<std::string, std::vector<std::string>>>&
    properties() const override;
};

// Java: SnowBlock — layers=1..8.
class SnowLayerBlock : public BlockClass {
public:
    BlockTraits traits() const override;
    const std::vector<std::pair<std::string, std::vector<std::string>>>&
    properties() const override;
};

// Java: FluidBlock states for water/lava — level=0..15, falling=true/false.
class FluidBlock : public BlockClass {
public:
    BlockTraits traits() const override;
    const std::vector<std::pair<std::string, std::vector<std::string>>>&
    properties() const override;
};

// ---- Trait-only leaf classes (stateless, non-solid) --------------------

// Java: cross-shaped plant blocks (flowers, grasses, saplings, kelp,
// seagrass, vines, cobweb, ...). Rendered as two diagonal quads.
class CrossPlantBlock : public BlockClass {
public:
    BlockTraits traits() const override;
};

// Java: TallPlantBlock / DoublePlantBlock — two-block-tall plants
// (tall_grass, large_fern, sunflower, lilac, rose_bush, peony) whose
// halves carry a "half"=lower/upper state picking top/bottom models.
class TallPlantBlock : public BlockClass {
public:
    const std::vector<std::pair<std::string, std::vector<std::string>>>&
    properties() const override;
    BlockTraits traits() const override;
};

// Java: AbstractButtonBlock — face/facing/powered drive the
// floor vs wall-mounted model variants.
class ButtonBlock : public BlockClass {
public:
    const std::vector<std::pair<std::string, std::vector<std::string>>>&
    properties() const override;
    BlockTraits traits() const override;
};

// Java: PressurePlateBlock — powered=true|false flips while an entity
// stands on the plate (server ticks entities against its bounds).
class PressurePlateBlock : public BlockClass {
public:
    const std::vector<std::pair<std::string, std::vector<std::string>>>&
    properties() const override;
    BlockTraits traits() const override;
};

// Java: BedBlock — facing=north|east|south|west picks the head direction,
// part=head|foot picks which half of the two-block bed this is, and
// occupied tracks sleeping occupancy. Rotation only turns facing
// (inherited from HorizontalBlock), matching Java.
class BedBlock : public HorizontalBlock {
public:
    const std::vector<std::pair<std::string, std::vector<std::string>>>&
    properties() const override;
};

// Java: small decor blocks — signs, buttons, pressure plates, carpets,
// beds, lanterns, wall heads/skulls.
class DecorBlock : public BlockClass {
public:
    BlockTraits traits() const override;
};

// Java: TorchBlock — torches and redstone torches (floor variants;
// wall-mounted torches use HorizontalBlock for their facing state).
class TorchBlock : public BlockClass {
public:
    BlockTraits traits() const override;
};

// Java: FireBlock — the six neighbour-connection booleans used by the
// multipart fire blockstate (floor/side/up model selection).
class FireBlock : public BlockClass {
public:
    const std::vector<std::pair<std::string, std::vector<std::string>>>&
    properties() const override;
    BlockTraits traits() const override;
};

// Java: NetherPortalBlock / EndPortalBlock — axis=x|z picks the
// rotated portal texture, non-solid and non-occluding.
class PortalBlock : public BlockClass {
public:
    const std::vector<std::pair<std::string, std::vector<std::string>>>&
    properties() const override;
    BlockTraits traits() const override;
};

// Java: monster_spawner — our "mob" state picks which entity the
// spawner logic summons (Java stores this in block-entity NBT instead).
class SpawnerBlock : public BlockClass {
public:
    const std::vector<std::pair<std::string, std::vector<std::string>>>&
    properties() const override;
};

// Java: EndPortalFrameBlock — facing=north|south|east|west picks the
// rotated frame, eye=true|false toggles the green eye on top.
class EndPortalFrameBlock : public BlockClass {
public:
    const std::vector<std::pair<std::string, std::vector<std::string>>>&
    properties() const override;
    Properties rotate(const Properties& props, int quarterTurns) const override;
    BlockTraits traits() const override;
};

// ---- Redstone component classes ----------------------------------------
// These carry the powered/facing/level state Java stores in blockstates.
// All are non-solid except PistonBlock/PistonHeadBlock/FacingBlock
// (full-cube solids).

// Java: LeverBlock — face=floor|wall|ceiling, facing, powered.
class LeverBlock : public BlockClass {
public:
    const std::vector<std::pair<std::string, std::vector<std::string>>>&
    properties() const override;
    Properties rotate(const Properties& props, int quarterTurns) const override;
    BlockTraits traits() const override;
};

// Java: WeightedPressurePlateBlock — power=0..15 (entity-count signal).
class WeightedPressurePlateBlock : public BlockClass {
public:
    const std::vector<std::pair<std::string, std::vector<std::string>>>&
    properties() const override;
    BlockTraits traits() const override;
};

// Java: RedstoneWireBlock — power=0..15 plus four connection states
// (none|side|up) that drive the multipart dust model.
class WireBlock : public BlockClass {
public:
    const std::vector<std::pair<std::string, std::vector<std::string>>>&
    properties() const override;
    Properties rotate(const Properties& props, int quarterTurns) const override;
    BlockTraits traits() const override;
};

// Java: RepeaterBlock — delay=1..4, facing, locked, powered.
class RepeaterBlock : public BlockClass {
public:
    const std::vector<std::pair<std::string, std::vector<std::string>>>&
    properties() const override;
    Properties rotate(const Properties& props, int quarterTurns) const override;
    BlockTraits traits() const override;
};

// Java: ComparatorBlock — facing, mode=compare|subtract, powered.
class ComparatorBlock : public BlockClass {
public:
    const std::vector<std::pair<std::string, std::vector<std::string>>>&
    properties() const override;
    Properties rotate(const Properties& props, int quarterTurns) const override;
    BlockTraits traits() const override;
};

// Java: ObserverBlock — facing, powered (2-tick output pulse).
class ObserverBlock : public BlockClass {
public:
    const std::vector<std::pair<std::string, std::vector<std::string>>>&
    properties() const override;
    Properties rotate(const Properties& props, int quarterTurns) const override;
    BlockTraits traits() const override;
};

// Java: PistonBlock — facing, extended (sticky_piston shares the class).
class PistonBlock : public BlockClass {
public:
    const std::vector<std::pair<std::string, std::vector<std::string>>>&
    properties() const override;
    Properties rotate(const Properties& props, int quarterTurns) const override;
};

// Java: PistonHeadBlock — facing, short, type=normal|sticky.
class PistonHeadBlock : public BlockClass {
public:
    const std::vector<std::pair<std::string, std::vector<std::string>>>&
    properties() const override;
    Properties rotate(const Properties& props, int quarterTurns) const override;
};

// Java: RedstoneTorchBlock — lit=true|false (floor variant).
class RedstoneTorchBlock : public BlockClass {
public:
    const std::vector<std::pair<std::string, std::vector<std::string>>>&
    properties() const override;
    BlockTraits traits() const override;
};

// Java: WallTorchBlock (redstone variant) — facing + lit.
class RedstoneWallTorchBlock : public BlockClass {
public:
    const std::vector<std::pair<std::string, std::vector<std::string>>>&
    properties() const override;
    Properties rotate(const Properties& props, int quarterTurns) const override;
    BlockTraits traits() const override;
};

// Java: RespawnAnchorBlock — charge=0..4.
class RespawnAnchorBlock : public BlockClass {
public:
    const std::vector<std::pair<std::string, std::vector<std::string>>>&
    properties() const override;
};

// Java: blocks with a single lit=true|false state (redstone_lamp).
class LitBlock : public BlockClass {
public:
    const std::vector<std::pair<std::string, std::vector<std::string>>>&
    properties() const override;
};

// Java: DaylightDetectorBlock — inverted=true|false.
class DaylightDetectorBlock : public BlockClass {
public:
    const std::vector<std::pair<std::string, std::vector<std::string>>>&
    properties() const override;
};

// Java: TripWireBlock — attached + four direction booleans.
class TripwireBlock : public BlockClass {
public:
    const std::vector<std::pair<std::string, std::vector<std::string>>>&
    properties() const override;
    Properties rotate(const Properties& props, int quarterTurns) const override;
    BlockTraits traits() const override;
};

// Java: TripWireHookBlock — attached, facing, powered.
class TripwireHookBlock : public BlockClass {
public:
    const std::vector<std::pair<std::string, std::vector<std::string>>>&
    properties() const override;
    Properties rotate(const Properties& props, int quarterTurns) const override;
    BlockTraits traits() const override;
};

// Java: HorizontalFacingBlock for solid full-cube blocks (dispenser,
// dropper, hopper) — facing only, opaque collision.
class FacingBlock : public BlockClass {
public:
    const std::vector<std::pair<std::string, std::vector<std::string>>>&
    properties() const override;
    Properties rotate(const Properties& props, int quarterTurns) const override;
};

// ---- Factory ----------------------------------------------------------

// Returns the BlockClass for a namespaced block name
// ("minecraft:spruce_stairs" -> StairsBlock). Unknown/single-state
// blocks return a shared DefaultBlockClass instance.
const BlockClass* blockClassFor(const std::string& namespacedName);

// Resolves the physical traits for a namespaced block name: the block
// class's trait defaults plus material-level overrides (the analogue of
// Java's Material properties — ice slipperiness, stone/dirt families).
BlockTraits traitsFor(const std::string& namespacedName);

// Java Material.blocksMovement() == false — the material "allowsMovement"
// set (plants, snow layers, cobweb, carpets, torches/buttons/rails,
// liquids, portal/structure-void). Used by the fluid engine's canFill.
bool materialAllowsMovement(const std::string& namespacedName);

// Java Material.isSolid() approximation for the fluid engine: false for
// the non-solid material families above (except cobweb, whose material is
// solid but movement-allowing).
bool materialIsSolid(const std::string& namespacedName);

// Java Material.isReplaceable() approximation: air/structure-void, fluids,
// fire, snow layers, seagrass and the REPLACEABLE_PLANT family (grass,
// fern, tall_grass, large_fern, dead_bush, vine). Block-level overrides
// (TallFlowerBlock.canReplace -> false, SnowBlock layer count) are handled
// by the caller where block state is available.
bool materialIsReplaceable(const std::string& namespacedName);

// BaseFluid.canFill — whether a fluid can occupy the cell containing the
// named block: material allows movement and the block is not in Java's
// explicit exclusion list (doors, signs, ladders, sugar cane,
// bubble columns, underwater plants, portals, structure void).
bool fluidCanEnter(const std::string& namespacedName);

} // namespace block
