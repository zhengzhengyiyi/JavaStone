#pragma once

#include "world/gen/decorator/DecoratorConfig.h"
#include <functional>
#include <memory>
#include <vector>
#include <string>

// Forward declarations
namespace Math {
    class BlockPos;
}

class IWorld;
template<typename T> class ChunkGenerator;
class ChunkGeneratorConfig;
class ConfiguredFeature;
class Random;
// template<typename T> class Dynamic; // Commented out - not implemented yet

namespace world {
namespace gen {
namespace decorator {

/**
 * Decorator is the base class for all feature decorators.
 * This mirrors the Java Decorator class from Minecraft.
 */
template<typename DC>
class Decorator {
public:
    Decorator(); // Simplified - no config deserializer for now

    // DC* deserialize(Dynamic<>* dynamic); // Commented out - Dynamic not implemented

    virtual bool generate(IWorld* world, ChunkGenerator<ChunkGeneratorConfig>* generator,
                         Random* random, Math::BlockPos* pos, DC* decoratorConfig,
                         ConfiguredFeature* configuredFeature);

    virtual std::vector<Math::BlockPos*> getPositions(IWorld* world,
                                                       ChunkGenerator<ChunkGeneratorConfig>* generator,
                                                       Random* random, DC* decoratorConfig,
                                                       Math::BlockPos* pos) = 0;

    std::string toString();

private:
    // std::function<DC*(Dynamic<>*)> configDeserializer_; // Commented out - Dynamic not implemented
};

/**
 * HeightmapDecorator is a decorator that uses heightmaps for positioning.
 */
class HeightmapDecorator : public Decorator<NopeDecoratorConfig> {
public:
    HeightmapDecorator();

    std::vector<Math::BlockPos*> getPositions(IWorld* world,
                                               ChunkGenerator<ChunkGeneratorConfig>* generator,
                                               Random* random, NopeDecoratorConfig* decoratorConfig,
                                               Math::BlockPos* pos) override;
};

/**
 * CountHeightmapDecorator places features based on count and heightmap.
 */
class CountHeightmapDecorator : public Decorator<CountDecoratorConfig> {
public:
    CountHeightmapDecorator();

    std::vector<Math::BlockPos*> getPositions(IWorld* world,
                                               ChunkGenerator<ChunkGeneratorConfig>* generator,
                                               Random* random, CountDecoratorConfig* decoratorConfig,
                                               Math::BlockPos* pos) override;
};

/**
 * CountTopSolidDecorator places features on top solid blocks.
 */
class CountTopSolidDecorator : public Decorator<CountDecoratorConfig> {
public:
    CountTopSolidDecorator();

    std::vector<Math::BlockPos*> getPositions(IWorld* world,
                                               ChunkGenerator<ChunkGeneratorConfig>* generator,
                                               Random* random, CountDecoratorConfig* decoratorConfig,
                                               Math::BlockPos* pos) override;
};

/**
 * ChanceRangeDecorator places features based on chance and range.
 */
class ChanceRangeDecorator : public Decorator<ChanceRangeDecoratorConfig> {
public:
    ChanceRangeDecorator();

    std::vector<Math::BlockPos*> getPositions(IWorld* world,
                                               ChunkGenerator<ChunkGeneratorConfig>* generator,
                                               Random* random, ChanceRangeDecoratorConfig* decoratorConfig,
                                               Math::BlockPos* pos) override;
};

/**
 * NopeDecorator does nothing (no-op decorator).
 */
class NopeDecorator : public Decorator<NopeDecoratorConfig> {
public:
    NopeDecorator();

    std::vector<Math::BlockPos*> getPositions(IWorld* world,
                                               ChunkGenerator<ChunkGeneratorConfig>* generator,
                                               Random* random, NopeDecoratorConfig* decoratorConfig,
                                               Math::BlockPos* pos) override;
};

} // namespace decorator
} // namespace gen
} // namespace world
