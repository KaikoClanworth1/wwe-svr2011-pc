# How big an arena may be (2.3.0)

Before 2.3.0 the tools refused or shrank an arena over 350,000 points. Since 2.3.0 they make it as it is and warn; the game
measures every arena mod on the device it runs on.

| | the game's own biggest | every device | PC |
|---|---|---|---|
| points | 65,450 | 350,000 | 1,150,000 |
| triangle corners | 110,522 | 590,000 | 2,400,000 |
| pieces (meshes) | 446 | 900 | 4,000 |
| arena.pac | - | 21 MB (phones and Switch load up to 24 MB) | 62 MB |
| models x 2 + pictures x 0.72, unpacked | - | 76 MB | 132 MB |

- **Up to "every device"**: no warning, nothing changes.
- **Over it**: the warning "Bigger than 350,000 points (it has N): it may run slowly or not load on phones, the Switch and older PCs.",
  and `needs=2.3.0` in the manifest. "Make its pictures smaller" is the creator's choice.
- **Over "PC"**: the tools say that no device has room for it. The game plays its own arena and shows a notice.
- **Backstage rooms** keep their limits (17 MB, 350,000 points, 900 pieces): a room has no arena of the game's to fall back to.
- **The number of arena mods** has no limit in the code (counts are 16 bit, menus have pages).

Where: `port/modmaker/svrfmt/arena.h` (the numbers), `port/tools/arena_port.py` (the same for the Python tools: change both),
`port/src/arena_room.cpp` (the game's check), `online_mods.cpp` (the lobby: "too big for the device of ...").

## What was measured (30 Dec 2026, PC, hidden test games beside others)

bg16 with its models repeated, on 949fb29d7, before the longer draw queue. "Free" is the least free part of the game's 512 MB.

| arena | match | result | free |
|---|---|---|---|
| 458,150 points, 2,478 pieces | 6-man | played | 53 MB |
| 719,950 points, 3,894 pieces | 1 v 1 | played; draws left out | 53 MB |
| 719,950 points, 3,894 pieces | 6-man | played; draws left out | 28 MB |
| 1,309,000 points, 7,080 pieces | 1 v 1 | played; draw queue full, about 28 fps in its scenes | 35 MB |
| 40 MB more pictures (arena.pac 49 MB) | 6-man | played | 62 MB |

On the release candidate a1f6358b (31 Dec), a city from Blender on an empty RAW, rows limits_c1 - c5; the first two also with the limits of
that build (750,000 points):

| arena | match | result | free |
|---|---|---|---|
| 661,585 points, 1,288,850 corners, small pictures + `textures` folder | 1 v 1 | played | 78 MB |
| the same | 6-man | played | 53 MB |
| 1,111,922 points, 2,302,124 corners, 57.5 MB, memory 130 MB | 1 v 1 | played, 60 fps | 53 MB |
| the same | 6-man | played, 60 fps | 28 MB |

Not played: such a city with six big modded wrestlers (six M25 Seth locked the load in the 720,000 point arena), online, and with weapons
of many mods. **One piece holds 65,535 triangle corners** (the game's 16-bit counter): the tools cut longer ones (`CutLongMeshes`), the game
turns an arena away that has one. An arena mod's `textures\<name>_<hash16>.dds` are drawn instead of the arena.pac's small ones and take
none of the 512 MB.

The draws left out come from the draw queue (393,216 units, the same for every arena). With an arena over 900 pieces installed it
is three times as long, in ordinary memory (`frame_rate.cpp`, kBigQueue). The next wall is the game's 512 MB, which every device has.

Test aids: `SVR2011_TEST_ARENA_ROOM=<points>[,<corners>,<pieces>,<MB>]` or `off`, `SVR2011_TEST_BIG_QUEUE=0/1`.
