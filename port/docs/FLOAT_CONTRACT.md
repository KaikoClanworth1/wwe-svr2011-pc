# -ffp-contract=off (24 Dec 2026)

Online, every game works the match out for itself from the same button presses. A phone, a Switch and a PC must
therefore get the same bits from the same sums. `a * b + c` can be rounded twice (after the multiply and after the add)
or once (one "fused" instruction). Which one the compiler takes is `-ffp-contract`:

| Build | Flag before | What that meant |
|---|---|---|
| PC, Clang, x86-64-v2 | none: `on` | no such instruction, so twice - but a sum of constants is worked out by the compiler, once |
| Android, Clang, armv8-a | none: `on` | once, inside one expression |
| Switch, GCC, gnu++23 | none: `fast` | once, also across statements, so in the recompiled game code too |
| the SDK's libraries, PC and Android | `-ffp-model=strict` | twice |
| the SDK's libraries, Switch | none: `fast` | once, also across statements; now `-ffp-contract=off` too |

Now `svr2011` (port/src, modmaker/svrfmt as far as the game has it) and `svr2011_recomp` have `-ffp-contract=off` in
port/CMakeLists.txt and port/switch/CMakeLists.txt (there for everything, the SDK's libraries too, and at the LTO link). `std::fma`, the recompiled game's own
fused instructions, stays fused everywhere: that is what the console did.

## Measured, single files compiled with and without the flag
Fused instructions in the object:

| File | Android before / after | Switch before / after |
|---|---|---|
| src/match_types.cpp | 6 / 0 | 8 / 0 |
| src/free_cam.cpp | 57 / 0 | 63 / 0 |
| src/frame_rate.cpp | 3 / 0 | - |
| src/crowd_fight.cpp | 12 / 0 | - |
| svr2011_recomp.10.cpp | 46 / 46, objects equal | 36 / 21 |
| svr2011_recomp.57.cpp | 80 / 80, objects equal | 67 / 33 |
| svr2011_recomp.100.cpp | 1 / 1, objects equal | 53 / 31 |

(Switch: another generated form of the game's code, compiled here without LTO and the profile. Its numbers aren't the
same files' as Android's.)

PC, debug data left out:
- Recompiled code (4 files): objects equal, byte for byte.
- port/src (9 files): net_stats and superstar_mods equal. In the other 7 between 1 and 37 functions differ. None of their
  number constants differ, only byte masks. The compiler orders or groups the same sums otherwise.
- So a PC result can only change where the compiler worked out a sum of constants. No such place was seen in the main
  branch's files looked at. By reading and compiling; not by running.

Not measured: speed on Android and Switch, a match between a PC and a phone or Switch.

`-ffp-contract=off` doesn't make sin, cos, atan2, tan, pow or hypot equal: those come from each system's own library.
What decides a match needs functions of our own.
