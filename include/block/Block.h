#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

// Forward declarations
namespace util {
    enum class BlockMirror;
    enum class BlockRotation;
    enum class BooleanBiFunction;
}

namespace Math {
    class BlockPos;
    enum class Direction;
}

// Placeholder forward declarations for types not yet implemented
class BlockState;
class BlockItem;
class Item;
class ItemStack;
class World;
class BlockView;
class IWorld;
class PlayerEntity;
class Entity;
class LivingEntity;
class ItemPlacementContext;
class BlockHitResult;
class FluidState;
class Explosion;
class BlockEntity;
class BlockSoundGroup;
class Material;
class MaterialColor;
class VoxelShape;
// class StateManager; // Removed for now - requires full template definition
class RenderLayer;
class Identifier;
class Text;
class CollisionView;
class EntityType;
template<typename T> class Tag;
enum class BlockPlacementEnvironment;
class BlockRenderType;
class BlockRenderView;
class EntityContext;
class Random;
class NameableContainerFactory;
class LootContext;
class ServerWorld;
class Hand;
class ItemGroup;
template<typename T> class DefaultedList;
class PistonBehavior;
class Vec3d;
class TooltipContext;

namespace block {

/**
 * OffsetType represents how a block can be offset from its position.
 */
enum class OffsetType {
    NONE,
    XZ,
    XYZ
};

/**
 * Block is the base class for all block types in the game.
 * This mirrors the Java Block class from Minecraft.
 */
class Block {
public:
    /**
     * Settings is a builder class for configuring block properties.
     */
    class Settings {
    public:
        static Settings of(); // Simplified - no material parameter for now
        static Settings copy(Block* source);

        Settings& noCollision();
        Settings& slipperiness(float slipperiness);
        Settings& sounds(BlockSoundGroup* soundGroup);
        Settings& lightLevel(int luminance);
        Settings& strength(float hardness, float resistance);
        Settings& breakInstantly();
        Settings& strength(float strength);
        Settings& ticksRandomly();
        Settings& hasDynamicBounds();
        Settings& dropsNothing();
        Settings& dropsLike(Block* source);
        // Attribute setters mirroring Java's registration-time flags.
        Settings& identifier(const std::string& id);
        Settings& opaqueCube(bool opaque);
        Settings& fluid(bool isFluid);
        Settings& naturalStone();
        Settings& naturalDirt();

    private:
        friend class Block;
        Settings(); // Simplified constructor

        Material* material_;
        MaterialColor* materialColor_;
        bool collidable_;
        BlockSoundGroup* soundGroup_;
        int luminance_;
        float resistance_;
        float hardness_;
        bool randomTicks_;
        float slipperiness_;
        Identifier* dropTableId_;
        bool dynamicBounds_;
        std::string identifier_;
        bool opaqueCube_;
        bool fluid_;
        bool naturalStone_;
        bool naturalDirt_;
    };

    /**
     * NeighborGroup is used for caching face culling information.
     */
    class NeighborGroup {
    public:
        NeighborGroup(BlockState* self, BlockState* other, Math::Direction facing);

        bool equals(const NeighborGroup& other) const;
        int hashCode() const;

    private:
        BlockState* self_;
        BlockState* other_;
        Math::Direction facing_;
    };

    // Static methods
    static int getRawIdFromState(BlockState* state);
    static BlockState* getStateFromRawId(int stateId);
    static Block* getBlockFromItem(Item* item);
    static BlockState* pushEntitiesUpBeforeBlockChange(BlockState* from, BlockState* to, World* world, Math::BlockPos* pos);
    static VoxelShape* createCuboidShape(double xMin, double yMin, double zMin, double xMax, double yMax, double zMax);
    static BlockState* getRenderingState(BlockState* state, IWorld* world, Math::BlockPos* pos);
    static void replaceBlock(BlockState* state, BlockState* newState, IWorld* world, Math::BlockPos* pos, int flags);
    static bool cannotConnect(Block* block);
    static bool shouldDrawSide(BlockState* state, BlockView* view, Math::BlockPos* pos, Math::Direction facing);
    static bool topCoversMediumSquare(BlockView* world, Math::BlockPos* pos);
    static bool isSolidSmallSquare(BlockView* world, Math::BlockPos* pos, Math::Direction side);
    static bool isSideSolidFullSquare(BlockState* state, BlockView* world, Math::BlockPos* pos, Math::Direction side);
    static bool isFaceFullSquare(VoxelShape* shape, Math::Direction side);
    static bool isShapeFullCube(VoxelShape* shape);
    static void dropStack(World* world, Math::BlockPos* pos, ItemStack* stack);
    static bool isNaturalStone(Block* block);
    static bool isNaturalDirt(Block* block);

    // Block instance methods - keeping Java signatures similar
    Block(Settings* settings);

    // Core methods (implemented)
    virtual float getHardness(); // Simplified - no parameters for now
    // Attribute accessors — the values Java stores on the Block instance
    // via AbstractBlock.Settings at registration time.
    const std::string& getIdentifier() const { return identifier_; }
    bool isOpaqueCube() const { return opaqueCube_; }
    bool isFluid() const { return fluid_; }
    bool isNaturalStone() const { return naturalStone_; }
    bool isNaturalDirt() const { return naturalDirt_; }
    // Resolves (and caches) the attribute-carrying Block for a namespaced
    // name — the analogue of looking the block up in Java's block registry.
    static std::shared_ptr<Block> forName(const std::string& namespacedName);
    virtual bool hasRandomTicks();
    virtual bool hasBlockEntity();
    virtual float getBlastResistance();
    virtual RenderLayer* getRenderLayer();
    virtual bool canPlaceAt(); // Simplified - no parameters for now
    virtual BlockState* getPlacementState(); // Simplified - no parameters for now
    virtual bool canMobSpawnInside();
    virtual std::string getTranslationKey();
    virtual float getSlipperiness();
    virtual bool hasDynamicBounds();
    virtual std::string toString();
    // virtual void appendProperties(StateManager::Builder<Block, BlockState>* builder); // Commented out - StateManager not implemented
    // virtual StateManager<Block, BlockState>* getStateManager(); // Commented out - StateManager not implemented
    virtual BlockState* getDefaultState();
    virtual OffsetType getOffsetType();
    virtual BlockSoundGroup* getSoundGroup(); // Simplified - no parameters for now
    virtual Item* asItem();

    // Placeholder methods for types not yet implemented
    // These are commented out to allow compilation, but the signatures match Java
    /*
    virtual bool allowsSpawning(BlockState* state, BlockView* view, Math::BlockPos* pos, EntityType* type);
    virtual bool isAir(BlockState* state);
    virtual int getLuminance(BlockState* state);
    virtual Material* getMaterial(BlockState* state);
    virtual MaterialColor* getMapColor(BlockState* state, BlockView* view, Math::BlockPos* pos);
    virtual void updateNeighborStates(BlockState* state, IWorld* world, Math::BlockPos* pos, int flags);
    virtual bool matches(Tag<Block>* tag);
    virtual void method_9517(BlockState* state, IWorld* world, Math::BlockPos* pos, int flags);
    virtual BlockState* getStateForNeighborUpdate(BlockState* state, Math::Direction facing, BlockState* neighborState, IWorld* world, Math::BlockPos* pos, Math::BlockPos* neighborPos);
    virtual BlockState* rotate(BlockState* state, util::BlockRotation rotation);
    virtual BlockState* mirror(BlockState* state, util::BlockMirror mirror);
    virtual bool isSimpleFullBlock(BlockState* state, BlockView* view, Math::BlockPos* pos);
    virtual bool canSuffocate(BlockState* state, BlockView* view, Math::BlockPos* pos);
    virtual bool hasBlockEntityBreakingRender(BlockState* state);
    virtual bool canPlaceAtSide(BlockState* world, BlockView* view, Math::BlockPos* pos, BlockPlacementEnvironment env);
    virtual BlockRenderType* getRenderType(BlockState* state);
    virtual bool canReplace(BlockState* state, ItemPlacementContext* ctx);
    virtual bool shouldPostProcess(BlockState* state, BlockView* view, Math::BlockPos* pos);
    virtual int getBlockBrightness(BlockState* state, BlockRenderView* view, Math::BlockPos* pos);
    virtual bool isOpaque(BlockState* state);
    virtual bool isSideInvisible(BlockState* state, BlockState* neighbor, Math::Direction facing);
    virtual VoxelShape* getOutlineShape(BlockState* state, BlockView* view, Math::BlockPos* pos, EntityContext* context);
    virtual VoxelShape* getCollisionShape(BlockState* state, BlockView* view, Math::BlockPos* pos, EntityContext* context);
    virtual VoxelShape* getCullingShape(BlockState* state, BlockView* view, Math::BlockPos* pos);
    virtual VoxelShape* getRayTraceShape(BlockState* state, BlockView* view, Math::BlockPos* pos);
    virtual bool isFullOpaque(BlockState* state, BlockView* view, Math::BlockPos* pos);
    virtual bool isTranslucent(BlockState* state, BlockView* view, Math::BlockPos* pos);
    virtual int getOpacity(BlockState* state, BlockView* view, Math::BlockPos* pos);
    virtual bool hasSidedTransparency(BlockState* state);
    virtual void onRandomTick(BlockState* state, World* world, Math::BlockPos* pos, Random* random);
    virtual void onScheduledTick(BlockState* state, World* world, Math::BlockPos* pos, Random* random);
    virtual void randomDisplayTick(BlockState* state, World* world, Math::BlockPos* pos, Random* random);
    virtual void onBroken(IWorld* world, Math::BlockPos* pos, BlockState* state);
    virtual void neighborUpdate(BlockState* state, World* world, Math::BlockPos* pos, Block* block, Math::BlockPos* neighborPos, bool moved);
    virtual int getTickRate(CollisionView* world);
    virtual NameableContainerFactory* createContainerFactory(BlockState* state, World* world, Math::BlockPos* pos);
    virtual void onBlockAdded(BlockState* state, World* world, Math::BlockPos* pos, BlockState* oldState, bool moved);
    virtual void onBlockRemoved(BlockState* state, World* world, Math::BlockPos* pos, BlockState* newState, bool moved);
    virtual float calcBlockBreakingDelta(BlockState* state, PlayerEntity* player, BlockView* world, Math::BlockPos* pos);
    virtual void onStacksDropped(BlockState* state, World* world, Math::BlockPos* pos, ItemStack* stack);
    virtual Identifier* getDropTableId();
    virtual std::vector<ItemStack*> getDroppedStacks(BlockState* state, LootContext::Builder* builder);
    virtual std::vector<ItemStack*> getDroppedStacks(BlockState* state, ServerWorld* world, Math::BlockPos* pos, BlockEntity* blockEntity);
    virtual std::vector<ItemStack*> getDroppedStacks(BlockState* state, ServerWorld* world, Math::BlockPos* pos, BlockEntity* blockEntity, Entity* entity, ItemStack* stack);
    virtual void dropStacks(BlockState* state, LootContext::Builder* builder);
    virtual void dropStacks(BlockState* state, World* world, Math::BlockPos* pos);
    virtual void dropStacks(BlockState* state, World* world, Math::BlockPos* pos, BlockEntity* blockEntity);
    virtual void dropStacks(BlockState* state, World* world, Math::BlockPos* pos, BlockEntity* blockEntity, Entity* entity, ItemStack* stack);
    virtual void dropExperience(World* world, Math::BlockPos* pos, int size);
    virtual void onDestroyedByExplosion(World* world, Math::BlockPos* pos, Explosion* explosion);
    virtual bool activate(BlockState* state, World* world, Math::BlockPos* pos, PlayerEntity* player, Hand* hand, BlockHitResult* hit);
    virtual void onSteppedOn(World* world, Math::BlockPos* pos, Entity* entity);
    virtual void onBlockBreakStart(BlockState* state, World* world, Math::BlockPos* pos, PlayerEntity* player);
    virtual int getWeakRedstonePower(BlockState* state, BlockView* view, Math::BlockPos* pos, Math::Direction facing);
    virtual bool emitsRedstonePower(BlockState* state);
    virtual void onEntityCollision(BlockState* state, World* world, Math::BlockPos* pos, Entity* entity);
    virtual int getStrongRedstonePower(BlockState* state, BlockView* view, Math::BlockPos* pos, Math::Direction facing);
    virtual void afterBreak(World* world, PlayerEntity* player, Math::BlockPos* pos, BlockState* state, BlockEntity* blockEntity, ItemStack* stack);
    virtual void onPlaced(World* world, Math::BlockPos* pos, BlockState* state, LivingEntity* placer, ItemStack* itemStack);
    virtual Text* getName();
    virtual bool onBlockAction(BlockState* state, World* world, Math::BlockPos* pos, int type, int data);
    virtual PistonBehavior* getPistonBehavior(BlockState* state);
    virtual float getAmbientOcclusionLightLevel(BlockState* state, BlockView* view, Math::BlockPos* pos);
    virtual void onLandedUpon(World* world, Math::BlockPos* pos, Entity* entity, float distance);
    virtual void onEntityLand(BlockView* world, Entity* entity);
    virtual ItemStack* getPickStack(BlockView* world, Math::BlockPos* pos, BlockState* state);
    virtual void addStacksForDisplay(ItemGroup* group, DefaultedList<ItemStack*>* list);
    virtual FluidState* getFluidState(BlockState* state);
    virtual long getRenderingSeed(BlockState* state, Math::BlockPos* pos);
    virtual void onProjectileHit(World* world, BlockState* state, BlockHitResult* hitResult, Entity* entity);
    virtual void onBreak(World* world, Math::BlockPos* pos, BlockState* state, PlayerEntity* player);
    virtual void rainTick(World* world, Math::BlockPos* pos);
    virtual bool shouldDropItemsOnExplosion(Explosion* explosion);
    virtual bool hasComparatorOutput(BlockState* state);
    virtual int getComparatorOutput(BlockState* state, World* world, Math::BlockPos* pos);
    virtual Vec3d* getOffsetPos(BlockState* state, BlockView* view, Math::BlockPos* blockPos);
    virtual void buildTooltip(ItemStack* stack, BlockView* view, std::vector<Text*>* tooltip, TooltipContext* options);
    */

protected:
    virtual void setDefaultState(BlockState* state);

    // Member variables (matching Java fields)
    int lightLevel_;
    float hardness_;
    float resistance_;
    bool randomTicks_;
    BlockSoundGroup* soundGroup_;
    Material* material_;
    MaterialColor* materialColor_;
    float slipperiness_;
    // StateManager<Block, BlockState>* stateManager_; // Commented out - StateManager not implemented
    BlockState* defaultState_;
    bool collidable_;
    bool dynamicBounds_;
    Identifier* dropTableId_;
    std::string translationKey_;
    Item* cachedItem_;
    std::string identifier_;
    bool opaqueCube_ = true;
    bool fluid_ = false;
    bool naturalStone_ = false;
    bool naturalDirt_ = false;
};

} // namespace block
