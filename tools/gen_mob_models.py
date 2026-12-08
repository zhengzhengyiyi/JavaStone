#!/usr/bin/env python3
"""Generate assets/minecraft/entities/*.json mob models.

Coordinate conversion (verified against src/render/PassiveAnimalRenderer.cpp
appendPartFaces and the hand-authored zombie_villager.json):
  Java model space -> ours is a FULL inversion: Java (x,y,z) -> our
  (-x,-y,-z). Java entity models are authored feet-down-positive with the
  feet at FEET_PX pixels below the neck origin; our space is Y-up with the
  feet at y=0.

  part pivot p (px), cuboid c (px, relative to pivot):
    abs java = p + c
    our box = [-absMaxX/16, (FEET-absMaxY)/16, -absMaxZ/16] ..
              [-absMinX/16, (FEET-absMinY)/16, -absMinZ/16]
    our pivot = (-p.x/16, (FEET-p.y)/16, -p.z/16)

  uv = [textureOffsetU, textureOffsetV, cuboidWpx, cuboidHpx, cuboidDpx]
  (w/h/d are the cuboid's pixel dims; the renderer derives face regions).
"""
import json, os, sys

OUT = os.path.join(os.path.dirname(__file__), "..", "assets", "minecraft", "entities")

def part(pivot, cuboid, uv, tex=0, swing=None, inflate=0.0, rot=None):
    """pivot/cuboid in Java px. cuboid = (x0,y0,z0,x1,y1,z1) rel pivot."""
    return {"pivot": pivot, "cuboid": cuboid, "uv": uv, "tex": tex,
            "swing": swing, "inflate": inflate, "rot": rot}

def tocc(name, texture, texw, texh, parts, feet, radius, fn_name):
    """Emit a C++ EntityModel builder body (add() calls) for builtin()."""
    lines = []
    lines.append(f"EntityModel EntityModels::{fn_name}() {{")
    lines.append(f"    EntityModel m;")
    lines.append(f"    m.id = \"minecraft:{name}\";")
    texlist = texture if isinstance(texture, list) else [texture]
    lines.append("    m.textures = {" + ", ".join(f'"{t}"' for t in texlist) + "};")
    lines.append(f"    m.textureWidth = {texw};")
    lines.append(f"    m.textureHeight = {texh};")
    lines.append(f"    m.boundsRadius = {radius}f;")
    for p in parts:
        pv = p["pivot"]; c = p["cuboid"]; u, v, w, h, d = p["uv"]
        inf = p.get("inflate", 0.0)
        ax0, ay0, az0 = pv[0] + c[0] - inf, pv[1] + c[1] - inf, pv[2] + c[2] - inf
        ax1, ay1, az1 = pv[0] + c[3] + inf, pv[1] + c[4] + inf, pv[2] + c[5] + inf
        box = [-ax1 / 16.0, (feet - ay1) / 16.0, -az1 / 16.0,
               -ax0 / 16.0, (feet - ay0) / 16.0, -az0 / 16.0]
        box = [min(box[0], box[3]), min(box[1], box[4]), min(box[2], box[5]),
               max(box[0], box[3]), max(box[1], box[4]), max(box[2], box[5])]
        bw = [round(x, 6) for x in box]
        # uv dims include inflate padding
        uw = int(w + 2 * inf + 0.5); uh = int(h + 2 * inf + 0.5); ud = int(d + 2 * inf + 0.5)
        tex = p.get("tex", 0)
        swing = p.get("swing")
        lp = "-1.0f" if swing is None else f"{swing:.6f}f"
        # pivot in our space (only meaningful for swing/rot parts, but
        # harmless to always emit — add() defaults ignore it otherwise)
        px = round(-pv[0] / 16.0, 6); py = round((feet - pv[1]) / 16.0, 6); pz = round(-pv[2] / 16.0, 6)
        rot = p.get("rot")
        rotargs = ""
        if rot:
            rotargs = f", {rot[0]:.4f}f, {rot[1]:.4f}f, {rot[2]:.4f}f"
        lines.append(
            f"    add(m, {bw[0]}, {bw[1]}, {bw[2]}, {bw[3]}, {bw[4]}, {bw[5]},"
            f" {int(u)}, {int(v)}, {uw}, {uh}, {ud}, {tex}, {lp},"
            f" {px}f, {py}f, {pz}f{rotargs});")
    lines.append("    finish(m);")
    lines.append("    return m;")
    lines.append("}")
    return "\n".join(lines)


def emit(name, texture, texw, texh, parts, feet, radius=1.0):
    out_parts = []
    for p in parts:
        pv = p["pivot"]; c = p["cuboid"]; u, v, w, h, d = p["uv"]
        inf = p.get("inflate", 0.0)
        ax0, ay0, az0 = pv[0] + c[0] - inf, pv[1] + c[1] - inf, pv[2] + c[2] - inf
        ax1, ay1, az1 = pv[0] + c[3] + inf, pv[1] + c[4] + inf, pv[2] + c[5] + inf
        box = [-ax1 / 16.0, (feet - ay1) / 16.0, -az1 / 16.0,
               -ax0 / 16.0, (feet - ay0) / 16.0, -az0 / 16.0]
        # normalize min/max (inflate can flip nothing, but be safe)
        box = [min(box[0], box[3]), min(box[1], box[4]), min(box[2], box[5]),
               max(box[0], box[3]), max(box[1], box[4]), max(box[2], box[5])]
        entry = {
            "box": [round(x, 6) for x in box],
            # uv w/h/d include the 2*inflate padding (villager.json
            # convention: brim cuboid 8x12x8 +0.5 -> uv 9x13x9).
            "uv": [int(u), int(v), int(w + 2 * inf + 0.5),
                   int(h + 2 * inf + 0.5), int(d + 2 * inf + 0.5)],
        }
        if p.get("tex", 0):
            entry["tex"] = p["tex"]
        if p.get("swing") is not None:
            entry["swing"] = round(p["swing"], 6)
            # swing pivot: the part's own pivot in our space
            entry["pivot"] = [round(-pv[0] / 16.0, 6),
                              round((feet - pv[1]) / 16.0, 6),
                              round(-pv[2] / 16.0, 6)]
        if p.get("rot"):
            entry["rot"] = [round(r, 4) for r in p["rot"]]
        out_parts.append(entry)
    doc = {
        "textureWidth": texw,
        "textureHeight": texh,
        "boundsRadius": radius,
        "textures": texture if isinstance(texture, list) else [texture],
        "parts": out_parts,
    }
    path = os.path.join(OUT, name + ".json")
    with open(path, "w") as f:
        json.dump(doc, f, indent=2)
    print("wrote", path, f"({len(out_parts)} parts)")

# ---------- shared biped builders ----------

def biped_standard(feet=24):
    """Java BipedEntityModel default proportions (zombie/husk/drowned).
    Arm/leg swing phases ported from BipedEntityModel.setAngles: each arm
    is opposite-phase to its same-side leg (rightArm w/ leftLeg)."""
    return [
        part((0, 0, 0), (-4, -8, -4, 4, 0, 4), (0, 0, 8, 8, 8)),          # head
        part((0, 0, 0), (-4, -8, -4, 4, 0, 4), (32, 0, 8, 8, 8), inflate=0.5),  # helmet
        part((0, 0, 0), (-4, 0, -2, 4, 12, 2), (16, 16, 8, 12, 4)),       # torso
        part((-5, 2, 0), (-3, -2, -2, 1, 10, 2), (40, 16, 4, 12, 4), swing=3.14159265),  # right arm
        part((5, 2, 0), (-1, -2, -2, 3, 10, 2), (40, 16, 4, 12, 4), swing=0.0),           # left arm
        part((-1.9, 12, 0), (-2, 0, -2, 2, 12, 2), (0, 16, 4, 12, 4), swing=0.0),  # right leg
        part((1.9, 12, 0), (-2, 0, -2, 2, 12, 2), (0, 16, 4, 12, 4), swing=3.14159265),  # left leg
    ]

def biped_slim(feet=24):
    """Java SkeletonEntityModel slim limbs (skeleton/stray/wither)."""
    return [
        part((0, 0, 0), (-4, -8, -4, 4, 0, 4), (0, 0, 8, 8, 8)),
        part((0, 0, 0), (-4, -8, -4, 4, 0, 4), (32, 0, 8, 8, 8), inflate=0.5),
        part((0, 0, 0), (-4, 0, -2, 4, 12, 2), (16, 16, 8, 12, 4)),
        part((-5, 2, 0), (-1, -2, -1, 1, 10, 1), (40, 16, 2, 12, 2), swing=3.14159265),
        part((5, 2, 0), (-1, -2, -1, 1, 10, 1), (40, 16, 2, 12, 2), swing=0.0),
        part((-2, 12, 0), (-1, 0, -1, 1, 12, 1), (0, 16, 2, 12, 2), swing=0.0),
        part((2, 12, 0), (-1, 0, -1, 1, 12, 1), (0, 16, 2, 12, 2), swing=3.14159265),
    ]

def biped_illager(feet=24):
    """Java IllagerEntityModel (pillager/vindicator/evoker/illusioner)."""
    return [
        part((0, 0, 0), (-4, -10, -4, 4, 0, 4), (0, 0, 8, 10, 8)),       # head
        part((0, 0, 0), (-4, -10, -4, 4, 2, 4), (32, 0, 8, 12, 8), inflate=0.5),  # brim
        part((0, -2, 0), (-1, -1, -6, 1, 3, -4), (24, 0, 2, 4, 2)),      # nose
        part((0, 0, 0), (-4, 0, -3, 4, 12, 3), (16, 20, 8, 12, 6)),      # torso
        part((0, 0, 0), (-4, 0, -3, 4, 18, 3), (0, 38, 8, 18, 6), inflate=0.5),   # robe
        # robe sleeves + hands (arms group pivot y=2)
        part((0, 2, 0), (-8, -2, -2, -4, 6, 2), (44, 22, 4, 8, 4)),
        part((0, 2, 0), (4, -2, -2, 8, 6, 2), (44, 22, 4, 8, 4)),
        part((0, 2, 0), (-4, 2, -2, 4, 6, 2), (40, 38, 8, 4, 4)),
        # real arms (children of the arms group -> abs pivot y=4)
        part((-5, 4, 0), (-3, -2, -2, 1, 10, 2), (40, 46, 4, 12, 4), swing=3.14159265),
        part((5, 4, 0), (-1, -2, -2, 3, 10, 2), (40, 46, 4, 12, 4), swing=0.0),
        part((-2, 12, 0), (-2, 0, -2, 2, 12, 2), (0, 22, 4, 12, 4), swing=0.0),
        part((2, 12, 0), (-2, 0, -2, 2, 12, 2), (0, 22, 4, 12, 4), swing=3.14159265),
    ]

def biped_vex(feet=24):
    """Java VexEntityModel: biped + membrane wings (vex.png 64x64)."""
    parts = [
        part((0, 0, 0), (-4, -8, -4, 4, 0, 4), (0, 0, 8, 8, 8)),
        part((0, 0, 0), (-4, 0, -2, 4, 12, 2), (16, 16, 8, 12, 4)),
        part((-5, 2, 0), (-3, -2, -2, 1, 10, 2), (40, 16, 4, 12, 4)),
        part((5, 2, 0), (-1, -2, -2, 3, 10, 2), (40, 16, 4, 12, 4)),
        # rightLeg override: wide merged foot (32,0) 6x10x4
        part((-1.9, 12, 0), (-1, -1, -2, 5, 9, 2), (32, 0, 6, 10, 4), swing=0.0),
        part((1.9, 12, 0), (-1, -1, -2, 5, 9, 2), (32, 0, 6, 10, 4), swing=3.14159265),
        # wings: children of torso (pivot 0,0,0); 20x12x1 membranes
        part((0, 0, 0), (-20, 0, 0, 0, 12, 1), (0, 32, 20, 12, 1)),
        part((0, 0, 0), (0, 0, 0, 20, 12, 1), (0, 32, 20, 12, 1)),
    ]
    return parts

def spider_parts(feet=19):
    """Java SpiderEntityModel: body + 8 legs (spider/cave_spider 64x32)."""
    parts = [
        part((0, 15, 0), (-3, -3, -3, 3, 3, 3), (0, 0, 6, 6, 6)),       # head
        part((0, 15, -3), (-4, -4, -8, 4, 4, 0), (32, 4, 8, 8, 8)),     # thorax
        part((0, 15, 9), (-5, -4, -6, 5, 4, 6), (0, 12, 10, 8, 12)),    # abdomen
    ]
    # 4 leg pairs at z = 2,1,0,-1; left pivot x=-4 cuboid extends -15..1,
    # right pivot x=4 cuboid -1..15. Phases alternate per pair (Java
    # SpiderEntityModel.setAngles: 0, pi, pi/2, 3pi/2 groups). Static
    # rot splays legs up/out like Java's roll/yaw base pose; our +x legs
    # (Java pivot -4) need opposite roll sign to the -x legs.
    phases = [0.0, 3.1415927, 1.5707963, 4.712389]
    # (row z, yawDeg, rollDegJava) — yaw splays fore/aft, roll lifts.
    rows = [(2, 20.0, 40.0), (1, 10.0, 30.0), (0, -10.0, 30.0), (-1, -20.0, 40.0)]
    for i, (z, yawDeg, rollDeg) in enumerate(rows):
        # Java roll rotates about Z(down-positive); our rotZ is about
        # up-positive Z -> negate. Yaw about Y likewise negated.
        rot_l = (0.0, -yawDeg, -rollDeg)
        rot_r = (0.0, yawDeg, rollDeg)
        parts.append(part((-4, 15, z), (-15, -1, -1, 1, 1, 1), (18, 0, 16, 2, 2),
                          swing=phases[i], rot=rot_l))
        parts.append(part((4, 15, z), (-1, -1, -1, 15, 1, 1), (18, 0, 16, 2, 2),
                          swing=phases[i] + 3.14159265, rot=rot_r))
    return parts

def creeper_parts(feet=24):
    """Java CreeperEntityModel (creeper.png 64x32)."""
    return [
        part((0, 6, 0), (-4, -8, -4, 4, 0, 4), (0, 0, 8, 8, 8)),        # head
        part((0, 6, 0), (-4, -8, -4, 4, 0, 4), (32, 0, 8, 8, 8), inflate=0.5),  # overlay
        part((0, 6, 0), (-4, 0, -2, 4, 12, 2), (16, 16, 8, 12, 4)),     # body
        part((-2, 18, 4), (-2, 0, -2, 2, 6, 2), (0, 16, 4, 6, 4), swing=0.0),
        part((2, 18, 4), (-2, 0, -2, 2, 6, 2), (0, 16, 4, 6, 4), swing=3.14159265),
        part((-2, 18, -4), (-2, 0, -2, 2, 6, 2), (0, 16, 4, 6, 4), swing=3.14159265),
        part((2, 18, -4), (-2, 0, -2, 2, 6, 2), (0, 16, 4, 6, 4), swing=0.0),
    ]

def slime_parts(feet=24):
    """SlimeEntityModel outer cube + face details (slime.png 64x32)."""
    return [
        part((0, 0, 0), (-4, 16, -4, 4, 24, 4), (0, 0, 8, 8, 8)),       # outer cube
        part((0, 0, 0), (-3.25, 18, -3.5, -1.25, 20, -1.5), (32, 0, 2, 2, 2)),
        part((0, 0, 0), (1.25, 18, -3.5, 3.25, 20, -1.5), (32, 4, 2, 2, 2)),
        part((0, 0, 0), (0, 21, -3.5, 1, 22, -2.5), (32, 8, 1, 1, 1)),
    ]

def magma_cube_parts(feet=24):
    """MagmaCubeEntityModel: 8 stacked plates + inner cube."""
    uvs = [(0, 0), (0, 1), (24, 10), (24, 19), (0, 4), (0, 5), (0, 6), (0, 7)]
    parts = [part((0, 0, 0), (-2, 18, -2, 2, 22, 2), (0, 16, 4, 4, 4))]
    for i, uv in enumerate(uvs):
        parts.append(part((0, 0, 0), (-4, 16 + i, -4, 4, 17 + i, 4), uv + (8, 1, 8)))
    return parts

def phantom_parts(feet=2):
    """PhantomEntityModel: body + wings + tail + head (phantom.png 64x64).
    Java child pivots are baked to absolute coords."""
    return [
        part((0, 0, 0), (-3, -2, -8, 2, 1, 1), (0, 8, 5, 3, 9)),         # body
        part((0, 1, -7), (-4, -2, -5, 3, 1, 0), (0, 0, 7, 3, 5)),       # tail
        part((2, -2, -8), (0, 0, 0, 6, 2, 1), (23, 12, 6, 2, 9)),       # wing R inner
        part((8, -2, -8), (0, 0, 0, 13, 1, 1), (16, 24, 13, 1, 9)),     # wing R outer
        part((-3, -2, -8), (-6, 0, 0, 0, 2, 1), (23, 12, 6, 2, 9)),     # wing L inner
        part((-9, -2, -8), (-13, 0, 0, 0, 1, 1), (16, 24, 13, 1, 9)),   # wing L outer
        part((0, -2, 1), (-2, 0, 0, 1, 2, 6), (3, 20, 3, 2, 6)),        # head
        part((0, -1.5, 7), (-1, 0, 0, 0, 1, 6), (4, 29, 1, 1, 6)),      # beak
    ]

def ravager_parts(feet=24):
    """RavagerEntityModel approximation (ravager.png 128x128)."""
    return [
        part((0, -7, -1.5), (-5, -1, -18, 5, 9, 0), (68, 73, 10, 10, 18)),  # neck
        part((0, 16, -17), (-8, -20, -14, 8, 0, 2), (0, 0, 16, 20, 16)),    # head
        part((0, 16, -17), (-2, -6, -18, 2, 2, -14), (0, 0, 4, 8, 4)),      # snout
        part((-10, -14, -8), (0, -14, -2, 2, 0, 2), (74, 55, 2, 14, 4)),    # horn L
        part((8, -14, -8), (0, -14, -2, 2, 0, 2), (74, 55, 2, 14, 4)),      # horn R
        part((0, -2, 2), (-8, 0, -16, 8, 3, 0), (0, 36, 16, 3, 16)),        # neck top
        part((0, 1, 2), (-7, -10, -7, 7, 7, 15), (0, 55, 14, 16, 20)),      # body
        part((0, 1, 2), (-6, 6, -7, 6, 20, 13), (0, 91, 12, 13, 18)),       # belly
        # legs: pivots (+-8,-13,18)/(+-8,-13,-5), cuboid 8x37x8 (96,0)/(64,0)
        part((-8, -13, 18), (-4, 0, -4, 4, 37, 8), (96, 0, 8, 37, 8), swing=3.14159265),
        part((8, -13, 18), (-4, 0, -4, 4, 37, 8), (96, 0, 8, 37, 8), swing=0.0),
        part((-8, -13, -5), (-4, 0, -4, 4, 37, 8), (64, 0, 8, 37, 8), swing=0.0),
        part((8, -13, -5), (-4, 0, -4, 4, 37, 8), (64, 0, 8, 37, 8), swing=3.14159265),
    ]

def witch_parts():
    """WitchEntityModel = VillagerResemblingModel (64x128 witch.png) +
    witch hat pieces. Body parts reuse the villager geometry with the
    shared texture offsets; witch.png keeps them in the same spots."""
    return [
        # head (0,0) 8x10x8
        part((0, 0, 0), (-4, -10, -4, 4, 0, 4), (0, 0, 8, 10, 8)),
        # nose (24,0) 2x4x2 at pivot (0,-2,0)
        part((0, -2, 0), (-1, -1, -6, 1, 3, -4), (24, 0, 2, 4, 2)),
        # torso (16,20) 8x12x6
        part((0, 0, 0), (-4, 0, -3, 4, 12, 3), (16, 20, 8, 12, 6)),
        # robe overlay (0,38) 8x18x6 +0.5
        part((0, 0, 0), (-4, 0, -3, 4, 18, 3), (0, 38, 8, 18, 6), inflate=0.5),
        # arms group (44,22)/(40,38) at pivot (0,2,0)
        part((0, 2, 0), (-8, -2, -2, -4, 6, 2), (44, 22, 4, 8, 4)),
        part((0, 2, 0), (4, -2, -2, 8, 6, 2), (44, 22, 4, 8, 4)),
        part((0, 2, 0), (-4, 2, -2, 4, 6, 2), (40, 38, 8, 4, 4)),
        # legs (0,22) 4x12x4
        part((-2, 12, 0), (-2, 0, -2, 2, 12, 2), (0, 22, 4, 12, 4), swing=0.0),
        part((2, 12, 0), (-2, 0, -2, 2, 12, 2), (0, 22, 4, 12, 4), swing=3.14159265),
        # ---- witch extras (WitchEntityModel) ----
        # mole on nose (0,0) 1x1x1 pivot (0,-2,0)
        part((0, -2, 0), (0, 3, -6.75, 1, 4, -5.75), (0, 0, 1, 1, 1)),
        # hat top overlay (0,64) 10x2x10 pivot (-5,-10,-5)
        part((-5, -10.03125, -5), (0, 0, 0, 10, 2, 10), (0, 64, 10, 2, 10)),
        # hat brim (0,76) 7x4x7 pivot (1.75,-4,2)
        part((1.75, -4, 2), (0, 0, 0, 7, 4, 7), (0, 76, 7, 4, 7)),
        # hat crown (0,87) 4x4x4 same pivot
        part((1.75, -4, 2), (0, 0, 0, 4, 4, 4), (0, 87, 4, 4, 4)),
        # hat tip (0,95) 1x2x1 +0.25 pivot (1.75,-2,2)
        part((1.75, -2, 2), (0, 0, 0, 1, 2, 1), (0, 95, 1, 2, 1), inflate=0.25),
    ]

CPP_OUT = os.path.join(os.path.dirname(__file__), "mob_models.inc")

def main():
    if "--cpp" in sys.argv:
        blocks = []
        T = "minecraft/textures/entity/"
        jobs = [
            ("zombie", T + "zombie/zombie.png", 64, 64, biped_standard(), 24, 0.7, "zombieModel"),
            ("husk", T + "zombie/husk.png", 64, 64, biped_standard(), 24, 0.7, "huskModel"),
            ("drowned", [T + "zombie/drowned.png", T + "zombie/drowned_outer_layer.png"],
             64, 64, biped_standard(), 24, 0.7, "drownedModel"),
            ("skeleton", T + "skeleton/skeleton.png", 64, 32, biped_slim(), 24, 0.6, "skeletonModel"),
            ("wither_skeleton", T + "skeleton/wither_skeleton.png", 64, 32,
             biped_slim(), 24, 0.6, "witherSkeletonModel"),
            ("stray", [T + "skeleton/stray.png", T + "skeleton/stray_overlay.png"],
             64, 32, biped_slim() + [dict(p, tex=1, inflate=0.4) for p in biped_slim()],
             24, 0.6, "strayModel"),
        ]
        for name in ["pillager", "vindicator", "evoker", "illusioner"]:
            jobs.append((name, T + "illager/" + name + ".png", 64, 64,
                         biped_illager(), 24, 0.8, name + "Model"))
        jobs += [
            ("vex", T + "illager/vex.png", 64, 64, biped_vex(), 24, 0.8, "vexModel"),
            ("ravager", T + "illager/ravager.png", 128, 128, ravager_parts(), 24, 1.6, "ravagerModel"),
            ("creeper", T + "creeper/creeper.png", 64, 32, creeper_parts(), 24, 0.7, "creeperModel"),
            ("spider", T + "spider/spider.png", 64, 32, spider_parts(), 19, 1.2, "spiderModel"),
            ("cave_spider", T + "spider/cave_spider.png", 64, 32, spider_parts(), 19, 0.8, "caveSpiderModel"),
            ("slime", T + "slime/slime.png", 64, 32, slime_parts(), 24, 0.6, "slimeModel"),
            ("magma_cube", T + "slime/magmacube.png", 64, 32, magma_cube_parts(), 24, 0.6, "magmaCubeModel"),
            ("witch", T + "witch.png", 64, 128, witch_parts(), 24, 0.7, "witchModel"),
            ("phantom", T + "phantom.png", 64, 64, phantom_parts(), 2, 1.6, "phantomModel"),
        ]
        with open(CPP_OUT, "w") as f:
            f.write("\n\n".join(tocc(*j) for j in jobs))
            f.write("\n")
        print("wrote", CPP_OUT)
        return
    os.makedirs(OUT, exist_ok=True)
    T = "minecraft/textures/entity/"
    # Biped 64x64 family
    emit("zombie", T + "zombie/zombie.png", 64, 64, biped_standard(), 24, 0.7)
    emit("husk", T + "zombie/husk.png", 64, 64, biped_standard(), 24, 0.7)
    emit("drowned", [T + "zombie/drowned.png", T + "zombie/drowned_outer_layer.png"],
         64, 64, biped_standard(), 24, 0.7)
    # Slim biped 64x32 family
    emit("skeleton", T + "skeleton/skeleton.png", 64, 32, biped_slim(), 24, 0.6)
    emit("wither_skeleton", T + "skeleton/wither_skeleton.png", 64, 32,
         biped_slim(), 24, 0.6)
    # Stray: skeleton body + frost overlay as second texture
    overlay = []
    for p in biped_slim():
        q = dict(p); q["tex"] = 1; q["inflate"] = 0.4
        overlay.append(q)
    emit("stray", [T + "skeleton/stray.png", T + "skeleton/stray_overlay.png"],
         64, 32, biped_slim() + overlay, 24, 0.6)
    # Illagers share IllagerEntityModel geometry
    for name in ["pillager", "vindicator", "evoker", "illusioner"]:
        emit(name, T + "illager/" + name + ".png", 64, 64,
             biped_illager(), 24, 0.8)
    emit("vex", T + "illager/vex.png", 64, 64, biped_vex(), 24, 0.8)
    emit("ravager", T + "illager/ravager.png", 128, 128, ravager_parts(), 24, 1.6)
    emit("creeper", T + "creeper/creeper.png", 64, 32, creeper_parts(), 24, 0.7)
    emit("spider", T + "spider/spider.png", 64, 32, spider_parts(), 19, 1.2)
    emit("cave_spider", T + "spider/cave_spider.png", 64, 32, spider_parts(), 19, 0.8)
    emit("slime", T + "slime/slime.png", 64, 32, slime_parts(), 24, 0.6)
    emit("magma_cube", T + "slime/magmacube.png", 64, 32, magma_cube_parts(), 24, 0.6)
    emit("witch", T + "witch.png", 64, 128, witch_parts(), 24, 0.7)
    emit("phantom", T + "phantom.png", 64, 64, phantom_parts(), 2, 1.6)
    # drowned: single texture for now (outer layer is a separate pass we
    # don't model yet — keep the second texture slot for future use)

if __name__ == "__main__":
    main()
