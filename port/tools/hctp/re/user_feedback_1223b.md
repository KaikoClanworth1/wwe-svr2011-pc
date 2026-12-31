# User feedback, 23 Dec 2026, second of the day (build 40 + mods_b40, the user's own 2 player test, 12:25-12:35)

The user's words, unchanged:

Build 40 2 player test.

1. only one vs one shows the HCTP match type, it should be in, tripple threat, fatal 4 way and 6man.
2. the cage was there but some of the cage looked invisable, prehabs is a culling issue so some of the materials.
3. Weapons can be taken to other locations, which i like BUT they apear in the animation when moving to a new place atleast they should be invisable when playing there animation, also allow the bike and forklift to goto the other locations.
4. TV Acts like a Trash can, ask the 2k24 chat since that has been working on weapons with custom animations so we can get the correct animations for the TV and other HCTP weapons fully working and added as propper mods to the game. (You could make a new fable 5.2 chat if you wish)

## Coordinator's reading (mine, not the user's)

- It was a 2 player game (two pads), not player vs COM.
- 1: HCTP BACKSTAGE / FOUNTAIN SQUARE rows are wanted under triple threat, fatal 4-way and 6-man too. Menu rows live in Main's shared match_types.cpp; rooms, start places, doors and cameras must take 3, 4 and 6 men.
- 2: room 30's cage: parts not drawn; the user suspects culling or some materials (first list point 11 again).
- 3: carried weapons going through doors is liked and stays; hide them during the door scene. New wish: the bike and forklift may be taken through doors to other rooms (HCTP does not do this: an addition).
- 4: the TV behaves as a trash can (it uses that weapon's class). Wanted: HCTP weapons with their own animations, as proper mods. Ask the 2K24 chat how it did weapons with custom animations; a new chat for this is allowed, Fable 5.2 allowed for it.
- 3, the vehicles, answered later on 23 Dec (passed on by the coordinator). Asked: may the bike and forklift travel only between the parking lot, the outside area (room 34) and Times Square, with room 30 and the locker room on foot? The user's words: "yes that's fine for the bike and forklift". So: rooms 31, 34 and 33 only. OURS, not HCTP's: an addition. Not coded yet; it comes after the merge of main, the weapon rules and the trace.

## Added by the user later on 23 Dec (their words, unchanged)

another note: when grabbing someone on the bike and thorwing them they did not go as far as they do on HCTP

Coordinator's reading (mine): seen in their build 40 play. The thrown man's travel after the bike throw is shorter than HCTP's. Take HCTP's own distance/speed from the disc data; no question to the user.

## Added by the user later on 23 Dec, second note (their words, unchanged)

When the match ends the music just CUTS to nothing.
Before starting the match the screen before starting it still shows SVR11s parking lot, that needs to change to the hctp one

Coordinator's reading (mine): (a) at the end of an HCTP room match our room music stops dead; it should end as HCTP's does (fade or hand over to the result music - take HCTP's behaviour). (b) the screen shown before the match starts (the backstage match's preview / loading picture) is still 2011's own parking lot; it must show the HCTP place chosen.

## Added by the user later on 23 Dec, third note (their words, unchanged)

Also please make it so we can use our normal moveset in backstage (I think main already did this as a feature)

Coordinator's reading (mine): in HCTP room matches the men should have their normal (ring) move-set instead of 2011's cut-down backstage one. The user thinks Main already built this for 2011's own backstage; if so it should come with the merge of main and only needs switching on for the HCTP rows. This is the user's own request, so it is an allowed addition to HCTP.
