#pragma once

#include <vector>

namespace entity {
class PassiveAnimalEntity;
}

namespace Render {

/**
 * DragonModel is a C++ port of Java's DragonEntityModel
 * (net.minecraft.client.render.entity.model.DragonEntityModel, 1.15.2).
 *
 * Unlike the flat JSON entity models, the dragon is a hierarchy of
 * ModelParts whose pivots/rotations are recomputed every frame from the
 * entity's (yaw, y) position history — the same data Java's
 * EnderDragonEntity keeps in field_7026 — plus the field_7030 flap
 * phase. The neck and tail chains, wing flap, jaw, body roll into
 * turns, and leg pose all follow the Java render() math.
 *
 * Output vertices use the same 9-float layout as
 * PassiveAnimalRenderer (position3 + uv2 + legPhase + legPivot3) with
 * legPhase = -1 (rigid); positions are in entity-local BLOCKS with +Y
 * up and +Z forward, matching the other entity models.
 */
class DragonModel {
public:
    DragonModel();

    /** Axis-aligned box in entity-local blocks (+Y up, +Z forward). */
    struct LocalBox {
        float x1, y1, z1, x2, y2, z2;
    };

    /**
     * Appends this frame's dragon triangles to `vertices`. When
     * `partBoxes` is non-null, also appends one LocalBox per emitted
     * part instance (neck/tail chain segments, wings, legs, head, jaw)
     * — the data Java's F3+B hitbox pass draws as green part boxes.
     */
    void buildVertices(const entity::PassiveAnimalEntity& dragon,
                       std::vector<float>& vertices,
                       std::vector<LocalBox>* partBoxes = nullptr) const;

private:
    struct Cuboid {
        float x, y, z, w, h, d;   // pixels, relative to part origin
        int u, v;                 // texOffs, pixels
    };
    struct Part {
        std::vector<Cuboid> boxes;
        std::vector<int> children;
    };
    // Per-frame pose for one part (radians, Java ModelPart fields).
    struct Pose {
        float pivotX = 0.0f, pivotY = 0.0f, pivotZ = 0.0f;
        float pitch = 0.0f, yaw = 0.0f, roll = 0.0f;
    };

    void emitPart(int partIndex, const float* parentMatrix,
                  const Pose& pose, const std::vector<Pose>& poses,
                  std::vector<float>& vertices,
                  std::vector<LocalBox>* partBoxes) const;

    std::vector<Part> parts_;
};

} // namespace Render
