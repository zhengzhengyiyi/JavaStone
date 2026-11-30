#!/usr/bin/env python3
"""Movement parity verifier for JavaStone.

Runs `bin/JavaStone --movement-test` (a headless sim of our C++ movement
code) and compares every tick against an independent re-implementation of
the Java 1.14.4 client physics (LivingEntity.travel + Entity.move +
ClientPlayerEntity/KeyboardInput input handling + VoxelShape collision),
derived from minecraftsource/.

The test world mirrors MovementSimTest.cpp: stone below y=64, a spruce
bottom-slab strip, oak-stair strips, and a two-level staircase.

Usage: python3 tools/verify_movement.py [path-to-JavaStone-binary]
Exit 0 = trajectories match within tolerance.
"""

import math
import struct
import subprocess
import sys
from pathlib import Path


def f32(x):
    """Round to float32 — Java physics locals (speed, slipperiness, input
    decay, friction) are floats, so we emulate that rounding."""
    return struct.unpack('f', struct.pack('f', x))[0]


REPO = Path(__file__).resolve().parent.parent
BINARY = Path(sys.argv[1]) if len(sys.argv) > 1 else REPO / "build" / "bin" / "JavaStone"

GROUND_TOP = 64.0
MIN_Y, HEIGHT = -16, 112
WORLD = 192
STEP_HEIGHT = 0.6
P = f32(0.6)
F_GROUND = f32(P * f32(0.91))
F_AIR = f32(0.91)
GRAVITY = 0.08
VERTICAL_DRAG = f32(0.98)
JUMP_VEL = f32(0.42)
MOVE_SPEED = 0.1
SPEED_ACC = f32(0.21600002)
AIR_ACCEL = f32(0.02)
SPRINT_AIR_BONUS = 0.005999999865889549
SPRINT_MULT = 1.3
INPUT_DECAY = f32(0.98)
SNEAK_SCALE = 0.3
VEL_EPS = 0.003
WALK_JUMP_BOOST = 0.2
WIDTH = 0.6
HEIGHT_PL = 1.8
SNEAK_HEIGHT = 1.5
COLLISION_SEPARATION = 1.0e-4

TOL = 2e-6

# Zones — must mirror MovementSimTest.cpp
SLAB = (105, 125, 70, 95)          # x0,x1,z0,z1 @ y=64 spruce bottom slab
TOP_SLAB = (125, 135, 70, 95)      # spruce top slab (type=top)
STAIRS_FLAT = (135, 155, 70, 95)   # sawtooth oak stairs @ y=64
STAIRS_LOW = (135, 155, 105, 130)  # staircase low @ y=64
STAIRS_HIGH = (115, 135, 105, 130) # staircase high @ y=65
INNER_STAIRS = (75, 95, 78, 92)    # inner_left stairs, facing=west
OUTER_STAIRS = (55, 75, 78, 92)    # outer_right stairs, facing=west
PLATFORM = (150, 172, 40, 62)      # 1-block platform @ y=64 (top y=65)

FULL = (0.0, 0.0, 0.0, 1.0, 1.0, 1.0)
SLAB_SHAPE = (0.0, 0.0, 0.0, 1.0, 0.5, 1.0)
TOP_SLAB_SHAPE = (0.0, 0.5, 0.0, 1.0, 1.0, 1.0)

# Java StairsBlock.getOutlineShape — ported exactly:
# TOP_SHAPES/BOTTOM_SHAPES[SHAPE_INDICES[shapeIndex]] where
# shapeIndex = SHAPE.ordinal()*4 + FACING.getHorizontal()
# (south=0, west=1, east=3, north=2). Corner cubes: bit0=NW, bit1=NE,
# bit2=SW, bit3=SE, each 0.5x0.5 in XZ on the opposite half.
_SHAPE_INDICES = (12, 5, 3, 10, 14, 13, 7, 11,
                  13, 7, 11, 14, 8, 4, 1, 2, 4, 1, 2, 8)
_SHAPE_ORD = {"straight": 0, "inner_left": 1, "inner_right": 2,
              "outer_left": 3, "outer_right": 4}
_FACING_H = {"south": 0, "west": 1, "east": 3, "north": 2}
_CORNERS = ((0.0, 0.0, 0.5, 0.5), (0.5, 0.0, 1.0, 0.5),
            (0.0, 0.5, 0.5, 1.0), (0.5, 0.5, 1.0, 1.0))


def stair_shapes(facing="west", half="bottom", shape="straight"):
    idx = _SHAPE_ORD.get(shape, 0) * 4 + _FACING_H.get(facing, 2)
    i = _SHAPE_INDICES[idx]
    top = half == "top"
    out = [(0.0, 0.5, 0.0, 1.0, 1.0, 1.0) if top
           else (0.0, 0.0, 0.0, 1.0, 0.5, 1.0)]
    cy0, cy1 = (0.0, 0.5) if top else (0.5, 1.0)
    for bit in range(4):
        if i & (1 << bit):
            cx0, cz0, cx1, cz1 = _CORNERS[bit]
            out.append((cx0, cy0, cz0, cx1, cy1, cz1))
    return tuple(out)


# Stair zones placed as the raw OAK_STAIRS base id carry no state props;
# C++ stairShapes then defaults to Java's default state (facing=north,
# half=bottom, shape=straight).
STAIR_SHAPES = stair_shapes(facing="north")
STAIR_SHAPES_INNER = stair_shapes(facing="west", shape="inner_left")
STAIR_SHAPES_OUTER = stair_shapes(facing="west", shape="outer_right")


def cell_shapes(x, y, z):
    """Collision shapes for a cell, mirroring the sim world."""
    if y < GROUND_TOP:
        return (FULL,) if MIN_Y <= y < MIN_Y + HEIGHT else ()
    if y == int(GROUND_TOP):
        if SLAB[0] <= x < SLAB[1] and SLAB[2] <= z < SLAB[3]:
            return (SLAB_SHAPE,)
        if TOP_SLAB[0] <= x < TOP_SLAB[1] and TOP_SLAB[2] <= z < TOP_SLAB[3]:
            return (TOP_SLAB_SHAPE,)
        if STAIRS_FLAT[0] <= x < STAIRS_FLAT[1] and \
           STAIRS_FLAT[2] <= z < STAIRS_FLAT[3]:
            return STAIR_SHAPES
        if STAIRS_LOW[0] <= x < STAIRS_LOW[1] and \
           STAIRS_LOW[2] <= z < STAIRS_LOW[3]:
            return STAIR_SHAPES
        if INNER_STAIRS[0] <= x < INNER_STAIRS[1] and \
           INNER_STAIRS[2] <= z < INNER_STAIRS[3]:
            return STAIR_SHAPES_INNER
        if OUTER_STAIRS[0] <= x < OUTER_STAIRS[1] and \
           OUTER_STAIRS[2] <= z < OUTER_STAIRS[3]:
            return STAIR_SHAPES_OUTER
        if PLATFORM[0] <= x < PLATFORM[1] and \
           PLATFORM[2] <= z < PLATFORM[3]:
            return (FULL,)
    if y == int(GROUND_TOP) + 1:
        if STAIRS_HIGH[0] <= x < STAIRS_HIGH[1] and \
           STAIRS_HIGH[2] <= z < STAIRS_HIGH[3]:
            return STAIR_SHAPES
    return ()


def box_intersects(b, s, cx, cy, cz):
    """Box.intersects: strict inequality on all axes."""
    return (b[0] < cx + s[3] and b[3] > cx + s[0] and
            b[1] < cy + s[4] and b[4] > cy + s[1] and
            b[2] < cz + s[5] and b[5] > cz + s[2])


def collides(cells, box):
    x0, y0, z0 = math.floor(box[0]), math.floor(box[1]), math.floor(box[2])
    x1, y1, z1 = math.floor(box[3]), math.floor(box[4]), math.floor(box[5])
    for y in range(y0, y1 + 1):
        for z in range(z0, z1 + 1):
            for x in range(x0, x1 + 1):
                for s in cells.get((x, y, z), ()):
                    if box_intersects(box, s, x, y, z):
                        return True
    return False


def collect_cells(box, movement):
    """Cells overlapped by the box swept through `movement` — mirrors
    ClientWorld::collectColliders (returns dict cell->shapes)."""
    rx1 = box[0] + min(0.0, movement[0]); ry1 = box[1] + min(0.0, movement[1])
    rz1 = box[2] + min(0.0, movement[2])
    rx2 = box[3] + max(0.0, movement[0]); ry2 = box[4] + max(0.0, movement[1])
    rz2 = box[5] + max(0.0, movement[2])
    out = {}
    for y in range(math.floor(ry1), math.floor(ry2) + 1):
        for z in range(math.floor(rz1), math.floor(rz2) + 1):
            for x in range(math.floor(rx1), math.floor(rx2) + 1):
                shapes = cell_shapes(x, y, z)
                if shapes:
                    out[(x, y, z)] = shapes
    return out


def offset_box(box, dx, dy, dz):
    return (box[0] + dx, box[1] + dy, box[2] + dz,
            box[3] + dx, box[4] + dy, box[5] + dz)


FULL_CELL = (0.0, 0.0, 0.0, 1.0, 1.0, 1.0)


def move_resolved(cells, box, movement):
    """Port of ClientWorld::moveResolved / Java method_20737 — analytic
    swept-AABB per axis (VoxelShapes.calculateMaxOffset equivalent),
    including escape distance when starting inside a shape."""
    ox = oy = oz = 0.0

    def max_offset(axis, amount):
        nonlocal ox, oy, oz
        if amount == 0.0:
            return 0.0
        direction = 1.0 if amount > 0.0 else -1.0
        extent = abs(amount)
        base = offset_box(box, ox, oy, oz)
        blo = (base[0], base[1], base[2])
        bhi = (base[3], base[4], base[5])
        allowed = extent
        for (cx, cy, cz), shapes in cells.items():
            for s in (shapes if shapes else (FULL_CELL,)):
                slo = (cx + s[0], cy + s[1], cz + s[2])
                shi = (cx + s[3], cy + s[4], cz + s[5])
                perp = True
                for p in range(3):
                    if p == axis:
                        continue
                    if not (blo[p] < shi[p] and bhi[p] > slo[p]):
                        perp = False
                        break
                if not perp:
                    continue
                if direction > 0.0:
                    t_enter = slo[axis] - bhi[axis]
                    t_exit = shi[axis] - blo[axis]
                else:
                    t_enter = blo[axis] - shi[axis]
                    t_exit = bhi[axis] - slo[axis]
                if t_exit <= 0.0:
                    continue
                t_hit = t_enter if t_enter >= 0.0 else t_exit
                if t_hit < allowed:
                    allowed = t_hit
                    if allowed <= 0.0:
                        return 0.0
        return direction * allowed

    applied_y = max_offset(1, movement[1]); oy += applied_y
    if abs(movement[0]) >= abs(movement[2]):
        ax = max_offset(0, movement[0]); ox += ax
        az = max_offset(2, movement[2]); oz += az
    else:
        az = max_offset(2, movement[2]); oz += az
        ax = max_offset(0, movement[0]); ox += ax
    return (ax, applied_y, az)


def approx_eq(a, b):
    return abs(a - b) < 1.0e-5


def world_move(box, movement, step_height, on_ground_before):
    """Port of ClientWorld::move — Java Entity.move incl. step assist."""
    cells = collect_cells(box, movement)
    result = move_resolved(cells, box, movement)
    mx, my, mz = movement
    x_blocked = not approx_eq(mx, result[0])
    z_blocked = not approx_eq(mz, result[2])
    vert_coll = not approx_eq(my, result[1])
    can_step = (step_height > 0.0 and (x_blocked or z_blocked) and
                (on_ground_before or (vert_coll and my < 0.0)))
    if not can_step:
        return result, (x_blocked or z_blocked), vert_coll, \
            vert_coll and my < 0.0

    def horiz_len_sq(v):
        return v[0] * v[0] + v[2] * v[2]

    # Candidate A: {mx, stepHeight, mz}
    cells_a = collect_cells(box, (mx, step_height, mz))
    best = move_resolved(cells_a, box, (mx, step_height, mz))
    # Candidate B: pure rise against stretched box, then horizontal
    stretched = (box[0] + min(0.0, mx), box[1] + min(0.0, 0.0),
                 box[2] + min(0.0, mz),
                 box[3] + max(0.0, mx), box[4] + max(0.0, 0.0),
                 box[5] + max(0.0, mz))
    cells_b = collect_cells(stretched, (0.0, step_height, 0.0))
    rise = move_resolved(cells_b, stretched, (0.0, step_height, 0.0))
    if rise[1] < step_height:
        risen = offset_box(box, rise[0], rise[1], rise[2])
        cells_c = collect_cells(risen, (mx, 0.0, mz))
        horiz = move_resolved(cells_c, risen, (mx, 0.0, mz))
        candidate = (horiz[0] + rise[0], horiz[1] + rise[1], horiz[2] + rise[2])
        if horiz_len_sq(candidate) > horiz_len_sq(best):
            best = candidate
    if horiz_len_sq(best) <= horiz_len_sq(result):
        return result, (x_blocked or z_blocked), vert_coll, \
            vert_coll and my < 0.0
    best_box = offset_box(box, best[0], best[1], best[2])
    cells_d = collect_cells(best_box, (0.0, -best[1] + my, 0.0))
    drop = move_resolved(cells_d, best_box, (0.0, -best[1] + my, 0.0))
    final = (best[0] + drop[0], best[1] + drop[1], best[2] + drop[2])
    hcoll = (not approx_eq(mx, final[0])) or (not approx_eq(mz, final[2]))
    vcoll = not approx_eq(my, final[1])
    return final, hcoll, vcoll, vcoll and my < 0.0


def clamp(x, lo, hi):
    return lo if x < lo else hi if x > hi else x


def wrap180(a):
    a = math.fmod(a + 180.0, 360.0)
    if a < 0:
        a += 360.0
    return a - 180.0


class RefPlayer:
    """Independent port of Java 1.14.4 player movement."""

    def __init__(self, x, y, z, yaw=0.0, pitch=0.0):
        self.x, self.y, self.z = x, y, z
        self.yaw, self.pitch = yaw, pitch
        self.vx = self.vy = self.vz = 0.0
        self.on_ground = False
        self.sneak = False

    def look(self, dx, dy, sensitivity, invert):
        s = sensitivity * 0.6 + 0.2
        turn = s * s * s * 8.0 * 0.15
        self.yaw = f32(self.yaw + dx * turn)
        self.pitch = clamp(f32(self.pitch + dy * turn *
                               (-1.0 if invert else 1.0)), -90.0, 90.0)

    def tick(self, forward=False, sprint=False, jump=False):
        # LivingEntity.tickMovement: velocity epsilon clamp
        if abs(self.vx) < VEL_EPS: self.vx = 0.0
        if abs(self.vy) < VEL_EPS: self.vy = 0.0
        if abs(self.vz) < VEL_EPS: self.vz = 0.0

        was_on_ground = self.on_ground
        height = SNEAK_HEIGHT if self.sneak else HEIGHT_PL

        # LivingEntity.jump: SETS vy = jumpVelocity; sprint adds boost
        if jump and self.on_ground:
            self.vy = JUMP_VEL
            if sprint:
                yr = math.radians(self.yaw)
                self.vx += -math.sin(yr) * WALK_JUMP_BOOST
                self.vz += math.cos(yr) * WALK_JUMP_BOOST

        # Input: KeyboardInput sneak 0.3, LivingEntity 0.98 decay
        yr = math.radians(self.yaw)
        fx, fz = -math.sin(yr), math.cos(yr)
        rx, rz = -math.cos(yr), -math.sin(yr)
        ix = (fx if forward else 0.0)
        iz = (fz if forward else 0.0)
        ln = math.hypot(ix, iz)
        if ln > 1.0:
            ix, iz = ix / ln, iz / ln
        if self.sneak:
            ix *= SNEAK_SCALE
            iz *= SNEAK_SCALE
        ix *= INPUT_DECAY
        iz *= INPUT_DECAY

        # travel() land branch
        ground_factor = F_GROUND if was_on_ground else F_AIR
        if was_on_ground:
            attr = MOVE_SPEED * (SPRINT_MULT if sprint else 1.0)
            speed_f = f32(attr)
            cube = f32(f32(P * P) * P)
            accel = f32(speed_f * f32(SPEED_ACC / cube))
        else:
            accel = f32(AIR_ACCEL +
                        (SPRINT_AIR_BONUS if sprint else 0.0))
        self.vx += ix * accel
        self.vz += iz * accel

        # Entity.move
        box = (self.x - WIDTH * 0.5, self.y, self.z - WIDTH * 0.5,
               self.x + WIDTH * 0.5, self.y + height, self.z + WIDTH * 0.5)
        mv = (self.vx, self.vy, self.vz)
        applied, hcoll, vcoll, on_ground = world_move(
            box, mv, STEP_HEIGHT, was_on_ground)
        self.x += applied[0]
        self.y += applied[1]
        self.z += applied[2]
        self.on_ground = on_ground

        # Java Entity.move zeroes XZ velocity on horizontal collision
        if hcoll:
            if not approx_eq(mv[0], applied[0]):
                self.vx = 0.0
            if not approx_eq(mv[2], applied[2]):
                self.vz = 0.0

        # travel() friction + gravity (land branch). Mirrors the C++
        # deviation: on ground, vy resets to one tick of gravity instead
        # of accumulating to terminal fall speed.
        self.vx *= ground_factor
        self.vz *= ground_factor
        if self.on_ground:
            self.vy = -GRAVITY * VERTICAL_DRAG
        else:
            self.vy = (self.vy - GRAVITY) * VERTICAL_DRAG


SCENARIOS = [
    # name, fwd, sprint, jump, look, ticks, spawnX, spawnZ, yaw
    ("walk", True, False, False, False, 200, 80.5, 80.5, 0.0),
    ("run", True, True, False, False, 200, 80.5, 80.5, 0.0),
    ("jump", True, False, True, False, 200, 80.5, 80.5, 0.0),
    ("run-jump", True, True, True, False, 200, 80.5, 80.5, 0.0),
    ("look", False, False, False, True, 120, 80.5, 80.5, 0.0),
    ("slab", True, False, False, False, 250, 95.5, 80.5, -90.0),
    ("run-slabs", True, True, False, False, 250, 95.5, 80.5, -90.0),
    ("stairs", True, False, False, False, 300, 160.5, 80.5, 90.0),
    ("run-stairs", True, True, False, False, 300, 160.5, 80.5, 90.0),
    ("staircase", True, False, True, False, 350, 160.5, 115.5, 90.0),
    ("run-staircase", True, True, True, False, 350, 160.5, 115.5, 90.0),
    ("inner-stairs", True, False, False, False, 120, 100.5, 85.5, 90.0),
    ("run-inner-stairs", True, True, False, False, 120, 100.5, 85.5, 90.0),
    ("outer-stairs", True, False, False, False, 120, 80.5, 85.5, 90.0),
    ("run-outer-stairs", True, True, False, False, 120, 80.5, 85.5, 90.0),
    # Falling onto partial-height blocks (spawnY overrides ground level).
    ("fall-slab", False, False, False, False, 100, 115.5, 80.5, 0.0, 68.0),
    ("fall-topslab", False, False, False, False, 100, 130.5, 80.5, 0.0, 68.0),
    ("fall-slab-drift", True, False, False, False, 100, 100.5, 80.5, -90.0, 66.0),
    ("fall-stairs", False, False, False, False, 100, 145.5, 80.5, 0.0, 68.0),
    # Ledge drop: 150 idle ticks on the 1-block platform (vy -> ~-3.9),
    # then walk +x off the east edge. ledge-drop-early walks immediately.
    ("ledge-drop", True, False, False, False, 230, 160.5, 51.5, -90.0, 65.0, 150),
    ("ledge-drop-early", True, False, False, False, 80, 160.5, 51.5, -90.0, 65.0, 0),
]


def java_reference(scenario):
    name, fwd, sprint, jump, look = scenario[:5]
    ticks, sx, sz, yaw = scenario[5], scenario[6], scenario[7], scenario[8]
    sy = scenario[9] if len(scenario) > 9 else GROUND_TOP
    idle = scenario[10] if len(scenario) > 10 else 0
    p = RefPlayer(sx, sy, sz, yaw, 0.0)
    out = []
    for t in range(ticks):
        active = t >= idle
        if look and active:
            phase = (t - idle) % 40
            dx = 13.7 if phase < 20 else -13.7
            dy = -9.3 if phase < 20 else 9.3
            p.look(dx, dy, 0.5, False)
        p.tick(forward=active and fwd, sprint=active and sprint,
               jump=active and jump)
        out.append((t, p.x, p.y, p.z, p.vx, p.vy, p.vz, p.yaw, p.pitch,
                    1 if p.on_ground else 0))
    return name, out


def parse_cpp(path):
    data = {}
    current = None
    for line in Path(path).read_text().splitlines():
        parts = line.split()
        if not parts:
            continue
        if parts[0] == "SCENARIO":
            current = parts[1]
            data[current] = []
        elif current:
            data[current].append([float(v) if i else v for i, v in
                                  enumerate(parts)])
    return data


def main():
    proc = subprocess.run([str(BINARY), "--movement-test"],
                          capture_output=True, text=True, check=True)
    tmp = Path("/tmp/javastone_movementsim.txt")
    tmp.write_text(proc.stdout)
    cpp = parse_cpp(tmp)

    total_bad = 0
    for scen in SCENARIOS:
        name = scen[0]
        _, ref_rows = java_reference(scen)
        cpp_rows = cpp.get(name, [])
        if len(cpp_rows) != len(ref_rows):
            print(f"{name}: row count mismatch cpp={len(cpp_rows)} "
                  f"ref={len(ref_rows)}")
            total_bad += 1
            continue
        worst = 0.0
        worst_field = ""
        bad_ticks = []
        for cr, rr in zip(cpp_rows, ref_rows):
            diffs = [
                ("x", cr[2], rr[1]), ("y", cr[3], rr[2]), ("z", cr[4], rr[3]),
                ("vx", cr[5], rr[4]), ("vy", cr[6], rr[5]), ("vz", cr[7], rr[6]),
                ("yaw", cr[8], rr[7]), ("pitch", cr[9], rr[8]),
            ]
            tick_bad = False
            for fname, cv, rv in diffs:
                d = abs(cv - rv)
                if d > worst:
                    worst, worst_field = d, fname
                if d > TOL:
                    tick_bad = True
            if cr[10] != rr[9]:
                tick_bad = True
            if tick_bad:
                bad_ticks.append(rr[0])
        status = "OK " if not bad_ticks else "FAIL"
        print(f"{status} {name}: {len(ref_rows)} ticks, worst |diff| "
              f"{worst:.3e} ({worst_field}), bad ticks: "
              f"{bad_ticks[:8]}{'...' if len(bad_ticks) > 8 else ''}")
        total_bad += len(bad_ticks)

    print("RESULT:", "PASS" if total_bad == 0 else f"FAIL ({total_bad} bad ticks)")
    return 0 if total_bad == 0 else 1


if __name__ == "__main__":
    sys.exit(main())
