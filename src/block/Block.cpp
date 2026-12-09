#include "block/Block.h"
#include "block/Blocks.h"
#include "util/BlockMirror.h"
#include "util/BlockRotation.h"
#include "util/math/BlockPos.h"
#include "util/math/Direction.h"

#include <unordered_map>

namespace block {

// Static constants (will need to be initialized properly with actual objects)
static const Math::Direction FACINGS[] = {
    Math::Direction::WEST,
    Math::Direction::EAST,
    Math::Direction::NORTH,
    Math::Direction::SOUTH,
    Math::Direction::DOWN,
    Math::Direction::UP
};

// ============================================================================
// Settings Implementation
// ============================================================================

Block::Settings::Settings()
    : material_(nullptr)
    , materialColor_(nullptr)
    , collidable_(true)
    , soundGroup_(nullptr) // Will default to BlockSoundGroup::STONE
    , luminance_(0)
    , resistance_(0.0f)
    , hardness_(0.0f)
    , randomTicks_(false)
    , slipperiness_(0.6f)
    , dropTableId_(nullptr)
    , dynamicBounds_(false)
    , identifier_()
    , opaqueCube_(true)
    , fluid_(false)
    , naturalStone_(false)
    , naturalDirt_(false) {
}

Block::Settings Block::Settings::of() {
    return Settings();
}

Block::Settings Block::Settings::copy(Block* source) {
    Settings settings;
    settings.material_ = source->material_;
    settings.hardness_ = source->hardness_;
    settings.resistance_ = source->resistance_;
    settings.collidable_ = source->collidable_;
    settings.randomTicks_ = source->randomTicks_;
    settings.luminance_ = source->lightLevel_;
    settings.materialColor_ = source->materialColor_;
    settings.soundGroup_ = source->soundGroup_;
    settings.slipperiness_ = source->slipperiness_;
    settings.dynamicBounds_ = source->dynamicBounds_;
    settings.identifier_ = source->identifier_;
    settings.opaqueCube_ = source->opaqueCube_;
    settings.fluid_ = source->fluid_;
    settings.naturalStone_ = source->naturalStone_;
    settings.naturalDirt_ = source->naturalDirt_;
    return settings;
}

Block::Settings& Block::Settings::noCollision() {
    collidable_ = false;
    return *this;
}

Block::Settings& Block::Settings::slipperiness(float slipperiness) {
    slipperiness_ = slipperiness;
    return *this;
}

Block::Settings& Block::Settings::sounds(BlockSoundGroup* soundGroup) {
    soundGroup_ = soundGroup;
    return *this;
}

Block::Settings& Block::Settings::lightLevel(int luminance) {
    luminance_ = luminance;
    return *this;
}

Block::Settings& Block::Settings::strength(float hardness, float resistance) {
    hardness_ = hardness;
    resistance_ = std::max(0.0f, resistance);
    return *this;
}

Block::Settings& Block::Settings::breakInstantly() {
    return strength(0.0f);
}

Block::Settings& Block::Settings::strength(float strength) {
    return this->strength(strength, strength);
}

Block::Settings& Block::Settings::ticksRandomly() {
    randomTicks_ = true;
    return *this;
}

Block::Settings& Block::Settings::hasDynamicBounds() {
    dynamicBounds_ = true;
    return *this;
}

Block::Settings& Block::Settings::dropsNothing() {
    // dropTableId_ = LootTables::EMPTY;
    return *this;
}

Block::Settings& Block::Settings::dropsLike(Block* source) {
    // dropTableId_ = source->getDropTableId();
    return *this;
}

Block::Settings& Block::Settings::identifier(const std::string& id) {
    identifier_ = id;
    return *this;
}

Block::Settings& Block::Settings::opaqueCube(bool opaque) {
    opaqueCube_ = opaque;
    return *this;
}

Block::Settings& Block::Settings::fluid(bool isFluid) {
    fluid_ = isFluid;
    return *this;
}

Block::Settings& Block::Settings::naturalStone() {
    naturalStone_ = true;
    return *this;
}

Block::Settings& Block::Settings::naturalDirt() {
    naturalDirt_ = true;
    return *this;
}

// ============================================================================
// NeighborGroup Implementation
// ============================================================================

Block::NeighborGroup::NeighborGroup(BlockState* self, BlockState* other, Math::Direction facing)
    : self_(self)
    , other_(other)
    , facing_(facing) {
}

bool Block::NeighborGroup::equals(const NeighborGroup& other) const {
    return self_ == other.self_ && other_ == other.other_ && facing_ == other.facing_;
}

int Block::NeighborGroup::hashCode() const {
    std::size_t i = reinterpret_cast<std::size_t>(self_);
    i = 31 * i + reinterpret_cast<std::size_t>(other_);
    i = 31 * i + static_cast<std::size_t>(facing_);
    return static_cast<int>(i);
}

// ============================================================================
// Block Static Methods
// ============================================================================

int Block::getRawIdFromState(BlockState* state) {
    if (state == nullptr) {
        return 0;
    }
    // int i = STATE_IDS.getId(state);
    // return i == -1 ? 0 : i;
    return 0; // Placeholder
}

BlockState* Block::getStateFromRawId(int stateId) {
    // BlockState* blockState = STATE_IDS.get(stateId);
    // return blockState == nullptr ? Blocks::AIR.getDefaultState() : blockState;
    return nullptr; // Placeholder
}

Block* Block::getBlockFromItem(Item* item) {
    // if (dynamic_cast<BlockItem*>(item)) {
    //     return dynamic_cast<BlockItem*>(item)->getBlock();
    // }
    // return Blocks::AIR;
    return nullptr; // Placeholder
}

BlockState* Block::pushEntitiesUpBeforeBlockChange(BlockState* from, BlockState* to, World* world, Math::BlockPos* pos) {
    // VoxelShape* voxelShape = VoxelShapes::combine(from->getCollisionShape(world, pos), to->getCollisionShape(world, pos), BooleanBiFunction::ONLY_SECOND)->offset(pos->getX(), pos->getY(), pos->getZ());
    // List<Entity*> list = world->getEntities(nullptr, voxelShape->getBoundingBox());
    // for (Entity* entity : list) {
    //     double d = VoxelShapes::calculateMaxOffset(Direction::Axis::Y, entity->getBoundingBox()->offset(0.0, 1.0, 0.0), Stream::of(voxelShape), -1.0);
    //     entity->requestTeleport(entity->x, entity->y + 1.0 + d, entity->z);
    // }
    return to;
}

VoxelShape* Block::createCuboidShape(double xMin, double yMin, double zMin, double xMax, double yMax, double zMax) {
    // return VoxelShapes::cuboid(xMin / 16.0, yMin / 16.0, zMin / 16.0, xMax / 16.0, yMax / 16.0, zMax / 16.0);
    return nullptr; // Placeholder
}

BlockState* Block::getRenderingState(BlockState* state, IWorld* world, Math::BlockPos* pos) {
    // BlockState* blockState = state;
    // Math::BlockPos::Mutable mutable(pos);
    // for (Math::Direction direction : FACINGS) {
    //     mutable.set(pos)->setOffset(direction);
    //     blockState = blockState->getStateForNeighborUpdate(direction, world->getBlockState(mutable), world, pos, mutable);
    // }
    return state; // Placeholder
}

void Block::replaceBlock(BlockState* state, BlockState* newState, IWorld* world, Math::BlockPos* pos, int flags) {
    // if (newState != state) {
    //     if (newState->isAir()) {
    //         if (!world->isClient()) {
    //             world->breakBlock(pos, (flags & 0x20) == 0);
    //         }
    //     } else {
    //         world->setBlockState(pos, newState, flags & 0xFFFFFFDF);
    //     }
    // }
}

bool Block::cannotConnect(Block* block) {
    // return dynamic_cast<LeavesBlock*>(block) || block == Blocks::BARRIER || block == Blocks::CARVED_PUMPKIN || block == Blocks::JACK_O_LANTERN || block == Blocks::MELON || block == Blocks::PUMPKIN;
    return false; // Placeholder
}

bool Block::shouldDrawSide(BlockState* state, BlockView* view, Math::BlockPos* pos, Math::Direction facing) {
    // Math::BlockPos blockPos = pos->offset(facing);
    // BlockState* blockState = view->getBlockState(blockPos);
    // if (state->isSideInvisible(blockState, facing)) {
    //     return false;
    // }
    // if (blockState->isOpaque()) {
    //     NeighborGroup neighborGroup(state, blockState, facing);
    //     // Object2ByteLinkedOpenHashMap<NeighborGroup>* object2ByteLinkedOpenHashMap = FACE_CULL_MAP.get();
    //     // byte b = object2ByteLinkedOpenHashMap->getAndMoveToFirst(neighborGroup);
    //     // if (b != 127) {
    //     //     return b != 0;
    //     // }
    //     VoxelShape* voxelShape = state->getCullingFace(view, pos, facing);
    //     VoxelShape* voxelShape2 = blockState->getCullingFace(view, blockPos, facing->getOpposite());
    //     // bool bl = VoxelShapes::matchesAnywhere(voxelShape, voxelShape2, BooleanBiFunction::ONLY_FIRST);
    //     // if (object2ByteLinkedOpenHashMap->size() == 200) {
    //     //     object2ByteLinkedOpenHashMap->removeLastByte();
    //     // }
    //     // object2ByteLinkedOpenHashMap->putAndMoveToFirst(neighborGroup, bl ? 1 : 0);
    //     // return bl;
    //     return true; // Placeholder
    // }
    return true; // Placeholder
}

bool Block::topCoversMediumSquare(BlockView* world, Math::BlockPos* pos) {
    // BlockState* blockState = world->getBlockState(pos);
    // return !blockState->matches(BlockTags::LEAVES) && !VoxelShapes::matchesAnywhere(blockState->getCollisionShape(world, pos)->getFace(Direction::UP), SOLID_MEDIUM_SQUARE_SHAPE, BooleanBiFunction::ONLY_SECOND);
    return false; // Placeholder
}

bool Block::isSolidSmallSquare(BlockView* world, Math::BlockPos* pos, Math::Direction side) {
    // BlockState* blockState = world->getBlockState(pos);
    // return !blockState->matches(BlockTags::LEAVES) && !VoxelShapes::matchesAnywhere(blockState->getCollisionShape(world, pos)->getFace(side), SOLID_SMALL_SQUARE_SHAPE, BooleanBiFunction::ONLY_SECOND);
    return false; // Placeholder
}

bool Block::isSideSolidFullSquare(BlockState* state, BlockView* world, Math::BlockPos* pos, Math::Direction side) {
    // return !state->matches(BlockTags::LEAVES) && Block::isFaceFullSquare(state->getCollisionShape(world, pos), side);
    return false; // Placeholder
}

bool Block::isFaceFullSquare(VoxelShape* shape, Math::Direction side) {
    // VoxelShape* voxelShape = shape->getFace(side);
    return Block::isShapeFullCube(shape);
}

bool Block::isShapeFullCube(VoxelShape* shape) {
    // return FULL_CUBE_SHAPE_CACHE.getUnchecked(shape);
    return false; // Placeholder
}

void Block::dropStack(World* world, Math::BlockPos* pos, ItemStack* stack) {
    // if (world->isClient || stack->isEmpty() || !world->getGameRules()->getBoolean(GameRules::DO_TILE_DROPS)) {
    //     return;
    // }
    // float f = 0.5f;
    // double d = (double)(world->random->nextFloat() * 0.5f) + 0.25;
    // double e = (double)(world->random->nextFloat() * 0.5f) + 0.25;
    // double g = (double)(world->random->nextFloat() * 0.5f) + 0.25;
    // ItemEntity* itemEntity = new ItemEntity(world, (double)pos->getX() + d, (double)pos->getY() + e, (double)pos->getZ() + g, stack);
    // itemEntity->setToDefaultPickupDelay();
    // world->spawnEntity(itemEntity);
}

bool Block::isNaturalStone(Block* block) {
    return block != nullptr && block->isNaturalStone();
}

bool Block::isNaturalDirt(Block* block) {
    return block != nullptr && block->isNaturalDirt();
}

namespace {

// Breaking hardness by block name — the values Java bakes into each
// block's AbstractBlock.Settings.strength() at registration. -1 means
// "unbreakable-ish" is handled by callers; unknown names fall back to
// solidity-based defaults like Blocks::getHardness did.
float hardnessForName(const std::string& name) {
    if (name == "minecraft:air" || name == "minecraft:cave_air" ||
        name == "minecraft:void_air") return 0.0f;
    if (name == "minecraft:bedrock") return -1.0f;
    // Java AbstractBlock.Settings.strength(-1.0F): calcBlockBreakingDelta
    // returns 0, so these can never accumulate break progress in
    // survival. Creative's breakBlock bypasses the check (Java parity).
    if (name == "minecraft:barrier" ||
        name == "minecraft:end_portal" ||
        name == "minecraft:end_portal_frame" ||
        name == "minecraft:end_gateway" ||
        name == "minecraft:nether_portal" ||
        name == "minecraft:moving_piston" ||
        name == "minecraft:command_block" ||
        name == "minecraft:chain_command_block" ||
        name == "minecraft:repeating_command_block" ||
        name == "minecraft:structure_block" ||
        name == "minecraft:jigsaw") return -1.0f;
    if (name == "minecraft:stone" || name == "minecraft:granite" ||
        name == "minecraft:diorite" || name == "minecraft:andesite" ||
        name == "minecraft:coal_ore" || name == "minecraft:iron_ore") return 1.5f;
    if (name == "minecraft:dirt" || name == "minecraft:coarse_dirt" ||
        name == "minecraft:podzol" || name == "minecraft:grass_block" ||
        name == "minecraft:sand" || name == "minecraft:gravel") return 0.6f;
    if (name.find("_log") != std::string::npos ||
        name.find("_planks") != std::string::npos) return 2.0f;
    if (name.find("glass") != std::string::npos || name == "minecraft:ice")
        return 0.3f;
    return -2.0f; // sentinel: caller applies the solidity default
}

std::unordered_map<std::string, std::shared_ptr<Block>>& blockCache() {
    static std::unordered_map<std::string, std::shared_ptr<Block>> cache;
    return cache;
}

} // namespace

std::shared_ptr<Block> Block::forName(const std::string& namespacedName) {
    const std::string normalized =
        namespacedName.find(':') == std::string::npos
            ? "minecraft:" + namespacedName
            : namespacedName;
    auto& cache = blockCache();
    if (auto it = cache.find(normalized); it != cache.end()) return it->second;

    // The registry definition is authoritative — seed entries carry
    // explicit registration attributes and asset-loaded entries were
    // resolved through traitsFor() at registration time.
    const BlockDefinition& def = Blocks::fromName(normalized);
    float hardness = hardnessForName(normalized);
    if (hardness == -2.0f) hardness = def.solid ? 1.0f : 0.0f;

    auto settings = Settings::of();
    settings.identifier(normalized)
        .opaqueCube(def.solid)
        .fluid(def.fluid)
        .slipperiness(def.slipperiness)
        .strength(hardness);
    if (def.naturalStone) settings.naturalStone();
    if (def.naturalDirt) settings.naturalDirt();

    auto block = std::make_shared<Block>(&settings);
    cache.emplace(normalized, block);
    return block;
}

// ============================================================================
// Block Instance Methods (Implemented)
// ============================================================================

Block::Block(Settings* settings) {
    // StateManager::Builder<Block, BlockState>* builder = new StateManager::Builder<Block, BlockState>(this);
    // this->appendProperties(builder);
    this->material_ = settings->material_;
    this->materialColor_ = settings->materialColor_;
    this->collidable_ = settings->collidable_;
    this->soundGroup_ = settings->soundGroup_;
    this->lightLevel_ = settings->luminance_;
    this->resistance_ = settings->resistance_;
    this->hardness_ = settings->hardness_;
    this->randomTicks_ = settings->randomTicks_;
    this->slipperiness_ = settings->slipperiness_;
    this->dynamicBounds_ = settings->dynamicBounds_;
    this->dropTableId_ = settings->dropTableId_;
    this->identifier_ = settings->identifier_;
    this->opaqueCube_ = settings->opaqueCube_;
    this->fluid_ = settings->fluid_;
    this->naturalStone_ = settings->naturalStone_;
    this->naturalDirt_ = settings->naturalDirt_;
    // this->stateManager_ = builder->build(/* BlockState::new */);
    // this->setDefaultState(this->stateManager_->getDefaultState());
    this->defaultState_ = nullptr; // Placeholder
}

float Block::getHardness() {
    return this->hardness_;
}

bool Block::hasRandomTicks() {
    return this->randomTicks_;
}

bool Block::hasBlockEntity() {
    // return dynamic_cast<BlockEntityProvider*>(this);
    return false;
}

float Block::getBlastResistance() {
    return this->resistance_;
}

RenderLayer* Block::getRenderLayer() {
    // return RenderLayer::SOLID;
    return nullptr; // Placeholder
}

bool Block::canPlaceAt() {
    return true; // Placeholder - always true for now
}

BlockState* Block::getPlacementState() {
    return this->getDefaultState();
}

bool Block::canMobSpawnInside() {
    if (this->material_ == nullptr) return true; // Default to true if no material
    // return !this->material_->isSolid() && !this->material_->isLiquid();
    return true; // Placeholder - Material not fully implemented
}

std::string Block::getTranslationKey() {
    if (this->translationKey_.empty()) {
        // this->translationKey_ = Util::createTranslationKey("block", Registry::BLOCK.getId(this));
    }
    return this->translationKey_;
}

float Block::getSlipperiness() {
    return this->slipperiness_;
}

bool Block::hasDynamicBounds() {
    return this->dynamicBounds_;
}

std::string Block::toString() {
    // return "Block{" + Registry::BLOCK.getId(this) + "}";
    return "Block{}"; // Placeholder
}

// void Block::appendProperties(StateManager::Builder<Block, BlockState>* builder) {
// }

// StateManager<Block, BlockState>* Block::getStateManager() {
//     return this->stateManager_;
// }

void Block::setDefaultState(BlockState* state) {
    this->defaultState_ = state;
}

BlockState* Block::getDefaultState() {
    return this->defaultState_;
}

OffsetType Block::getOffsetType() {
    return OffsetType::NONE;
}

BlockSoundGroup* Block::getSoundGroup() {
    return this->soundGroup_;
}

Item* Block::asItem() {
    if (this->cachedItem_ == nullptr) {
        // this->cachedItem_ = Item::fromBlock(this);
    }
    return this->cachedItem_;
}

} // namespace block
