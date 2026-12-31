# HCTP backstage in SvR 2011: what was added and how to mod the same way

This document describes everything the HCTP backstage work added to the SvR 2011 PC port, how each part was done, and how
each part fits into a `.svrmod` package. It is written for the Mod Maker's developers and for modders who want to bring
their own places, objects, weapons, effects, sounds and animations into the game the same way.

HCTP is SmackDown! Here Comes the Pain (PlayStation 2). Seven of its backstage rooms (stages 30 to 36: the back entrance
with the cage, the parking lot, the training room, Times Square, the area outside the arena, and Fountain Square dry and
wet) were rebuilt as backstage room mods for SvR 2011, with two "worlds" that join the rooms through doors.

## How to read it

Every section has the same six parts:

1. **What it adds** to SvR 2011.
2. **How it was done**: formats, conversion steps, tools, and the game code that reads the result.
3. **What is in the mod**: every file and every setting, with type, range, default and an example.
4. **What is data and what is still hard-coded**: the things in the game code that are tied to HCTP's own rooms, object
   numbers or act numbers. These must become data before a modder can do the same for other content. This part is the
   work list for the Mod Maker and the game.
5. **How it fits a `.svrmod`**: what goes in the package, what the Mod Maker would ask the modder for, what it can check,
   and the limits.
6. **State**: proven in a played test, seen with a test aid only, or written but never run.

## Things to know before anything else

- **This is a mod, not part of the game's repository.** The converted rooms contain data from the HCTP disc. That data is
  never in the git repository; it is built from the player's or modder's own disc extract and delivered as a `.svrmod`
  (last section).
- **Backstage mods are switched off in the released game** at the time of writing. A shared room or world loads only in
  builds where that switch is on.
- **A large part of the behaviour is still game code written for HCTP's rooms.** Rooms, collision, objects, effects, sounds,
  doors, start places and weapons are data in the mod. Most reactions (throws into objects, vehicles, taxis, falls, cameras)
  are code that names HCTP's object and act numbers. Part 4 of each section lists them.
- **Not everything here has been played.** The port is still being matched to the original; the comparison table of all
  252 things HCTP's backstage has, with the port's state for each, is `port/tools/hctp/re/hctp_audit.md`. Read part 6 of a
  section before relying on it.
- Words used throughout: an **act** is one animation state of a man (HCTP and SvR 2011 both number them); a **pair act**
  is a two-man animation; a **gate** is a door or open way between rooms; a **world** is a set of rooms joined by gates;
  a **mod set** is one complete folder of converted room mods; **`hctp.txt`** is the settings file inside each room mod.
