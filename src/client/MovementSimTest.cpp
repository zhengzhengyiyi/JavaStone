#include "client/MovementSimTest.h"

#include "client/ClientPlayerEntity.h"
#include "client/ClientWorld.h"
#include "block/Blocks.h"
#include "network/Packets.h"

#include <cmath>
#include <cstdio>
#include <memory>

namespace client {
namespace {

// Flat test world: stone below y=64, air above. 192x192 footprint centered
// on the origin so every scenario has room to walk ~200 ticks (run-jump
// covers ~65 blocks).
constexpr std::int32_t kWorldSize = 192;
constexpr std::int32_t kMinY = -16;
constexpr std::int32_t kHeight = 112; // y in [-16, 96)
constexpr std::int32_t kGroundTop = 64;
constexpr double kSpawnX = 80.5;
constexpr double kSpawnZ = 80.5;

// Partial-height zones. Band z in [70,95): spruce bottom-slab strip and a
// sawtooth oak-stair strip (default state = bottom half + upper step on
// the west half, so it climbs toward -x). Band z in [105,130): a real
// two-level staircase — stair@y64 for x in [135,155), stair@y65 for
// x in [115,135) — also climbing toward -x.
constexpr std::int32_t kSlabX0 = 105, kSlabX1 = 125;
constexpr std::int32_t kTopSlabX0 = 125, kTopSlabX1 = 135;
constexpr std::int32_t kStairX0 = 135, kStairX1 = 155;
constexpr std::int32_t kZoneZ0 = 70, kZoneZ1 = 95;
constexpr std::int32_t kStairZ0 = 105, kStairZ1 = 130;
constexpr std::int32_t kStairHighX0 = 115, kStairHighX1 = 135;
constexpr std::int32_t kStairHighY = kGroundTop + 1;
// Inner/outer stair strips in the same z band, west of the slab zone.
constexpr std::int32_t kInnerX0 = 75, kInnerX1 = 95;
constexpr std::int32_t kOuterX0 = 55, kOuterX1 = 75;
constexpr std::int32_t kIZ0 = 78, kIZ1 = 92;
constexpr std::uint16_t kSlabId =
    static_cast<std::uint16_t>(block::BlockId::SPRUCE_SLAB);
constexpr std::uint16_t kStairId =
    static_cast<std::uint16_t>(block::BlockId::OAK_STAIRS);

std::shared_ptr<network::WorldSnapshot> makeFlatWorld() {
    auto snapshot = std::make_shared<network::WorldSnapshot>();
    snapshot->originX = 0;
    snapshot->originZ = 0;
    snapshot->minY = kMinY;
    snapshot->width = kWorldSize;
    snapshot->depth = kWorldSize;
    snapshot->height = kHeight;
    snapshot->blocks.assign(
        static_cast<std::size_t>(kWorldSize) * kWorldSize * kHeight, 0);
    const std::uint16_t stone =
        static_cast<std::uint16_t>(block::BlockId::STONE);
    const auto setBlock = [&](std::int32_t x, std::int32_t y, std::int32_t z,
                              std::uint16_t id) {
        snapshot->blocks[(static_cast<std::size_t>(y - kMinY) * kWorldSize +
                          z) *
                             kWorldSize +
                         x] = id;
    };
    for (std::int32_t y = kMinY; y < kGroundTop; ++y) {
        for (std::int32_t z = 0; z < kWorldSize; ++z) {
            for (std::int32_t x = 0; x < kWorldSize; ++x) {
                setBlock(x, y, z, stone);
            }
        }
    }
    // Partial-height zones at y = kGroundTop (cell above the stone floor):
    // spruce bottom slab (top at +0.5) and oak stairs (default state:
    // bottom half + upper step on the west half).
    const std::uint16_t topSlabId = static_cast<std::uint16_t>(
        block::Blocks::stateId("minecraft:spruce_slab",
            {{"type", "top"}}));
    for (std::int32_t z = kZoneZ0; z < kZoneZ1; ++z) {
        for (std::int32_t x = kSlabX0; x < kSlabX1; ++x)
            setBlock(x, kGroundTop, z, kSlabId);
        for (std::int32_t x = kTopSlabX0; x < kTopSlabX1; ++x)
            setBlock(x, kGroundTop, z, topSlabId);
        for (std::int32_t x = kStairX0; x < kStairX1; ++x)
            setBlock(x, kGroundTop, z, kStairId);
    }
    // Two-level staircase in the second band: low stairs at y=64 for
    // x in [135,155), high stairs at y=65 for x in [115,135).
    for (std::int32_t z = kStairZ0; z < kStairZ1; ++z) {
        for (std::int32_t x = kStairX0; x < kStairX1; ++x)
            setBlock(x, kGroundTop, z, kStairId);
        for (std::int32_t x = kStairHighX0; x < kStairHighX1; ++x)
            setBlock(x, kStairHighY, z, kStairId);
    }
    // Inner/outer stair strips — real Java corner geometry, facing west
    // (upper step on the west half) so walking -x climbs them like the
    // sawtooth zone.
    const std::uint16_t innerStairId = static_cast<std::uint16_t>(
        block::Blocks::stateId("minecraft:oak_stairs",
            {{"facing", "west"}, {"shape", "inner_left"}}));
    const std::uint16_t outerStairId = static_cast<std::uint16_t>(
        block::Blocks::stateId("minecraft:oak_stairs",
            {{"facing", "west"}, {"shape", "outer_right"}}));
    for (std::int32_t z = kIZ0; z < kIZ1; ++z) {
        for (std::int32_t x = kInnerX0; x < kInnerX1; ++x)
            setBlock(x, kGroundTop, z, innerStairId);
        for (std::int32_t x = kOuterX0; x < kOuterX1; ++x)
            setBlock(x, kGroundTop, z, outerStairId);
    }
    // 1-block platform (top surface y=65) for the ledge-drop scenario:
    // standing on it builds terminal fall speed, then walking +x off the
    // east edge drops 1 block onto the y=64 ground.
    for (std::int32_t z = 40; z < 62; ++z) {
        for (std::int32_t x = 150; x < 172; ++x)
            setBlock(x, kGroundTop, z, stone);
    }
    return snapshot;
}

void printState(const char* scenario, int tick, const ClientPlayerEntity& player) {
    const Math::Vec3d& v = player.getVelocity();
    std::printf("%s %d %.10f %.10f %.10f %.10f %.10f %.10f %.10f %.10f %d\n",
                scenario, tick, player.getX(), player.getY(), player.getZ(),
                v.x, v.y, v.z, player.getYaw(), player.getPitch(),
                player.isOnGround() ? 1 : 0);
}

struct Scenario {
    const char* name;
    bool forward;
    bool sprint;
    bool jump;
    bool look;
    int ticks;
    double spawnX = kSpawnX;
    double spawnZ = kSpawnZ;
    float yaw = 0.0f;
    double spawnY = static_cast<double>(kGroundTop);
    // Ticks with no input before the scripted input starts — lets the
    // player settle on the ground so fall speed accumulates (vanilla
    // gravity runs every tick, even while onGround).
    int idleTicks = 0;
};

void runScenario(const Scenario& s) {
    auto world = ClientWorld(makeFlatWorld());
    ClientPlayerEntity player("Sim", 1);
    player.setPosition(s.spawnX, s.spawnY, s.spawnZ, s.yaw, 0.0f);
    std::printf("SCENARIO %s\n", s.name);
    // Mouse deltas scripted per tick for the look scenario: sweep right and
    // down, then back — exercises yaw wrap and pitch clamp.
    for (int tick = 0; tick < s.ticks; ++tick) {
        const bool active = tick >= s.idleTicks;
        if (s.look && active) {
            const double phase = static_cast<double>((tick - s.idleTicks) % 40);
            const double dx = phase < 20 ? 13.7 : -13.7;
            const double dy = phase < 20 ? -9.3 : 9.3;
            // Java default mouseSensitivity = 0.5, no invert.
            player.look(dx, dy, 0.5, false);
        }
        player.setInput(active && s.forward, false, false, false,
                        active && s.jump, false, active && s.sprint);
        player.tickMovement(world);
        printState(s.name, tick, player);
    }
}

} // namespace

int runMovementTest() {
    const Scenario scenarios[] = {
        {"walk", true, false, false, false, 200},
        {"run", true, true, false, false, 200},
        {"jump", true, false, true, false, 200},
        {"run-jump", true, true, true, false, 200},
        {"look", false, false, false, true, 120},
        // Walk +x (yaw=-90) across the slab strip, then -x (yaw=+90)
        // across the sawtooth stairs and the two-level staircase —
        // exercises step assist and partial-height collision.
        {"slab", true, false, false, false, 250, 95.5, 80.5, -90.0f},
        {"run-slabs", true, true, false, false, 250, 95.5, 80.5, -90.0f},
        {"stairs", true, false, false, false, 300, 160.5, 80.5, 90.0f},
        {"run-stairs", true, true, false, false, 300, 160.5, 80.5, 90.0f},
        {"staircase", true, false, true, false, 350, 160.5, 115.5, 90.0f},
        {"run-staircase", true, true, true, false, 350, 160.5, 115.5, 90.0f},
        // Inner/outer stair corner geometry (facing=west, climbing -x).
        {"inner-stairs", true, false, false, false, 120, 100.5, 85.5, 90.0f},
        {"run-inner-stairs", true, true, false, false, 120, 100.5, 85.5, 90.0f},
        {"outer-stairs", true, false, false, false, 120, 80.5, 85.5, 90.0f},
        {"run-outer-stairs", true, true, false, false, 120, 80.5, 85.5, 90.0f},
        // Falling onto partial-height blocks — reproduces the "clip into
        // half block while falling" report. Bottom slab top = 64.5,
        // top slab top = 65.0.
        {"fall-slab", false, false, false, false, 100, 115.5, 80.5, 0.0f, 68.0},
        {"fall-topslab", false, false, false, false, 100, 130.5, 80.5, 0.0f, 68.0},
        {"fall-slab-drift", true, false, false, false, 100, 100.5, 80.5, -90.0f, 66.0},
        {"fall-stairs", false, false, false, false, 100, 145.5, 80.5, 0.0f, 68.0},
        // Walk off a 1-block ledge after standing still: vy converges to
        // ~-3.9 on the ground, so the drop should land in ~1 tick (vanilla).
        {"ledge-drop", true, false, false, false, 230, 160.5, 51.5, -90.0f,
         static_cast<double>(kGroundTop) + 1.0, 150},
        // Same ledge but walking immediately (vy still ~0): normal
        // accelerating fall for comparison.
        {"ledge-drop-early", true, false, false, false, 80, 160.5, 51.5,
         -90.0f, static_cast<double>(kGroundTop) + 1.0, 0},
    };
    for (const auto& s : scenarios) runScenario(s);
    return 0;
}

} // namespace client
