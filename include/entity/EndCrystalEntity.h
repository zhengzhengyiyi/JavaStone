#pragma once

#include "entity/PassiveAnimalEntity.h"

#include <array>
#include <optional>

namespace entity {

/**
 * EndCrystalEntity — Java's EnderCrystalEntity (entity/decoration).
 *
 * A stationary decoration perched on End spike caps: no movement AI, no
 * gravity, no despawn. Carries the SHOW_BOTTOM tracked data (whether the
 * renderer draws the base plate — true on bedrock mounts, false for
 * player-placed crystals) and the optional BEAM_TARGET BlockPos used by
 * Java's crystal-beam renderer.
 */
class EndCrystalEntity final : public PassiveAnimalEntity {
public:
    EndCrystalEntity(int typeId, std::int32_t id, double x, double y, double z);

    // No AI, no physics — Java EnderCrystalEntity is a pure decoration.
    void tick() override;
    void tickWithCollision(const std::function<bool(const Math::Box&)>& collides,
                           const ai::AiContext& context = {}) override;

    // Java SHOW_BOTTOM tracked data (default true; EndCrystalItem.useOnBlock
    // clears it for player-placed crystals).
    bool getShowBottom() const { return showBottom_; }
    void setShowBottom(bool show) { showBottom_ = show; }

    // Java BEAM_TARGET: the BlockPos the crystal's beam points at
    // (EnderDragonFight sets it to the fountain for spike crystals).
    void setBeamTarget(int x, int y, int z) { beamTarget_ = std::array<int, 3>{x, y, z}; }
    void clearBeamTarget() { beamTarget_.reset(); }
    const std::optional<std::array<int, 3>>& getBeamTarget() const { return beamTarget_; }

private:
    bool showBottom_ = true;
    std::optional<std::array<int, 3>> beamTarget_;
};

} // namespace entity
