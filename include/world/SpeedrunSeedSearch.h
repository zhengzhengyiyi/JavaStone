#pragma once

#include <cstdint>
#include <functional>

namespace world {

// Speedrun seed search behind the "Auto Speedrun Seed" toggle on the
// world-creation screen's Dimension Seeds dialog. It only FINDS seeds —
// the returned pair drives ordinary world generation; nothing is placed
// by hand.
//
// Criteria (distances measured from world origin ~ spawn):
//   Overworld: a village containing a smith house (weaponsmith /
//     tool smith / armorer) within 64 blocks, a desert temple within
//     64 blocks, at least one lava pool within 64 blocks, and a
//     stronghold within 500 blocks.
//   Nether:    a fortress and a bastion remnant within 64 blocks.
//   End:       always follows the Overworld seed (Java has one seed
//     for every dimension anyway).
struct SpeedrunSeedResult {
    std::int64_t overworldSeed = 0;
    std::int64_t netherSeed = 0;
};

class SpeedrunSeedSearch {
public:
    using ProgressFn = std::function<void(std::int64_t candidatesTried)>;
    using CancelFn = std::function<bool()>;

    // Blocking search — call on a worker thread. progress() fires
    // periodically with the number of Overworld candidates evaluated;
    // cancel() is polled between candidates and aborts with false.
    // Restores the previously active worldgen settings before returning.
    static bool find(SpeedrunSeedResult& out,
                     const ProgressFn& progress = {},
                     const CancelFn& cancel = {});

    // Individual predicates (also used by the --speedrun-test dev flag).
    static bool overworldSeedMatches(std::int64_t seed);
    static bool netherSeedMatches(std::int64_t seed);

    // Per-stage diagnostics for the --seedstats dev flag: which
    // criteria a seed passes, independently. expensive=false skips the
    // two block-volume scans (lava pool, iron chest) so cheap stages
    // can be sampled over many seeds quickly.
    struct StageResult {
        bool villageSmith = false;
        bool desertTemple = false;
        bool ruinedPortal = false;
        bool stronghold = false;
        bool lavaPool = false;   // expensive
        bool ironChest = false;  // expensive
        bool fortress = false;
        bool bastion = false;
    };
    static StageResult probeStages(std::int64_t overworldSeed,
                                   std::int64_t netherSeed,
                                   bool expensive);
};

} // namespace world
