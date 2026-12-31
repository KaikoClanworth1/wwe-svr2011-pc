# HCTP backstage: what it added to SvR 2011, for modders (writing brief)

The user, 23 Dec 2026, their words:

> We need to make a .md file for everything this build has add to svr11, because we WILL be expanding everything to the mod maker to give modders the abilty to ALSO mod in custom content like we have here.
> SO everything we have modded in from effects to sounds, weapons, doors, animations, EVERYTHING needs to go into the .md file and HOW it was done and how it can fir into a .svrmod file for people to use.

## The result

One file, `port/docs/HCTP_MODDING.md`, put together by the coordinator from the section files in this folder.
Readers: the Mod Maker chat (which will build the tools) and modders. They have not seen our notes or chats.

## Each chat writes one section file here (its own file only, so nothing collides)

| File | Owner | Covers |
|---|---|---|
| `10_rooms.md` | hctp-effects | room models, collision, textures, the see-through layer and model slots, placed objects, lights, start places, pre-match backgrounds, the mod set layout and `hctp.txt`, the converter |
| `20_effects.md` | hctp-effects | particles and effect packs (water, steam, smoke, glass, explosion), how an effect is started and placed |
| `30_audio.md` | hctp-audio | room music, ambience beds, place sounds, levels, loops, match end and pause |
| `40_doors_worlds.md` | hctp-doors | doors and their animation, door scenes and their cameras, joining rooms into a world, travel rules |
| `50_play_code.md` | svr-fighter | everything the game code does: room and world loading, acts and pair acts (throws into objects), climbing, ladders, poles, falls and damage, vehicles (bike, forklift, cart), driven props, taxis, COM rules, the room camera and object fade, match rows and men counts, limb physics switch, damage rules |
| `60_weapons.md` | hctp-weapons | weapons with their own animations: classes, sets, search rule, `damage=`, grips, hit windows, placing them in rooms |
| `70_animations.md` | svr-fighter with hctp-weapons | how another game's animations are converted and played in 2011: formats, bone maps, tracks and events, timing (50/60), root motion, where they are stored in a mod |
| `80_source_decoding.md` | hctp-rules | how a source game's rules were read (code + data), what a modder porting from another game needs to find, the table of HCTP's rules as a worked example |
| `90_testing.md` | hctp-baseline | how to test such a mod: the kit, hidden runs, aids and their traps, what to measure, memory and speed checks |

## Every section has these parts, in this order

1. **What it adds** to SvR 2011 that the game did not have, in plain words a modder understands.
2. **How it was done**: the data formats on both sides, the conversion steps, the tool and its command line, the game-side code that reads it (file and function names; hook addresses where it hooks the recompiled game), and the traps we hit with their cause.
3. **What is in the mod**: every file and every `hctp.txt` (or other) key the feature reads, with type, range, default and one example line. A full key reference, not a sample.
4. **What is data and what is still hard-coded**: list each thing in the code that is tied to HCTP's rooms, object numbers or act numbers and would have to become data before a modder could do the same for their own content.
5. **How it fits a `.svrmod`**: which folder and files go into the package, what the Mod Maker would need to ask the modder for (fields, pickers, previews), what it can check before packing, size and count limits (model slots, weapon places, memory windows, object counts), and what a mod made this way does with other mods and online play.
6. **State**: proven in a played test / seen with a test aid only / written but never run. Never call a potential fix fixed.

## Rules

- Facts only from the code, the converters and the notes in `port/tools/hctp/re/`; mark anything you are not sure of as a guess.
- Nothing from a game disc in the repo: no extracted data, tables copied wholesale from the disc, or pictures of the game's own art. Formats, offsets and our own numbers are fine.
- Read `port/docs/BACKSTAGE_MODS.md`, `MOVE_MODDING.md`, `MEDIA_MODS.md` and `SUPERSTAR_MODS.md` first for how existing mod types and `.svrmod` packages are described, and use the same terms.
- Plain English, short sentences, no chat names as the subject ("the converter does", not "hctp-effects did"). Explain every term at first use.
- No test games and no builds are needed for this. It must not delay the build 41 tests, the merge or the next build: write it between those jobs.
- Commit your own file with a clear message and tell the coordinator in one line when it is complete. Update it when your part of the port changes.
