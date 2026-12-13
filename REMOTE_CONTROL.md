# JavaStone Remote Control Protocol

JavaStone can expose a small text protocol on **localhost TCP** so external
scripts — including trained agents — can observe and drive the player while
the game keeps running normally. A human can keep playing with keyboard and
mouse at the same time; remote inputs are OR-ed with real inputs.

## Enabling

```
JavaStone --remote-control                # listens on 127.0.0.1:3000
JavaStone --remote-control --remote-port 4000
```

- `--remote-control` — enable the channel (off by default).
- `--remote-port <n>` — TCP port, default **3000**.

The socket binds to `127.0.0.1` only — it is not reachable from other
machines. Works in singleplayer and multiplayer; commands take effect while
inside a world (`InGameScreen`). At the title screen `ping`, `help` and
`quit` still answer; every other command returns `ERR not in a world`.

## Connecting

Plain TCP, one command per line (`\n` terminated). Every command produces
exactly one response line:

- `OK` or `OK <data>` on success
- `ERR <message>` on failure
- `help` returns a multi-line `OK commands: ...` block

While a world is loaded, JavaStone **also pushes telemetry**: every client
tick (~20/s) each connected socket receives one unsolicited line:

```
STATE tick=1234 x=.. y=.. z=.. yaw=.. pitch=.. onGround=0|1 health=.. food=..
      gamemode=.. sprint=0|1 sneak=0|1 held=<id>x<count>|empty
```

`tick` is a monotonically increasing counter — send `ping` and measure the
delta between your send time and the next `STATE`/`OK` arrival for latency.
Clients must treat lines starting with `STATE ` as telemetry, not responses.
No telemetry is sent at the title screen.

```python
import socket

s = socket.create_connection(("127.0.0.1", 3000))
f = s.makefile("rw")

def cmd(c):
    f.write(c + "\n"); f.flush()
    return f.readline().strip()

print(cmd("state"))        # OK x=... y=... z=... yaw=... ...
cmd("walkto -1700 -30")    # walk toward a point
print(cmd("pos"))
```

Multiple clients may connect simultaneously; each gets its own responses.
Commands execute once per client tick (~20 TPS), so round-trip latency is
roughly one tick (~50 ms worst case).

## Commands

### Per-tick input frame (primary protocol)

JavaStone is a **dumb input endpoint**: it applies whatever you send exactly
like real keyboard/mouse input — client-side only, producing normal movement
and action packets (including on a singleplayer integrated server). All
navigation, aiming and path math is the controller's job: read `STATE`,
decide which keys to hold, send one frame per tick.

```
in f=0 b=0 l=0 r=0 j=0 sn=0 sp=0 [yaw=.. pitch=.. | dyaw=.. dpitch=..]
   [atk=0|1 use=0|1] [click=l|r]
```

Send one line per tick (~20/s). Movement fields are **absolute** — an absent
key means off, so always send the full set:

| Field | Meaning |
|---|---|
| `f` `b` `l` `r` | W / S / A / D movement (forward, back, left, right) |
| `j` | jump (Space) |
| `sn` | sneak (Shift) |
| `sp` | sprint (Ctrl) |
| `yaw` `pitch` | absolute view angles, degrees |
| `dyaw` `dpitch` | view-angle deltas added to current |
| `atk` `use` | hold left / right mouse button (1 = held, repeats) |
| `click=l` `click=r` | single left / right click (edge-triggered) |

Aliases `forward back left right jump sneak sprint attack` also work, and
`input`/`frame` are accepted in place of `in`. Example agent loop:

```python
while True:
    st = parse_state(read_line())          # STATE tick=.. x=.. ...
    dx, dy = target[0] - st["x"], target[1] - st["z"]
    yaw = math.degrees(math.atan2(-dx, dy))
    cmd(f"in f=1 yaw={yaw:.1f} pitch=0")    # hold W, aim at target
```

`walkto`, `look_at`, `look`, `attack`, `use`, `forward`… remain available as
convenience commands, but the frame protocol is the intended interface.
An active `walkto` goal overrides the `f` key until it arrives or is
cancelled (`walkto off` / `stop`).

### Convenience commands

### Queries

| Command | Response |
|---|---|
| `ping` | `OK pong` |
| `pos` | `OK x=.. y=.. z=..` |
| `state` | `OK x=.. y=.. z=.. yaw=.. pitch=.. onGround=0\|1 health=.. food=.. gamemode=.. sprint=0\|1 sneak=0\|1 held=<id>x<count>\|empty` |
| `help` | command list |

`yaw` is degrees (0 = +Z/south, 90 = -X/west, 180 = -Z, 270 = +X).
`pitch` is degrees (-90 = up, +90 = down).

### Movement buttons (held until changed)

```
forward on|off     back on|off     left on|off     right on|off
jump on|off        sneak on|off    sprint on|off
stop               # clears all movement + walkto goal + held attack/use
```

Buttons behave exactly like holding the matching key (W/S/A/D, Space,
Shift, Ctrl) — they OR with anything the human is pressing.

### Goal walking

```
walkto <x> <z> [tolerance] [jump on|off]
walkto            # query current goal
walkto off|stop|cancel
```

Steers the view toward the target and holds forward until within
`tolerance` blocks (default `0.6`, XZ distance). `jump on` holds jump —
useful for climbing 1-block steps. Same as `goto`.

### Looking

```
look <yaw> <pitch>        # absolute view angles, degrees
look_at <x> <y> <z>       # aim at a world position (from eye height)
```

`look`/`look_at` set the rotation once. While a `walkto` goal is active it
re-aims every tick; `stop` or reaching the goal releases control back to
mouse/keyboard.

### Teleport (client-side)

```
tp <x> <y> <z>
```

Moves the client-side player immediately. The server may rubber-band the
position back if it disagrees — useful for testing, not reliable gameplay.

### Actions

```
attack [on|off|once|toggle]   # left click: once = single click, on = hold
use    [on|off|once|toggle]   # right click / use item
held <0-8>                    # select hotbar slot
held-info is part of `state`  # current slot + item name x count
drop [all]                    # drop selected stack (all = whole stack)
chat <message>                # send a chat/command message
respawn                       # perform-respawn client command
quit                          # close the game window
```

`attack on` / `use on` repeat every tick (equivalent to holding the mouse
button) — this is what you want for mining or continuous combat. `once`
fires a single action immediately.

## Typical agent loop

```python
while True:
    s = dict(kv.split("=", 1) for kv in cmd("state").split()[1:])
    if s["gamemode"] == "spectator": break
    # navigate somewhere
    cmd("walkto 100 200")
    while cmd("pos") != "OK x=100.000 y=...":   # poll until arrived
        pass
    cmd("look_at 100 70 200")
    cmd("attack on")   # mine the block ahead
```

## Notes for trainers

- Everything is deterministic text — easy to wrap in a socket client,
  RL environment, or LLM tool-call shim.
- `state` gives a compact observation vector; add `pos`/`look_at` for
  control. Tick rate is the client's own (~20 TPS movement sim).
- The port is localhost-only by design; do not expose it.
- No pathfinding is built in — `walkto` is straight-line steering. Agents
  must handle obstacles (jump, detour, or dig through).
