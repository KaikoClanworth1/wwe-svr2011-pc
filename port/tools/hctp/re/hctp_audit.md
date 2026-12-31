# HCTP backstage: the audit (hctp-rules, 23 Dec 2026)

**Count (29 Dec 2026, from the owners' answers so far; most rows of builds 47 and later have no test result yet): 275 rows: 139 done, 0 partly, 12 differ, 3 missing, 118 written but not run, 3 by design, 0 unknown.** Of the done ones 34 say themselves that they were not run or seen yet. "Differs" includes what the user asked for. Sorted by what a player notices, with the planned build and the state of each: audit_open_rows.md.

The user: "add anything we missed from HCTP". This lists what HCTP's code and data have in stages 30-36, from its object, act and
wall tables outward, not from what we had noticed. The HCTP column was read, not seen in a running game;
the port column is what each owner wrote.

* **Section:** P = re_play_rules.md, R = re_hctp_rules.md, D = re_doors.md, C = re_camera.md, E = re_effects.md, A = re_audio.md,
  W = re_weapons.md, "here" / N = the notes at the end of this file. (new) = not in any note before today.
* **Owner:** who fills the "port" column. **Port:** done / differs / missing, with a few words. Empty = not answered yet.
* Distances are HCTP units, -y is up; ticks 60 a second, updates 50 a second (PAL disc). [L] = likely, everything else read in code or data.

---------------------------------------------------------------------------------------------------
## Rules that apply everywhere

| id | what | HCTP | section | owner | port |
|---|---|---|---|---|---|
| ALL-01 | Match types that go backstage | single, triple threat, fatal 4-way, tornado tag 2-2, 2-2-2, 3-3, time limit; rooms 30-35 offered for all; 36 not offered | P 12.1 | svr-fighter | written: 1 on 1, 2 on 2, triple threat, fatal 4-way and 6-man since 41; 2-2-2 and the 10 minute match with its title mark (cf218073, ade46374), in builds from 47, not run. start places: so far only 30 and 35 start in a world with doors, 31-34 are rows without; any room of a world can start (e903cc6f) and six rows after HCTP's menu are planned (hctp-effects), not run. 33 is open from the start (coordinator), 36 a row of its own |
| ALL-02 | Start places | common layout by team in 30, 31, 35, 36; six own places by slot in 32, 33, 34 | P 12.2 | svr-fighter | done: places from the converter for 2, 3, 4 and 6 men (3, 4 and 6 not run) |
| ALL-03 | Start of the match | men stand at their places; no entrance in the room; follow camera starts 20 passes at once (snap) | P 12.2, C 2.2 | svr-fighter | done: both men stand from the first update, no entrance (t41_play41, t41_ride41); the camera's start is ALL-36 |
| ALL-04 | Interact button | press edge of one button; walking, stance or running, no weapon; the stick must point at the object (±30°) for switches, valves, cage | P 1 | svr-fighter | differs: user's wish: Y with a prompt, no stick needed except at the cage walls; a COM uses X and the stick test |
| ALL-05 | Attack masks | which states set off an object: strike 1, own run 2, whipped or 660 4, running strike 8, weapon strike 0x10; nothing else ever does | R 1.1 | svr-fighter | done |
| ALL-06 | Man who strikes an object | is never knocked down by it (reaction skipped in strike acts); drums 218 are the one exception | R 1.1 | svr-fighter | done |
| ALL-07 | Object cool-down | 60 ticks after each hit; the object serves one man (first slot), a second man gets nothing | R 1.1, P 12.7 | svr-fighter | done |
| ALL-08 | Immune after a gimmick hit | the man cannot set off or be hit by another object until his act ends | R 1.1 | svr-fighter | done: a man in a room act sets nothing off (state.cpp HitMask) |
| ALL-09 | Reaction 12014 | variants 1-5 at random (cars 0-5), no damage | R 1.1, P 11.4 | svr-fighter | written: in build 43 by core's list; not run |
| ALL-10 | Irish whip | thrower's yaw turns to the stick in frames 20..52, release then; whipped flag from the release | P 7 | svr-fighter | done: HCTP's stick rule on 2011's whip 8030, which lets go at update 57 |
| ALL-11 | Whipped man meets a climb wall | plays the whipped climb of that wall | P 3.1 | svr-fighter | done: seen at crate 207; the other walls not run |
| ALL-12 | Whipped or running man meets a plain wall | from the front (34°): stops, act (50, 2), 10 ticks, stands; at an angle he slides along; no lean, no stun | P 11.4b | svr-fighter | written: he stops at the second held-up update as in HCTP, not at the ninth. The stop itself plays 8 updates (2011's motion), HCTP's 10; sliding along at an angle not compared (652bce4e); in builds from 47, no result noted |
| ALL-13 | Run ends by itself | whipped man stops after 120..160 updates | P 11.4b | svr-fighter | written: 120 to 160 updates by his health, as in HCTP (7eb550da); in builds from 47, no result noted |
| ALL-14 | Climb needs | running, yaw within 45° into the wall, feet on the ground; never from walking | P 3.1 | svr-fighter | written: walls are climbed at a run only (2333701b, build 44); passed with a test aid in room 30 |
| ALL-15 | Falling speed | 0.09 an update for every man, added before the move | P 8.7 | svr-fighter | written: HCTP's falling speed (2333701b, build 44); passed with a test aid in room 30 |
| ALL-16 | Hard landing 285 | falling at 0.7 on a raised floor, 0.6 on the world floor, when standing, walking or running | P 8.7 | svr-fighter | written: in build 44 by core's list; not run |
| ALL-17 | Drop of more than 25 | 676 on landing (sub 111 to 112 acts too), with its damage | P 8.5, 11.1, 11.7 | svr-fighter | done: aid (truck, 4 of 4); Slobber Knocker's x1.5 missing |
| ALL-18 | Walking off an edge | allowed wherever no wall stands above the floor | P 3.2a | svr-fighter | done |
| ALL-19 | Hit or thrown off an edge | 660, partners let go | P 3.3, 8.6 | svr-fighter | done: aid |
| ALL-20 | Dive on a man below | from the strike button: target 8 or more lower, within 35 + 0.6 x drop | P 3.4 | svr-fighter | done: 2011's own dive acts, called off when HCTP's reach or a clear way is missing |
| ALL-21 | Gravity off during climbs and object acts | per act flags | P 8.6 | svr-fighter | done |
| ALL-22 | No jump from any height | HCTP has no such command | P 3.2 | svr-fighter | done: the jumps there are, cage top, pole and lion, are HCTP's places |
| ALL-23 | Damage of falls and object acts | from the act's own key 86 and record only; objects deal none | P 8.5, 11.2 | svr-fighter | differs: the amounts are a table in the code: 2011 has no record for these acts |
| ALL-24 | Shake with damage | key 86 of an act shakes the camera too, when the man is in a synced pair act (new, see below) | here, N1 | svr-fighter | written: the view shakes at the damage key 0x56 of a two-man act (a12b041b); in builds from 47, no result noted |
| ALL-25 | Pad rumble | key 111 of every act | P 15.7 | svr-fighter | written: 2011's own motion reader plays key 111 with the same 64 patterns (fires on 43 and 44, hctp-baseline; nobody has felt it). New: a man hitting an object or a car rumbles (P 17.16; ade46374); that part in builds from 47, no result noted |
| ALL-26 | Go through a door | walking, within 10 of the gate, button; gate alive 300 updates | D 1.1 | svr-fighter | written: Y with a prompt; the 300 updates for a room's gates, at the match's start too (7bc0acce), in builds from 47, no result noted. Before: 90 after a door, none at the start |
| ALL-27 | Door scene | view freezes, the others and near weapons vanish, leaver plays the exit act, leaf moves, fade 1 s; others stand frozen | D 1.2 | svr-fighter | written: the others are hidden (43, no result noted); a carried weapon (test aid) and weapons within 30 of the gate go as the scene starts, in the code; not run |
| ALL-28 | Door sounds | silent in HCTP: act keys are skipped while a room loads | D 1.2 | hctp-audio | differs: the user's choice (22 Dec, "keep the door sound quieter"): at gates with a leaf the exit act's push, steps and shutting sound play; doorse=off gives HCTP's silence; open gateways are silent; played |
| ALL-29 | Arrival | everyone in the entry's places by slot, standing, facing his target; input back after 30 updates | D 1.2, P 12.3-12.4 | svr-fighter | written: the arrival at a gate faces the target (1e5713d1), in builds from 47, no result noted; pads back only after the fade in (the user's wish) |
| ALL-30 | Match clock at a door | stopped until the new room shows | D 1.2 | svr-fighter | written: the clock stands during a door scene (1c4a8002); in builds from 47, no result noted |
| ALL-31 | Door and an unfinished pair | everybody travels; pairs broken; whatever he was doing ends in standing | P 12.3 | svr-fighter | done |
| ALL-32 | Room state after a door | the new room is built fresh, all weapons deleted; the ones left behind are gone | D 1.2 | svr-fighter | written: a room one comes back to is new, only the weapon in the hand comes along (1e5713d1), in builds from 47, no result noted |
| ALL-33 | Weapon in hand at a door | HCTP deletes it. USER wants it to travel: ours is the addition | D 1.2 | svr-fighter | differs: user's wish |
| ALL-34 | Camera heading | always toward +z, at most 9.2° off by the men's x; no turning, no side switch | C 2.3, 2.4 | svr-fighter | done |
| ALL-35 | Camera framing | every man counts the same; zoom to keep 300-440 px wide; no floor, no ceiling, no wall test | C 2.2 | svr-fighter | written: in 47 and seen in a played match, but too near to standing men: it counts with the menus' 640 x 256 picture, HCTP's match has 512 x 512. Corrected (4204321b), in the merge build m1, picture not yet compared |
| ALL-36 | Camera start | eye (0, -40, -70) from the men's middle, pitch -22.5° | P 12.6 | svr-fighter | written: in the branch (a34659c3), works only with the camera lines of mods_b47; in builds from 47, no result noted |
| ALL-37 | One man alone | framed 3 x as wide, 4/3 as tall | C 2.1 | svr-fighter | written: in the branch (a34659c3), works only with the camera lines of mods_b47; in builds from 47, no result noted |
| ALL-38 | Move cameras | none in backstage grapples and finishers (only acts 5631 / 5632 and the exit acts have one); the hidden front walls show in area cameras and door scenes | P 15.5 | svr-fighter | done: 2011's move cameras don't start in our rooms: only the follow camera and one snap frame build a view there (hctp-doors, code only); a look at a run has to confirm it, not seen yet |
| ALL-39 | Fixed area cameras | rooms 30, 31, 32, 35: a move started in an area is shown from a fixed eye point, every time (3 in 4 is the arena); off with 6 men | P 15.5 | svr-fighter | written: in the branch (a34659c3), works only with the camera lines of mods_b47; in builds from 47, no result noted |
| ALL-40 | Near men through covers | shell parts between camera and room are never drawn in play | C 1.2, 4 | hctp-effects | done: the front walls and covers sit on stage models the game never draws in play; near walls are one-sided. Seen in the rooms' pictures |
| ALL-41 | COM route | area cells and a cost graph per room; climbs only where the graph links | P 4.1 | svr-fighter | differs: ways learned from every man's walks and climbs, not HCTP's cells and costs |
| ALL-42 | COM and doors | never aims at one; goes when somebody goes | P 8.3 | svr-fighter | done |
| ALL-43 | COM and a rider | treats him as a standing man; no waiting | P 10.9 | svr-fighter | done: played (forklift, bike, cart) |
| ALL-44 | COM change of target (3+ men) | none one on one; with 3+ men never while the target is up and free, 10-65 % per decision when it is busy or lying, 80-100 % when it is pinned (teams) | P 17.27 | svr-fighter | written: change of target by the weights of P 17.27 with 3 and more men, another enemy's cover is broken up (2c5ff24e), at HCTP's times between two choices (bccd1f61); the side steps, the waits and the walk to middle distance stay 2011's; with the normal moves on 2011's AI still changes it too; written 25 Dec, in the builds since m8, not run (potential) |
| ALL-45 | COM picks up a near weapon | 10 % per decision when the target is up or lying 16-35 away, or far; within 60; never in 35 (the command does nothing there) | P 17.27 | svr-fighter | written: pick-up 10% within 60; hurls at a man badly down, up high (30, 31) and tyres in 34; puts it down with 3+ men (2c5ff24e). Swing or second weapon attack stays 2011's AI's choice; written 25 Dec, in the builds since m8, not run (potential) |
| ALL-46 | COM whips the player (new) | 30 % when he stands on a triangle with a direction and the target is near (rooms 30-34); the stick is that direction | P 17.27, 17.10 | svr-fighter | written: 30% the whip the way the floor under him says (d127b362, 7109715a, e44c17c6), partly HCTP's: without a direction 2011's own whip stays; needs the floor directions in the set (hctp-effects); written 25 Dec, in the builds since m8, not run (potential) |
| ALL-47 | Man in 3+ matches | player's target: pair partner, else the stick's side, or R1 | P 12.5 | svr-fighter | written: with 3 and more the stick picks the opponent by HCTP's routine, which 2011 still has (d923ade4); written 25 Dec, in the builds since m8, not run (potential) |
| ALL-48 | Win | first pin or submission ends it, 3 and 4 men too; six single men: 10 minutes, the holder wins; K.O. only as a match option; no pin camera | P 15.3 | svr-fighter | written: the first pin or submission ends every match, no K.O. any more (1d5a698a), in builds from 47; one full match on 47 ended by a pinfall (option off), 3, 4 and 6 men not seen |
| ALL-49 | End of the match | world goes on 240 updates, last 30 fade to black | A 13 | svr-fighter | differs: room acts, rides and taxis go on since build 45, counted from the decision; the bike and the forklift lose speed by HCTP's numbers. No pad after the decision, computer men too (57188ffb, f96cd39d). A winner on a vehicle: results, rematch and on again passed on m14, twice each on bike and forklift (end forced by the test aid); a small fault there, he counts as knocked off under the results, has a potential fix for the build after (c5ffe266). Still different: a winner on foot has 2011's cheer in place of HCTP's scene, so his wait is longer (one match: 966 updates); no black over the last 30. To be seen in play: how a drag behind the bike ends |
| ALL-50 | Victory scene | the winner's own scene (one per wrestler; 6295 for a winning pair), in the arena chosen for the match; not after a draw | P 15.4 | svr-fighter | written: 2011's own scene for the winner plays in the room (1327480d; SVR2011_TEST_HCTP_VICTORY=0: none). Seen before that on m34, at an arena's place. Not HCTP's own 39 scenes; none after a draw, for a rider, in SYM's rooms |
| ALL-51 | Victory music | the winner's theme looped, with cheer 0x12F, fades at the scene's end | A 13 | hctp-audio | written: game 1327480d, cheer in the set 824c4212 (from mods_b56). Not as HCTP: a theme of 2011's own fades by the game's fade, not in 1.5 s; a mod's own song or a victory track is cut at the last black. Row: r-winner-sound.md |
| ALL-52 | Music | one playlist of 16 tracks in every room, goes on through doors | A 1.2 | hctp-audio | done: the 16 tracks, shuffled in HCTP's two groups, go on through doors; played. After the match's end, pause, quit and restart: pass by the log on build 42 |
| ALL-53 | Ambience | one bed per room, changes at the door | A 1.3 | hctp-audio | done: one bed per room, fades at the door over 0.8 s, the next room's starts there; played |
| ALL-54 | Reverb | per room: 20, 25, 20, 4, 4, 4, 36: 8 | A 1.3 | hctp-audio | written: HCTP's place sounds, weapon sounds and beds have it in the sets from mods_b44; 2011's own voices and hits by chip.txt (0b9408e8). Not heard |
| ALL-55 | Sound volume by distance | full under 200, silent at 2000; but car hits, sandbag 138, glass 154, wall 140 and extinguisher 157 are at full volume anywhere | E 1.6 | hctp-audio | written: written (1375c691, in builds from 42), not heard: car, sandbag, glass, wall and extinguisher sounds at full volume from anywhere |
| ALL-56 | Footsteps by floor (new) | step, step hits and falls (SE 1, 2, 3, 33) have a sound per floor material | here, N2 | hctp-audio | written: HCTP's own acts by floor material (1375c691); 2011's ordinary steps too: walking silent as in HCTP, a run SE 2 twice a cycle (32878b4a, in builds from 47); steps while carrying a chair, lid, locker door or tyre (4cded95b, in the merge build, with set mods_b49); not run, not heard |
| ALL-57 | Body falls backstage (new) | the ring-mat sounds SE 11..16 are replaced by SE 33, the hard floor | here, N2 | hctp-audio | written: HCTP's own acts (1375c691); 2011's ordinary falls: SE 33 by floor material, which 2011 sounds count is our choice (32878b4a, in builds from 47); not run, not heard |
| ALL-58 | Mist in three moves | acts 4752 / 4753 at frame 30, 4788 at 190: a mist near a hand or the head [L]; every room but 36 | E 1.4 | hctp-effects | by design: the green mist of three of HCTP's own moves; 2011's moves bring their own mist. Row 63 is not in the mod (my line before was wrong) |
| ALL-59 | Shadows | plain model shadow under men and weapons in every room | C code | hctp-effects | written: 2011's own shadow under men; the painted shadows of cart, forklift, crate, sandbag, bike and passing car are in since mods_b45 (needs 43 or newer). Not run |
| ALL-60 | Room light | per room colour and direction | E 9 | hctp-effects | done: walls: baked into the vertex colours, seen in room 30. Men: ambient and three lights per room, strength 2.0 is our choice; never compared with an HCTP picture |
| ALL-61 | Pick up a weapon | same button, standing or walking; 15080 | P 13 | hctp-weapons | written: in for all seven weapon types: HCTP's motions in every room's bank (74eb7ced, in b55) with the search rule (5575dd76). A can was picked up in room 30 on m28 with b55; which motion played was not judged. The other types not run |
| ALL-62 | Swing, run strike, over a lying man, throw, put down | per type | P 13.0-13.2 | hctp-weapons | written: HCTP's clips for all seven types are in the banks (74eb7ced, in b55), its buttons in 1014c743; a can was swung and thrown on m28 with b55. The other types not run |
| ALL-63 | Weapon strike that grabs | 15120 / 15110 / 15140 turn into a pair act for chair and lid types | P 13.0, 13.1 | hctp-weapons | written: only a chair, lid or tyre turns into the pair act, HCTP's conditions (1014c743, 25 Dec); in the builds since m8, not run |
| ALL-64 | Weapon grapple 15251 / 15252 | stick up or down with the strike button | P 13.0 | hctp-weapons | written: 15250 from the stick with the strike button, on its hit 15251 / 15252 (1014c743, 25 Dec), players only; in the builds since m8, not run |
| ALL-65 | Weapon damage and reaction | by type table | P 13.4 | hctp-weapons | written: HCTP's amounts a part, the act's own x 3 x the weapon's factor, only the struck part (5df76c51, 25 Dec); in the builds since m8, not run. A man struck while he stands with a weapon keeps it, 15500-15502 (f3e2e12f). Rest: an unarmed pair strike of 2011's own on such a man is not refused, HCTP never starts one (13.4) |
| ALL-66 | Thrown weapon | speed, drop, bounce, hit; flies on past the man it hits (the tyre stops in 33 and 34) | P 13.5 | hctp-weapons | written: HCTP's own reactions are in every room's bank (135b217d, 29 motions) and the code plays them (5c46d1a2, fa7b9cf5); not seen since, the passes so far were with 2011's stand-in |
| ALL-67 | Catching a thrown weapon | reversal: 15476 | P 13.5 | hctp-weapons | written: for the weapons build: the strike reversal button as the thrown weapon reaches him: 15476, then he stands armed; an armed man and a computer man don't catch, as in HCTP (7528f54a, 36154d55, 25 Dec); in the builds since m8, not run; a man who rides or has the cart doesn't catch either, HCTP's own rule (P 10.9; a45d85ab, 63665b9f) |
| ALL-68 | Breaking weapons | never backstage: they break in the arena only | P 8.2, 13.7 | hctp-weapons | written: break_hits=0 stands in all 13 weapon manifests of mods_b53, b54 and b55 (aead6c22): none should break, as in HCTP; not hit often enough in a run to show it |
| ALL-69 | Weapon run into a wall | running with a weapon he climbs a 0xFE front only, with an act of its own | P 17.35 | svr-fighter | written: only 0xFE (room 31 only: its cars and its box) is climbed with a weapon, act 15180, he keeps it (the locker door goes up first and he ends without it); at every other front he stands (1e951f36, potential, not built). Ours: a computer man who follows somebody still climbs the others and loses the weapon |
| ALL-70 | Weapon slots | 72, no timer removes a weapon | P 8.2 | hctp-weapons | done: 2011 also has 72 weapon objects (table 0x82DE0220) and the core removes none; as of 24 Dec a weapon left in a room is gone on coming back (builds 42-44, played), HCTP keeps none either; build 46 (first half written) makes a room new at each entry with its own weapons again, only a held weapon travels; limits ours: 48 loaded models, 32 placed at the bell |
| ALL-71 | Weapon sounds | hit and drop sound per weapon | W 2 | hctp-audio | written: written (a25722dd, sets from mods_b44), not heard: HCTP's hit and drop sound per weapon |
| ALL-72 | Taking the weapon away 15490 | a successful reversal of 15110, 15115, 15120, 15130, 15140 or 15250 (heights ok): the target has the weapon | P 13.1 | hctp-weapons | written: no code needed: 2011 starts 15490 itself when 15110, 15115, 15120, 15130 or 15140 is reversed (seen in 536 lines of older logs, svr-fighter 25 Dec); not run with HCTP's set. Rest: the reversal of 15250 goes another way in 2011, not checked |
| ALL-73 | How long a beaten man lies | each hit adds 2 x (D + 30 n), D by the difficulty, n his empty parts, at most 800 | P 17.15 | svr-fighter | written: what a hit adds, a finishing hit's 100 and what a press takes off are HCTP's, 2011's own 240 after a finisher is out (f8bdef50, 4b97c36b), so are the doubling by luck, the hitter's own time and a fall without the 100 (f60f4ff1); a lying computer man presses as HCTP's (d3ff9c10); a doubled hit's power also counts for a later cover (3d726acd); in builds from 47, no result noted |
| ALL-74 | Being covered | no meter: once he has pressed a button he is out when his lying time ends, at the latest at the three, unless the cover was marked as finishing when it began | P 17.18 | svr-fighter | written: HCTP's rule and no meter in HCTP rooms with normal moves OFF (3d726acd, 440ea791, 386bd92e); in builds from 47, no result noted, online only read. With the option ON 2011's meter stays (coordinator, 24 Dec). To be shown by a run: a move with its own cover is told by the pair holding since the hit; if 2011 drops the pair for a moment it counts as a grabbed one. Not in: letting go with a button or by the height difference (more than 2). Not checked: whether a cover on a man who is not the holder starts at all in the 10 minute match (it does not count) |
| ALL-75 | Slobber Knocker "ANYWHERE" (new) | HCTP's backstage gauntlet: six rooms in a fixed order from 35 to 32, four men in each one after the other, against the clock, table of the ten best times | P 12.1c | svr-fighter | missing: asked for by core for after build 48; all it needs is in P 12.1c |
| ALL-76 | The COM covers a man who is down (new) | 5 % a decision, 10 % when one of the two is badly hurt, 100 % in the big down or after his own special | P 17.19 | svr-fighter | written: HCTP's chances, the big down (7457bde8) and the sure cover after his own special; in the builds since m8, not run. Dropping everything when an enemy covers somebody is in (7109715a). The sure cover was often lost, as the computer chose while the man was still landing; now he waits until he lies (2c5e69c9, not run). It knew only acts 3500-3849 as specials; now also the act he paid for one in (7205e98d, potential, for m5). Not in: the big down's own lying motions (MOT_GAME bank 0, id 0 and 1, x = 1), not converted yet; no big down while a special done on him as he lay still plays (P 17.22) |
| ALL-77 | Submission holds (new) | a ground move in the grapple slots; tug of war by new presses x submission ability from 8 x health % + 100; ends by itself after 30 updates per ability point | P 17.21 | svr-fighter | written: the button works, the struggle is HCTP's (hold.cpp, 76fbe956, corrected in 452f59bc, c2781044, bebb1bdf), the COM takes holds 1 in 5 from a submission rating of 80 on, else 2 % (ours); in the builds since m8, not run. Not in: the damage once at the end (2011's runs during the hold), the holder safe from a third man |
| ALL-78 | The special meter fills and specials can be done (new) | same hits, same amounts as in the arena; specials on dazed and lying men; kept through doors | P 17.20 | svr-fighter | written: HCTP's own amounts, speed 5, 5 at most, taunts at their end (76fbe956, a5b6c5b1). On m4 one special paid for the next, as 2011's moves take far more than HCTP's; 2011's own factor for a special (3, a signature 1.5; found by sym-code) is out in the rooms, for health and meter, as HCTP has none (55568634, P 17.20 point 4); the meter gets what his health loses, no scale of ours any more (a708ce4d); potential, for m5 |
| ALL-79 | Every man's own grapple moves (new) | his own move table as in the ring: a hold, then 4 x 4 moves from the front; from behind, running, on a lying man; own specials, dives too. Only the ring's middle moves 6250-6299 are changed | P 17.25 | svr-fighter | written: front (d89526ce) and from behind (be16bb80), option off or on, online too; in the builds since m8, not run. Open: finisher on a lying man, finisher as a dive from an edge |
| ALL-80 | What a hit takes off his health (new) | each part loses its own number of the hit's record, x the ability percent, nothing spread, no factor for a special; 120 a part, 72 in the 10 minute match | P 11.7, 17.20 | svr-fighter | written: each part its own, no mean over all four and no factor of 3 or 1.5 for a special (a708ce4d, 55568634), none of 1.5 to 3 for the height of a dive or finisher (b2da4b06), 72 a part in the 10 minute match (dc390a7d); the damage by HCTP's rule only where the normal moves are off (with 3 and more men that option does nothing, so always in the 10 minute match); the 72 with them on too, on purpose (Main, 25 Dec), to be looked at again before the option is opened for more men; potential, for m5. Until m4 a hit gave the mean of its parts to all four, so what m4 showed of covers, holds, the big down and the meter is out of date. 2011's blows have 2 on head and body where HCTP has 7: acts 3000 to 3499 now x 3.5, 12 at most (babadb13), and blows at a lying man, acts 3850 to 3999, x 3.5 on all four, 9 at most (910917dc, offered to Main for m5); both ours, not from the disc, to be replaced after m5 by the disc's own numbers, matched by the moves' names (sym-code's list), as most act numbers are other moves in 2011. Which dives and blows take from all four parts is in P 17.20 point 5, not in; to go by the touch, after m5. m5 is also to show a special with a weapon in hand: 30 or 31 on the head |
| ALL-81 | No stamina (new) | nothing runs out from running, striking or grappling; no exhausted state; a weapon is lost only by his own button, a hit or another act forced on him | P 17.29 | svr-fighter | written: stamina stays full in HCTP's rooms with the normal moves off (ac37aec7); merged, goes into m9 (Main, 26 Dec); not run. The option on and SYM's rooms keep 2011's |
| ALL-82 | Worn-out stance (new) | with one part under a fifth of its health he stands in 1705; walk, run and armed stand unchanged | P 17.30 | svr-fighter | written: 6e23346f, 70a263f5, for m10: 1705 once a part is under a fifth, the 13 stances left alone, empty hands, normal moves off; read against 17.30, agrees. Needs stances.ymb in the room set (97a3566c). Not built, not run |
| ALL-83 | Own stance and walk (new) | each man stands in the stance of his move table, backstage too: 40 different ones among 169; walk and run from it as well, nearly all the same | P 17.30 | svr-fighter | written: 6e23346f, 70a263f5, for m10: each man's own 2011 stance, normal moves off; needs stances.ymb as ALL-82. of 2011's 322 wrestler records 240 name 1700, 31 name 1775, one 1788 (no motion for it: 1700), 50 none (1700), where HCTP's 169 name 40. The walk stays 2011's. Not built, not run |
| ALL-84 | Price of a reversed special (new) | the man whose special is reversed pays his 1 all the same; the reverser needs no stock and pays nothing | P 17.31 | svr-fighter | written: the man who tried it loses 1, the reverser nothing (6a9110da, for m11); read against 17.31, agrees. Not built, not played |
| ALL-85 | Grab at a man in the air (new) | the target goes into 660 and loses health of the body; the grabber's meter gets the damage | P 17.31 | svr-fighter | written: the code reads a line `blow 660` from the package (b0623c1a, for m11); waits for the converter to write it. Not played |
| ALL-86 | The opponent's special, stolen (new) | anybody with 2 in stock, L2 held, first 30 updates of his own act: the other man's moves in place of his own; costs 2, reversed or not; the computer never | P 17.31 | svr-fighter | written: 6a9110da, 514c64de, for m11: two in stock, RB held, first 30 updates of his own act, the other man's moves in place of his own, costs 2, never the computer; read against 17.31, agrees. Not played. Rest: an act that starts anew from itself doesn't start the 30 updates again |
| ALL-87 | Buttons and window of a reversal (new) | L2 strikes, R2 grapples, both for a special; 18 to 6 updates by how often he has reversed, + half his ability | P 17.31-17.33 | svr-fighter | written: 6160cde3, d1fa2ad7, e890da32 (reversal.cpp), m11: PASSED without an aid on m11 and m12 (window 18 + half his ability, 2 less with each reversal, 16 at the least; each man's own rating from m12 on): players only, by P 17.32, read against it, agrees. One button by design: the port's controls, the same in every match type and remappable. Small departures: the count goes up by the act after a yes, not by the table of 26 acts; the press's age can be 1 off (2011's order within an update). The computer man's part (HCTP's own chance, P 17.33): written (e9cf8ef4, 26251df4, 7a7dd361, f2e445e5), in m12; until then as in 2011, difficulty included. On m12 it never rolled, his control was looked up in the wrong place; repaired in 2adb3aa8, not built. The lines stay out of the rooms until seen right in a game (68986e65). OURS: the groggy flag holds for the whole reaction; HCTP mostly drops it a few frames before the end. Who rides or holds a weapon can't reverse, as in HCTP (P 10.9; 63665b9f, in m12; hit reactions with a weapon in hand by 2011's word). Rest: the ends of moves. Left out: the referee's count of 5, the two people who always reverse. Main's 7 tests stand in 17.32 |
| ALL-88 | Weapons that bend (new) | the lid and the pipe 5 degrees a hit, the lid 50 in 15121, the can's bone 0.1 down a hit; 9 hits at most; the rooms' chair never | P 13.7 | svr-fighter | written: bend.cpp (52ee1403), bend= in the weapons' manifests (1956c4d1). Not run |
| ALL-89 | A badly hurt man's run (new) | runs as a fresh man, player and computer alike; only a whip's run gets longer | P 17.38 | svr-fighter | written: the run alone (the user, 28 Dec; Main's ruling): 11ff4a34 + ae21f9ac, for m26. While he runs 2011 picks speed and motion as for a fresh man, player and computer, HCTP's and SYM's rooms; the ring untouched. Read against P 17.38, agrees; potential, not built. Ours: he stops without the slide, the first update of a run is still the limp's, the match's STAMINA option still slows him. The walk: ALL-91 |
| ALL-90 | Holding the hurt part (new) | with that part under 20 of 100, after some blows and grapples: once legs 511, arms 512, head 513, body 514, as he next stands, walks or is dazed | P 17.38 | svr-fighter | written: b26e7ec5 (hurtpart.cpp), for m26; read against P 17.38, follows it; potential, not built. Ours: 2011's grapple moves are taken by their numbers, HCTP's few left-out numbers (6250-6299, 4400 to 4413) are not told apart; only in the rooms' own matches with the normal moves off, not on a trip from the ring |
| ALL-91 | A badly hurt man's walk (new) | walks as a fresh man, same motion and speed, whatever his parts have left | P 17.38 | svr-fighter | differs: 2011's limp and its slower walk stay when a part is empty; the user's yes of 28 Dec was for the run (Main's ruling) |
| ALL-92 | Replays in a ring match that goes through a room (new) | (HCTP: not looked at) | here | hctp-effects | written: a ring match's own recorder gets one for the rooms' objects, which carries the number of our history (91b83b08, not built, not run). Row: a ring match, trip, something broken late in the room, back, the match's end: the clip from before the hit shows it whole |

---------------------------------------------------------------------------------------------------
## Room 30, Arena Back Entrance

| id | what | HCTP | section | owner | port |
|---|---|---|---|---|---|
| 30-01 | Steam valve 210 and jet 32 | button opens (12036), again closes (12037), 121 ticks between, shuts itself after 250; body in the jet: 12047 | R 2.0, 1.4 | svr-fighter | done: played |
| 30-02 | Valve 210 drops the drums | opening it brings down 218 | R 2.0 | svr-fighter | done: aid |
| 30-03 | Steam valve 215 and jet 34 | the same; the jet also breaks pair acts | R 2.0, 1.4 | svr-fighter | done: aid; that it breaks pair acts is not run |
| 30-04 | Steam look and hiss | jets 32 and 34, SE 162, valve squeak SE 124 | E 1.4 | hctp-effects | done: HCTP's own steam (32, 34) from the disc. Started and timed right, but with a wrong picture on build 40; the corrected picture is not run. Sounds: ask hctp-audio |
| 30-05 | Switch 208 x2 | 12035; starts the crate cart and the shutter; dead until the cycle ends | R 2.0 | svr-fighter | done: played |
| 30-06 | Shutter 201 | opens, vanishes, closes behind the crates; SE 119 | R 2.0 | svr-fighter | done: played |
| 30-07 | Lamps 217 x2 | lit while the cycle runs | R 2.0 | hctp-effects | written: half seen: green up and down: seen in the game, build 45 with mods_b47c (runs/keep/user/b47c_panels.png). Red while the cycle runs: not seen yet |
| 30-08 | Crate cart 220 | drives out; a striking, running or whipped man on the way, anybody at its end: 340 (a pin is let go instead); crates fall 29 / 31, SE 144 | R 2.0 | svr-fighter | written: a pin is broken up and its men are not hit, as in HCTP (d026fc5e); in builds from 47, no result noted |
| 30-09 | Cardboard stack 202 | whipped man or running strike: collapses (33, SE 118), 12014, leaves weapon 56 | R 2.0 | svr-fighter | done: aid |
| 30-10 | Cardboard see-through | alpha 0.3 while a man is behind it (x 20..50, z -20..20) | P 10.1 | hctp-effects | done: same box, 0.3, at once; seen with a test aid (t33_see30) |
| 30-11 | Cage walls 203 x4, grab | button at the panel: 12045, twelve presses break it (12046, 12060), let go after 181 ticks without a press | R 2.0 | svr-fighter | written: in build 43 by core's list (12 presses); not run |
| 30-12 | Cage wall broken | panel vanishes, top bar stays; walk through | R 2.0 | svr-fighter | done: both panels of a side go, aid |
| 30-13 | Cage walls, climb | from outside only: running into 0xDF, act 263, own run or whipped | P 3.1, 3.2a | svr-fighter | done: also from walking or the stick (ours) |
| 30-14 | Cage cells | hits and pick-ups between inside and outside are dropped until a wall breaks | R 1.5 | svr-fighter | done: not run on its own |
| 30-15 | Fence rattle | SE 66 in the acts, but no list has it: silent | S hctp_se | hctp-audio | done: silent: the acts' SE 66 keys have no sample line; so has SE 121 of room 31's 12679 |
| 30-16 | Railings 206 x2 | mask 13: falls (28, SE 33), vanishes, edge open for good; man 340 | R 2.0 | svr-fighter | done: aid |
| 30-17 | Pipes 209 | mask 13: fall (24, SE 78), man 340, weapon 148 after 60 ticks | R 2.0 | svr-fighter | done: aid |
| 30-18 | Drums 218 | mask 13 or the valve: fall (26, SE 120), 12014 variant 0 or 4 even for a striker; weapon 57 | R 2.0 | svr-fighter | done: aid |
| 30-19 | Drums see-through | alpha 0.3 while a man is behind them | P 10.1 | hctp-effects | done: same box, 0.3, at once; seen with a test aid (t33_see30) |
| 30-20 | Crate 207, whipped in | thrower's back to it ±30°, within 5: pair 12034, shut in, climbs out 12043 | R 2.0, P 14.4 | svr-fighter | written: HCTP's back-to-it rule is in (da036264, 6b64a02d); not run |
| 30-21 | Crate 207, run in | facing it: 12032 alone | R 2.0 | svr-fighter | done: played with a whipped man; own run aid |
| 30-22 | Crate 207 side and top | climb (256, 1), whipped 664; on to the walkway (256, 2) / (262, 2) | P 3.1 | svr-fighter | done: side whip played, the rest aid |
| 30-23 | Whipped man and a weapon, 15740 / 15750 | a whipped man against a weapon that stands there: pair with it, 15740 along it, 15750 across it | P 17.2 | svr-fighter | by design: cannot come up backstage: HCTP plays it only at a wall of kind 0xFD that belongs to an object of class 11, a table standing there (CaseDash 0x1ef590, PlaceStandard 0x1ddcc0). The only 0xFD wall backstage is the crate's own in room 30: the climb (262, 2), which is in |
| 30-24 | Roof halves 212, 213 | second knock-down on them: both fall, men fall through; climb-out walls 221 / 222 switch on | R 2.0, 3.4 | svr-fighter | done: aid |
| 30-25 | Climb out of the broken roof 0xDB | human only, standing, stick into the wall: 12092 | R 3.3 | svr-fighter | done: not run |
| 30-26 | Ladder 0xF4 | run into it: 263 at (-46, 0, 55); one man at a time | P 3.1 | svr-fighter | done: also from walking or the stick (ours) |
| 30-27 | Jump down from the walkway | button plus stick at the open edge: 12572 | R 3.5 | svr-fighter | written: from the walkway and the cage top, by the stick (d026fc5e); in builds from 47, no result noted |
| 30-28 | Edge nudges over the room | off crate, cage and roof hole: small push, 660 | R 3.4 | svr-fighter | done: aid |
| 30-29 | Trash cans 230, 231, weapons 9, 8 | three cans, one lid at start | R 2.0, P 8.2 | hctp-weapons | done: manifest weapons=: three hctp_can and one hctp_lid at HCTP's places, lying (15000); models HCTP's own; played by the user as stock-like weapons (can = trash can, lid = chair motions) |
| 30-30 | Gate 201, ramp to the arena | 15919, leads to the arena | D 1.5 | svr-fighter | missing: no gate to an arena; a way to try is in re_doors.md section 3 (a second match load with another arena number), not proven |
| 30-31 | Gate 202, door to the training room | 15900 with the leaf | D 1.5 | svr-fighter | done: aid |
| 30-32 | Gate 204, double door to the car park | 15902 with both leaves | D 1.5 | svr-fighter | done: played |
| 30-33 | Fixed cameras | five areas: cage front, centre, machine left and right, under the net | C 1.4 | svr-fighter | written: in the branch (a34659c3), works only with the camera lines of mods_b47; in builds from 47, no result noted |
| 30-34 | COM breaks out of the cage | presses the wall twelve times when shut in | P 8.3 | svr-fighter | done: its own cage way (follow.cpp), not run on its own |
| 30-35 | COM goes up after a man on the walkway | rule 0x1E07; jumps down when the target is 10 lower | P 4.2, 8.3 | svr-fighter | done: by known ways and climb walls, not rule 0x1E07 |
| 30-36 | COM and the cardboard | on the way to his target, wall there 0xDA: runs to it and strikes; no whip | P 17.11 | svr-fighter | written: the computer runs at the cardboard boxes when they stand between him and his man (77729604); written 25 Dec, in the builds since m8, not run (potential) |
| 30-37 | Ambience | entry 10, machine drone | A 1.3 | hctp-audio | done: entry 10; played |
| 30-38 | Floor material | wood or grating (2) on the upper floor, plain (1) below, one metal patch (9) | here, N2 | hctp-audio | written: written (1375c691, sets from mods_b44), not heard; HCTP's own acts only |
| 30-39 | Blinking light (new) | stage model 41: its texture jumps by nearly half its width a draw | here, N10 | hctp-effects | done: the glint (41) had been left out completely, not drawn weakly. Now additive and jumping as in HCTP. Offline only, not run |

---------------------------------------------------------------------------------------------------
## Room 31, Parking Lot

| id | what | HCTP | section | owner | port |
|---|---|---|---|---|---|
| 31-01 | Cars 310, 318, side A | mask 13, once: glass and part A fly off (35), 12014, SE 33 | P 11.4 | svr-fighter | done: aid |
| 31-02 | Cars, side B | mask 13, once: dented (34), part B, smoke for 300 ticks, 12014 | P 11.4 | svr-fighter | done: aid |
| 31-03 | Cars crushed | both sides broken, then a man takes damage on the roof: act 36, SE 111 + 33, puff of smoke | P 11.4 | svr-fighter | written: code 99377195, c12eb547, lower shape from the converter 6f28d12c, in the sets since; not run |
| 31-04 | Cars after the crush | whipped man: 12014 again, car act 37 | P 11.4 | svr-fighter | done: not run |
| 31-05 | Cars never explode | no code for it | P 11.4 | svr-fighter | done |
| 31-06 | Climb on a car | run 256, whipped 262; roof edges open all round | P 3.1, 3.2a | svr-fighter | done: aid; also from walking or the stick (ours) |
| 31-07 | Car smoke | 58 / 59 for 300 ticks, 55 / 56 for 10 | E 1.4 | hctp-effects | done: rows 58/59 for 300, 55/56 for 10, HCTP's own smoke; not run |
| 31-08 | Generator 311 | mask 13 and he faces it ±45°: 12079; back or side: nothing; again after 300 | P 14.4 | svr-fighter | written: in build 43 by core's list (facing judged, da036264); not run |
| 31-09 | Generator show | sparks in three bursts, room lights to 0.15 for 160 ticks, white glare | E 1.4 | hctp-effects | written: light change as 'show' lines, glow and bounce of the sparks: mods_b47b, core 47. Until then the whole picture is darkened |
| 31-10 | Fence 319 | mask 13: falls (93, SE 75), 12014 | R 2.1 | svr-fighter | done: played |
| 31-11 | Trailer 317, whipped in | THROWER's back to it ±30°, root x 85..100: pair 12078, x 84.02 | P 14 | svr-fighter | written: HCTP's back-to-it rule is in and the sticking is out (da036264, 6b64a02d); the user's wish of 23 Dec; not run |
| 31-12 | Trailer climb | running into its low strip: 12523, up on the roof | P 10.5 | svr-fighter | done: played; also from walking or the stick (ours) |
| 31-13 | Trailer, thrown off | grapple throw at the roof's edge: pair 12524 | P 10.5 | svr-fighter | written: the throw off the trailer's roof, 12524 (23941093); in builds from 47, no result noted |
| 31-14 | Trailer edge | walks or is hit off: 660, 34.5 deep, 676 | P 11.1 | svr-fighter | done: aid, 4 of 4 |
| 31-15 | Oil drum 340 | mask 13: falls (94, SE 120), 12014; see-through while a man is behind it | R 2.1 | svr-fighter | done: aid |
| 31-16 | Box 341 | mask 13: act 96, 12014, again after 60, always solid | R 2.1 | svr-fighter | done: aid |
| 31-17 | Box platform | run into its face: climb 256 / 262; open to east and south | P 3.2a | svr-fighter | done: aid |
| 31-18 | Forklift get on | button at either side: 12080 / 12081 | P 10.4 | svr-fighter | done: played. Getting off beside a wall: since 78669fc4 ours holds him off it. HCTP does not (P 10.4): his push-out is off through 12084 and he can end in the wall. Ours on purpose, so that nobody gets stuck |
| 31-19 | Forklift drive | forward, brake, reverse, steer; engine SE 150; exhaust | P 10.4 | svr-fighter | done: played. Driving, braking, reversing as in HCTP (m14). On m16 it got stuck for good at the trailer's edge (tm16_offf_2); with HCTP's wall rule (P 17.34, 72d14691) it came out 4 of 4 on m18 (tm18_offf, aid) and drove well on m22 (tm22_veh15f, aid) |
| 31-20 | Forklift pushes men | reflect spheres | P 10.4 | svr-fighter | written: HCTP's balls 0 to 2 and the loaded crate's, 0.1 x overlap a pair, away from the lift's middle, walking or not; the solid box round the lift is gone (79dd4195, for m16; read against P 17.6, agrees), a lying man with all four of his balls (4a34d089, read, agrees).. On m16 men walked right through the parked lift, 10 of 10 (tm16_fork16_2): the push was undone by the walk's next step; cured by 320d65a2: on m18 nobody walks through it, 9 of 9 ways (tm18_fork16, aid; walking at the crate's end not run). Rest: the driven lift against a man, not seen on any build yet. Builds up to m14 push him further out than HCTP, by my wrong table of before 26 Dec |
| 31-21 | Forklift tips its crate | Circle: crate falls (86), 340 for men it touches | P 10.4, 11.6 | svr-fighter | done: played; onto a man aid |
| 31-22 | Forklift reload | forks down at zone 321: a new crate fades in | P 11.6 | svr-fighter | done: played |
| 31-23 | Forklift driver hit | any hit or grapple throws him off: 12091, 683, 446 | P 10.9 | svr-fighter | written: played. m14 (test aid): grabbed off from the side 3 of 3, no damage and the grabber free after it, as in HCTP (P 10.9: a blow, no hold); struck and hit by a thrown chair too. In HCTP the grapple also reaches from behind (by his height and whether he presses on), never from the front; those two still to be tried. The grab now goes by HCTP's own ball test instead of our distance (79dd4195): in the builds since m16, not run; blows passed on m14 as they are |
| 31-24 | Forklift camera point | camera also frames a point ahead of it | C 2.1 | svr-fighter | written: in the branch (a34659c3), works only with the camera lines of mods_b47; in builds from 47, no result noted |
| 31-25 | Bike 35, get on, ride, get off | pick-up, speed, leans, stands | P 10.2 | svr-fighter | done: played. The bike on m12, measured in the log of tm12_veh12b (test aid): rolling out it loses 0.010 an update, from 1.30 (58 updates in a row, then something in its way stopped it); with RB 0.030, HCTP's brake and drag together. Getting off passed on m14 (test aid, tm14_veh13b): Y counts at speed once A is let go of, he loses 0.03 an update and rolls on with the bike; stands at once after reversing. Beside a wall he went through it on m15; since 78669fc4 he is held off as in HCTP (m16, tm16_offb: passed), and the bike slides away with him until tick 80 (4684403a), as there (P 10.2). From 453fb62a (for the next build) walls hold it by HCTP's own four balls, 6.5 before and 12.5 behind (P 17.34) |
| 31-26 | Bike grab, drag, throw | Circle: 12090, 12087, 12088, 12089; how far he flies | P 10.2b, 11.2 | svr-fighter | done: played; too short so far, a potential fix is in the branch (not run) |
| 31-27 | Bike meets a man | no hit: he is only pushed aside | P 10.2 | svr-fighter | done: men are pushed aside, not hit |
| 31-28 | Rider hit | falls off, bike free | P 10.9 | svr-fighter | done: played (by blows). That a thrown weapon hits him too: ALL-66 |
| 31-29 | Bike exhaust, tyre marks, SE 148 | rows 42, 43 while riding | E 1.4 | hctp-effects | written: exhaust 42 and marks 43 in mods_b45, core 43. HCTP has no tyre squeal: SE 148 is the bike's engine and plays (hctp-audio); its pitch follows the speed on Windows only (551a5958, in builds from 47); the bike's other act sounds are in set mods_b49 (a3b3eb1d). Not run, not heard |
| 31-30 | Bike back in its place | reset at a door (`gmStageMoveRear`) | D 1.2 | svr-fighter | differs: it stays where it was left |
| 31-31 | Hammer 102 | at (-10, 0, -15) from the start | W 2 | hctp-weapons | done: weapons=hctp_hammer at the start place (2011 coordinates 150, 0, -422.7); moves as 2011's sledgehammer |
| 31-32 | Background car 312 | drives past outside, no contact | R 2.1 | hctp-effects | done: two cars take turns on the path 312-315; speed (1.6 a frame) and the least wait (60) are guesses; picture: ? |
| 31-33 | Gate 205, double door in | 15902 with both leaves | D 1.5 | svr-fighter | done: played |
| 31-34 | Gate 206, the road out | 15919; to room 34, or 35 when the match started in stages 0x16 / 0x17 | D 1.5 | svr-fighter | done: aid; to 35 in the fountain world |
| 31-35 | Fixed cameras | four areas: generator, beside and in front of the trailer, middle | C 1.4 | svr-fighter | written: in the branch (a34659c3), works only with the camera lines of mods_b47; in builds from 47, no result noted |
| 31-36 | COM climbs after a man up high | rule 0x1F01 | P 4.2 | svr-fighter | done: played |
| 31-37 | COM rides forklift and bike | 30 % when the other is 25 or more away; eight points, two laps; 10 % gets off | P 10.9 | svr-fighter | done: played |
| 31-38 | Ambience | entry 11, car park rumble | A 1.3 | hctp-audio | done: entry 11; played |
| 31-39 | Car hits sound | SE 33 variant 5, car metal | E 1.6 | hctp-audio | written: written (1375c691, in builds from 42), not heard: full volume from anywhere |
| 31-40 | Wheels of the passing cars (new) | textures scroll on 1285, 1286 [L wheels] | here, N10 | hctp-effects | written: the mirrored picture is worked into the windows at its mean (88f1fad3), mods_b47b, any build. It does not slide: 2011 props have no moving texture |
| 31-41 | Bike's brake light and shadow (new) | braking or reversing: a tail light with a short trail (model 1338); a painted shadow under the bike (1337) | here, N11 | hctp-effects | written: 1337 and 1338 in mods_b45, core 43. Not run |
| 31-42 | Forklift pushes loose weapons (new) | thrown or lying: moved by the lift's balls, no bounce | P 17.6 | svr-fighter | written: all the lift's balls and the tipped crate's push a loose weapon by 0.1 x overlap a pair, only its place moved (91d11620; read against P 17.6, agrees). In the builds since m17, not run. The tipped crate's ball still sits 8 too near the lift and 2 too low (numbers sent 27 Dec); a weapon in the hand doesn't add its balls to the man's |

---------------------------------------------------------------------------------------------------
## Room 32, Training Room

| id | what | HCTP | section | owner | port |
|---|---|---|---|---|---|
| 32-01 | Lockers 400 x2 | whipped (or 660): shut in 12071, 120 ticks, out 12072; once each; door becomes weapon 55 | R 2.2 | svr-fighter | done: played |
| 32-02 | Locker sounds | SE 126, 127, 129 | E 1.4 | hctp-audio | done: 126, 127, 129; played (build 37) |
| 32-03 | Toilet 405 | whipped: 12076, door closes, out 12077; again and again | P 10.7 | svr-fighter | written: played; its door is solid and goes with the door since 4f56c65a, in the builds since m8, not run (17.28) |
| 32-04 | Showers 420 x2 | whipped: 12086, doors 92, water stops, steam, water back; again after 300 | R 2.2 | svr-fighter | done: played |
| 32-05 | Shower water and steam | rows 35, 36, 37 | E 14 | hctp-effects | done: water 180 updates, steam from 10 on; seen on build 40 (test aid) |
| 32-06 | Sandbag 415 swings | strikes, run strikes, weapons, whips push it; solid; SE 138 | R 2.2 | svr-fighter | written: swings and is pushed (aid); keeps men out of it since 99377195, in the builds since m8, not run (17.28) |
| 32-07 | Sandbag hits men | swinging hard: 340 or 342 to men on their feet | R 2.2 | svr-fighter | done: aid |
| 32-08 | Sandbag cracks the wall 430 | when it swings into it | R 2.2 | svr-fighter | written: the bag breaks the wall while its push runs, and swings back (8f0d2a98); in builds from 47, no result noted |
| 32-09 | Training machines 425 x3 | button: 12073, faster by mashing 12074, 12075, SmackDown meter up, off by button or hit (12059) | R 2.2 | svr-fighter | written: by HCTP's ten-press rule, on 2011's momentum meter (8f0d2a98); in builds from 47, no result noted |
| 32-10 | Wall 430 | whipped or running strike, two hits: cracked, then broken; pieces fall and fade; way open | P 9 | svr-fighter | done: aid |
| 32-11 | Wall dust and debris | rows 60, 61, SE 140 | E 1.4 | hctp-effects | done: rows 60/61 for 90 updates, HCTP's own; the start is in the log, the look not run. SE 140: ask hctp-audio |
| 32-12 | TV 435 | whipped, or the wall breaking: falls (80, 81), sparks 54, lights flicker, becomes weapon 53 | R 2.2 | svr-fighter | written: the light change as 'show' lines, needs mods_b47 (a129b7b2); in builds from 47, no result noted |
| 32-13 | Light flicker at the TV | motion light 7 on slot 3 until the act ends | R 2.2 | hctp-effects | written: sparks HCTP's own; the light flicker as 'show' lines: mods_b47b, core 47 |
| 32-14 | Shelves 440 x4, 445 | whipped: shake every time (78, 79), 12014 | R 2.2 | svr-fighter | done: aid |
| 32-15 | Things on shelves 460, 465, 466 | fall once; 465 gives bat 7, 466 chair 4 | R 2.2 | svr-fighter | done: aid |
| 32-16 | Pipe stands 467, 468 x2 | whipped: shake; pipes fall, weapon 148 each | R 2.2 | svr-fighter | done: not run on its own |
| 32-17 | Spot 469 | nothing: its sparks (62, a swung TV) never start | P 13.11 | hctp-effects | done: as HCTP: nothing happens. HCTP has the spot but never sets the flag it waits for, so its sparks are never seen (P 13.11) |
| 32-18 | Gate 203 | 15907 with the leaf, to room 30 | D 1.5 | svr-fighter | done: aid |
| 32-19 | Fixed cameras | two areas: before the wall, before the back | C 1.4 | svr-fighter | written: in the branch (a34659c3), works only with the camera lines of mods_b47; in builds from 47, no result noted |
| 32-20 | Weapons TV 53, door 55, bat 7, chair 4, pipe 148 | own acts per type | P 13, W 2 | hctp-weapons | written: places played; the motions of TV, door, bat, chair and pipe are in the banks since mods_b51 (74eb7ced); not run |
| 32-21 | Ambience | entry 12, gym buzz | A 1.3 | hctp-audio | done: entry 12; played |
| 32-22 | Plain floor | variant 1 everywhere | here, N2 | hctp-audio | written: written (1375c691, sets from mods_b44), not heard; HCTP's own acts only |

---------------------------------------------------------------------------------------------------
## Room 33, Times Square

| id | what | HCTP | section | owner | port |
|---|---|---|---|---|---|
| 33-01 | Taxis drive | six for up to 3 men, else 9 - men; three lanes, four kinds, random speed and waits | P 11.4 3b | svr-fighter | done: not run (four kinds, speeds, waits) |
| 33-02 | Taxi runs a man over | walking, running or taunting only: (12014, 0), SE 110 | R 2.3 | svr-fighter | done: not run with the new speeds; taunting men are not run over |
| 33-03 | Taxi brakes | for men, weapons or a taxi ahead | P 11.4 | svr-fighter | written: for weapons lying ahead too (d7f293fc); in builds from 47, no result noted |
| 33-04 | Standing on a taxi | carried while it creeps; it slows or stops; climb onto bonnet or boot 0xD9 | P 11.4 | svr-fighter | done: stood on, climbed, ridden (d7f293fc). On m18 he slid off again after 10 of 18 climbs; cured by 279115ca (P 17.37): on m22 he climbed it 10 times from the front and both sides and stood on it 10 times, and it creeps on under him (tm22_taxi20, aid, opponent quiet) |
| 33-05 | Taxi explodes | diver, jumper or a man hurt on its roof; 12015 or 660 within 70 (140 for the long one); chain | P 11.4 | svr-fighter | done: not run; no shake, no light of its own |
| 33-06 | Explosion look and sound | smoke 13, 21, eight lights, shake, SE 109, wreck flickers | P 11.4, E 1.4 | hctp-effects | written: 13 / 21 HCTP's own; light flash as 'show' lines, mods_b47b, core 47; camera shake numbers read (re_effects.md 18), core 47 |
| 33-07 | Tyre after it | weapon 52, two at most | P 11.4 | hctp-weapons | done: weapon 540 line: hctp_hubcap left by a blown-up taxi, at most two (kTyres in room33.cpp); in mods_b43, needs svr-fighter's 0153b849, not run. Its flight is in ALL-66 |
| 33-08 | Helicopter flies | own path, rotor SE 159, comes low | R 2.3 | svr-fighter | done: aid |
| 33-09 | Helicopter ladder | button when low: 12000, hang 12001 | P 1 | svr-fighter | done: aid |
| 33-10 | Letting go of it | Triangle 12502, Square 12503, Cross dive | P 1 | svr-fighter | written: the dive from the helicopter is in (2333701b, build 44); not run |
| 33-11 | Rider hits a pole top | sparks 23, 24, falls 12503 | R 2.3 | svr-fighter | written: lamp tops and the far edge: sparks, he falls (338c8313); in builds from 47, no result noted |
| 33-12 | Rider pulled off his act | a hanging man changed to any other act is let go at once; 12020 = a man jumping from the pole takes over the place | P 17.3 | svr-fighter | written: 12020: a man jumping from the pole takes the place (338c8313); in builds from 47, no result noted |
| 33-13 | Poles 517-520 climb | button: 12009; height only in the motion | P 11.5 | svr-fighter | done: aid |
| 33-14 | On the pole | turn 3° a tick, Cross dive, Square jump 12510, 600 ticks by itself; no climb down (USER wants one) | P 11.5 | svr-fighter | differs: user's wish: Y climbs down. No turning, no Cross dive |
| 33-15 | Shop windows 550 x4 | whipped: glass and dust, SE 154, 12014, weapon 12 | R 2.3 | svr-fighter | done: not run |
| 33-16 | Glass and dust look | rows 38, 39 | E 1.4 | hctp-effects | done: rows 38/39 for 60 updates, HCTP's own; the start is in the log, the look not run |
| 33-17 | Ladder walls 0xE0 x2 | run: 12069, one man at a time | P 3.1 | svr-fighter | done: played by the COM |
| 33-18 | Wall 0xE6 x7 | run: 12517 | P 3.1 | svr-fighter | done: played by the COM |
| 33-19 | Ladder down | button and stick at the two tops: 12070 | R 3.6 | svr-fighter | done: by Y and the prompt, no stick test; aid |
| 33-20 | Roof edge pushes | in y -109..-75 and -59..-30: pushed toward the street, 660 | P 3.2a | svr-fighter | done: played |
| 33-21 | Spot 544 | a thrown tyre (52) that hits a man stops; no sparks | P 13.11 | hctp-effects | done: as HCTP: no sparks, its code never starts 25 / 26 (P 13.11). A thrown tyre that hits a man stops, others fly on (ALL-66, d6c4609e); not run |
| 33-22 | Neon 531, traffic, people | drawn only | R 2.3 | hctp-effects | done: neon and lanes in the mod; the people are on the see-through layer, drawn again only since mods_b41 (potential fix, not confirmed in a picture). Four taxi models: not run |
| 33-23 | Street vents | none: rows 13, 17, 21-26 are parked emitters, off until the taxis, the helicopter or the sign use them (corrected) | E 1.4 | hctp-effects | done: as HCTP: no standing vents. 13/21 are started by the explosion only (not run); 23/24 and 25/26 are never started, see 33-11 and 33-21 |
| 33-24 | Gate 210 | 15909, runs off, to room 34 | D 1.5 | svr-fighter | done: aid |
| 33-25 | Camera | no fixed areas; bracket heading as everywhere; heli has none of its own | C 3.3, 1.4 | svr-fighter | done |
| 33-26 | COM goes up the ladders | through the two roofs | P 8.3 | svr-fighter | done: played |
| 33-27 | COM takes the helicopter | 30 % per decision in three situations, there and within 120 | P 17.27 | svr-fighter | written: helicopter 30%, the ride, the dive, the change of target (2c5ff24e, 7109715a, e44c17c6). A pole's top is nothing he chooses in HCTP either (P 17.27); written 25 Dec, in the builds since m8, not run (potential) |
| 33-28 | Ambience | entry 13, street | A 1.3 | hctp-audio | done: entry 13; played |
| 33-29 | Boards and crowds move (new) | stage models 22 (the SmackDown boards) and 43 (people) scroll sideways; also taxi 1101's wheels and the helicopter's rotor [L] | here, N10 | hctp-effects | written: headlights, rotor, windows, tail lamp, dust, the two marks: mods_b47b; the core has to place taxilights and helimark and set the lamp. Taxi windows are in, any build. The helicopter is faint (added at 0.3) for the last 112 ticks of its flight: the set's part is written on 29 Dec, in no set yet; the game's part is a patch for the core, effects-heli-faint.patch |
| 33-30 | Searchlights (new) | three coloured light pools (stage models 45-47) sweep over the ground, 7 to 8 s a round | here, N12 | hctp-effects | done: 45-47 additive, moved by 13300-13302. Offline only, not run |
| 33-31 | Flashes along the house fronts (new, found by hctp-effects) | stage model 48: short flashes high on the fronts, one a second | here, N12 | hctp-effects | done: 48 flashes once a second by light set 3305, its steady part beside it. Offline only, not run |

---------------------------------------------------------------------------------------------------
## Room 34, Outside the Arena

| id | what | HCTP | section | owner | port |
|---|---|---|---|---|---|
| 34-01 | Extinguisher 610 | one weapon 13 is made at (-0.15, 50.65, -33.89) again whenever slot 2 is free [L] | here, N3 | hctp-weapons | done: it lies there from the bell; nothing to write for making it again: all men change rooms together, so none can be carried out of an occupied room 34 (svr-fighter, 25 Dec); not run |
| 34-02 | Extinguisher, low spray | hold the button standing or walking: a shot now and then, spray 40, SE 157 | here, N3 | hctp-weapons | written: 30 updates a press, a shot on each 8th, 1 in 8 while held, 1 unit an update (cf0b4db6, 25 Dec); in the builds since m8, not run |
| 34-03 | Extinguisher, high spray | the special 15250: a shot every 5 ticks, spray 41 | here, N3 | hctp-weapons | written: 15250 with the stick up or down, a shot every 5 updates, 2 units (cf0b4db6, 25 Dec); in the builds since m8, not run |
| 34-04 | Spray hits a man | facing it: 300 (three kinds); from behind: 370; from a side: 390 / 391 | here, N3 | hctp-weapons | written: HCTP's own reactions are in every room's bank (135b217d) and the code plays them (5c46d1a2); not seen since, the passes so far were with 2011's stand-in |
| 34-05 | Extinguisher runs empty | 300 units, low 1 a tick, high 2: then he throws it away (15090) | here, N3 | hctp-weapons | written: 300 units in each; empty: 15090 toward his target, full again (cf0b4db6, 25 Dec); in the builds since m8, not run |
| 34-06 | Spray look | rows 40, 41 | E 1.4 | hctp-effects | written: rows 40 / 41 with one emitter a man, 3 before him and 10 up, sound 157 once a spray, as in HCTP (cf0b4db6, 440e18f1, 25 Dec); in the builds since m8, not run |
| 34-07 | Weapons at start | lid 8, can 9, cart 10, tyre 52 x2, hammer 102, `@w` | P 8.2 | hctp-weapons | done: lid, can, two tyres, hammer and the extinguisher placed as weapons; the cart, which HCTP keeps in a weapon slot but nobody carries or swings, is the pushed prop with HCTP's acts (34-08, played) |
| 34-08 | Shopping cart 10 | push, ram, put a man in it, let it roll | P 10.3, 11.3 | svr-fighter | written: the run by HCTP's rule (P 17.35) since fa663880: 0.8 at once, no steering, ends only at a wall met nearly head-on; PASS on m22, 11 of 12 runs, the twelfth began at a wall (tm22_cartrun, aid). The port's: the button is held. Ours: a computer man's changed stick counts as a new press. the walk forwards plays HCTP's 15030 (key 12952) since 087e4d47, before that the backwards walk; potential, in the builds since m8, not run. The rest played and aid; damage 4 a part, the man in the cart not run; the sounds of the cart's acts are in set mods_b49 (a3b3eb1d), not heard |
| 34-09 | Spot 544 | copied from room 33, far outside: never met | R 2.4 | hctp-effects | done: placed, does nothing |
| 34-10 | Street vents 25, 26 | far outside: never seen | R 2.4 | hctp-effects | done: left out |
| 34-11 | Black sky | no sky in play | E 7.1 | hctp-effects | done: black, as HCTP; seen |
| 34-12 | Gate 207 | 15919, to room 31 | D 1.5 | svr-fighter | done: aid |
| 34-13 | Gate 209 | 15909, to room 33; needs shop item 11, "Times Square" | D 1.1, 1.5 | svr-fighter | differs: stays open from the start (coordinator, 24 Dec): hide item 11 is a shop unlock (HideCtrl), 2011 has no shop to buy it in, and a gate that never opens would not be HCTP's either. The user was told |
| 34-14 | Camera | no fixed areas | C 1.4 | svr-fighter | done |
| 34-15 | COM | goes straight after his target, no cell limit; only walls stop him | P 17.27 | svr-fighter | written: our steering goes straight at the target, as HCTP's walk command does; no code needed (svr-fighter, 25 Dec), not looked at in 34 |
| 34-16 | Ambience | entry 14, street | A 1.3 | hctp-audio | done: entry 14; played |
| 34-17 | Crowd moves (new) | stage model 7 (people) scrolls slowly | here, N10 | hctp-effects | done: the people scroll. Offline only, not run |
| 34-18 | Cart pushed any way but forwards (new; rooms 34 and 35) | four walks by the stick against the direction to his target: 15030 forward, 15040 back, 15050 to his left, 15060 to his right | P 13.1 | svr-fighter | written: for the weapons build: the cart points at his opponent, he goes the way of the stick, 15030-15060 by quarter turns, and turns 9 degrees an update as in HCTP (e5abe098, f3e2e12f, 25 Dec); in the builds since m8, not run |

---------------------------------------------------------------------------------------------------
## Room 35, Fountain Square

| id | what | HCTP | section | owner | port |
|---|---|---|---|---|---|
| 35-01 | Lions 700, 701 | own run along a line ±5.7°: climb 12005-12007, stand on it; hold Cross or 601 ticks: 3550 dive | R 2.5, P 3.1 | svr-fighter | written: the dive from the lion is in (2333701b, build 44); not run |
| 35-02 | Lion dust | rows 15, 16 | E 1.4 | hctp-effects | done: rows 15/16, HCTP's own sand, 40 updates after the dive for 60; that wait is a guess; not run |
| 35-03 | Fountain rim 0xE3 | run or whipped: 12021, up on the middle | P 11.4b | svr-fighter | done: not run |
| 35-04 | Fountain throw 710, 711 | thrower's back to it ±22.5°, ticks 48..50, within 24.5: pair 12027 | P 14.4 | svr-fighter | written: HCTP's back-to-it rule is in and the sticking is out (da036264, 6b64a02d); not run |
| 35-05 | Fountain water 705, 706 | textures of water and bowl scroll all the time, water added to the picture; the models themselves stand still (corrected) | E 7.3, N10 | hctp-effects | done: basin (30), falling water (all four layers) and the thin water on the bowl: additive or see-through as HCTP, each with its scroll. Offline only, not run |
| 35-06 | Fountain spray | jets, splash, mist, ring, centre | E 7.5, 14 | hctp-effects | done: jets, splash, mist, ring from HCTP's numbers. Shape and steadiness seen on build 40 with a wrong picture; the corrected picture not run. Centre 11/12 left out: they stay under the floor in HCTP |
| 35-07 | Tower see-through | the tower in the middle fades to alpha 28 of 128 while a man is behind it (x ±22, z 35..140) | P 10.1, N8 | hctp-effects | done: "stagefade" line: same box, 28/128, HCTP's ramp; seen with a test aid (t33_see35), leaves faint slabs. Already in re_play_rules 10.1 |
| 35-08 | Flood 702 | never happens | R 2.5 | svr-fighter | done |
| 35-09 | Weapons at start | 8, 9, cart 10, hammer 102, `@w` | P 8.2 | hctp-weapons | done: lid, can, hammer as weapons; the cart as 34-07 (35-10, played) |
| 35-10 | Shopping cart 10 | as room 34 | P 10.3 | svr-fighter | written: as 34-08, whose run passed on m22; in this room not run |
| 35-11 | Gate 208 | 15919, to room 31 | D 1.5 | svr-fighter | done: aid |
| 35-12 | Fixed cameras | four areas: two centre, upper left, upper right | C 1.4 | svr-fighter | written: in the branch (a34659c3), works only with the camera lines of mods_b47; in builds from 47, no result noted |
| 35-13 | COM picks no weapon up here (new) | the pick-up command does nothing here; he chooses again | P 17.27 | svr-fighter | written: the computer never picks a weapon up in 35 (2c5ff24e); written 25 Dec, in the builds since m8, not run (potential) |
| 35-14 | Ambience | entry 15 and the loop SE 319 | A 1.3 | hctp-audio | differs: entry 15 played. The water is SE 319's own two samples laid in crossfaded pieces, without HCTP's short pulse (our choice after the user's complaint); this new file is not heard yet |
| 35-15 | Fountain floor sound (new) | rim and basin faces are material 6: wet steps and falls | here, N2 | hctp-audio | written: written (1375c691, sets from mods_b44), not heard; HCTP's own acts only |
| 35-16 | Water of the square (new) | the corner basins: stage models 6 (falling water) and 30 (the water itself, two layers) scroll | here, N10 | hctp-effects | done: 6 and 30 with their scrolls. Offline only, not run |

---------------------------------------------------------------------------------------------------
## Room 36, Fountain Square, flooded

| id | what | HCTP | section | owner | port |
|---|---|---|---|---|---|
| 36-01 | Not on HCTP's stage list | reached by no gate: a stage by itself | P 12.1 | svr-fighter | differs: offered as a row of its own; stays (coordinator) |
| 36-02 | Water 0xE2 | run or whipped into it: 12028 | P 3.1 | svr-fighter | done: not run |
| 36-03 | Man in the water | known per man (709) | R 2.5 | svr-fighter | written: known per man; asked by the spray, the rings and the floor sounds (02c93add); in builds from 47, no result noted |
| 36-04 | Ripples (new) | a man moving in the water makes rings on the water surface | here, N9 | hctp-effects | written: rings where the man wades, ids 235-243, mods_b47b, core 47. A flat ring for a wave 0.03-0.06 high; strength a guess |
| 36-05 | Splashes (new) | small spray at a man's feet while he moves in the water | here, N9 | hctp-effects | written: spray, ids 232-234, mods_b47b, core 47. Not run |
| 36-06 | Wet footsteps (new) | steps and falls of a man in the water use material 6 | here, N2 | hctp-audio | written: written (bfdd7439, build 43), not heard; HCTP's own acts only |
| 36-07 | Lions 700, 701 | as room 35, but no plinth walls | R 2.5 | svr-fighter | by design: climb and dive (aid). The plinths stay solid: the user's decision, 26 Dec. In HCTP nothing is solid there (17.28) |
| 36-08 | Tower 707 | stands, solid, never falls | R 2.5 | svr-fighter | done |
| 36-09 | Fountains, water surface | rows 0-7, 9, 11, 12, 15, 16 | E 1.4 | hctp-effects | written: rows 0, 1, 3-7, 15, 16 as in room 35; the water in the two basins, and the mirror picture over it as seen from the middle of the room (HCTP: from the camera): mods_b47b, any build. Not run |
| 36-10 | Fountain throw | no 710 / 711 here; only the 0xE3 rim way, if the room has the rim [L] | R 2.5 | svr-fighter | written: the basins' faces are plain walls (b015c3ea), so nobody climbs in; the basins stay solid: the user's decision, 26 Dec. Not run |
| 36-11 | No mist, no generic move effect | 580 and its pool are not placed | R 2.5 | hctp-effects | done: none is made; a mist from 2011's own moves would still show: ? |
| 36-12 | Weapon 3, stone lion head (inside the tower, no man can reach it in HCTP: re_play_rules 8.2) | `@w` at start | P 8.2 | hctp-weapons | missing: weapons=none on purpose: weapon 3 is the stone lion's head inside the tower, which no HCTP player can reach (hctp-rules); left out by the coordinator's decision, so the picture is HCTP's |
| 36-13 | No fixed cameras, no gates | none in the data | C 1.4 | svr-fighter | done |
| 36-14 | Ambience | entry 1, the arena crowd bed; music at arena level | A 1.3 | hctp-audio | written: written; right in build 42's log (vol 1.47, +3.3 dB), not heard |
| 36-15 | Water of the square (new) | stage model 6 scrolls | here, N10 | hctp-effects | done: 6 with its scroll. Offline only, not run |

---------------------------------------------------------------------------------------------------
## Notes: what this audit added or corrected

**N1. Key 86 (0x56), damage and shake** [C] (`SetAttr` 0x1b41b4). In a pair act whose partner is in sync: camera shake and the damage call.
In any other act: the damage call only, **no shake**. re_effects 1.5 lists 12071, 12079 and 12086 as shaking; they are solo acts, so by this code
they do not. 12027, 12034 and 12078 do. Key 16 sets face and hand poses; it is not a shake (12078's line in re_play_rules 14.2 is corrected).

**N2. Sounds by floor** [C] (`PlaySE_FromAttribute` 0x3ad790; corrects re_audio 1.4 "Footsteps by floor: none").
* The second byte of a face's collision attribute is its material. `PlaceStandard` writes it to the man (+0x181) when it is not 0 or 0xFF; `ReflectControl`
  clears it at each pass.
* Backstage the sound's variant is that number, or **1** when it is 0. So variant 1 is the ordinary hard floor.
* Backstage SE **11..16** (falls on the ring mat) become SE **33**, with the same variant.
* Only SE 1, 2, 3 and 33 have material rows in the list: variants 0-7 and 9 (SE 2: 0, 1, 2, 6, 9). An asked variant without a row plays row 0 if there is one,
  else nothing.
* Materials in the rooms' floors [C data, meanings L]:

| room | floor material |
|---|---|
| 30 | 1 (none set), upper floor and roof halves partly **2**; one quad **9**; railings 9 and drums 8 on their sides |
| 31 | 1, one floor quad **9** |
| 32, 34 | 1 (34: 2 on six wall faces only) |
| 33 | 1; taxis' sides carry 16 (no such row) |
| 35 | 1, fountain faces **6** |
| 36 | 1; a man in the water gets **6** from the splash code (N9) |

  Added by hctp-audio (re_audio 14) [C]: with a man or a stage object as the source, the variant the caller asks for is not used, only the material.
  With no source object the caller's variant is used, at full volume without a distance fade.

**N3. The extinguisher in use** [C] (`GmSyoukakiControl`, `GmSyoukakiShot::Hit` 0x2df570).
* When weapon slot 2 is empty the object makes weapon 13 there. The place it passes is the room's origin (1, 0, 0) [L], not the object's own spot; the
  object's spot is outside the walkable area. The start lines of 50000.txt normally fill that slot.
* **Low:** strike button (Cross) held while standing or walking with it. A shot when the run counter is at 1 of 8, and at random 1 in 8 ticks. Particle 40, SE 157.
  It takes 1 unit a tick.
* **High:** during 15250, a shot every 5 ticks. Particle 41, SE 157. It takes 2 units a tick.
* **300 units.** At 0 he turns to his target's side and throws it away (15090); the next man finds it full again.
* **A man hit** (by the angle between the spray and his facing): from behind, within 45° → **370**; facing it, 135° or more → **300**, each one of three variants at
  random; from the sides → **390 / 391**. Not started again while he is in that act. Its reach was not decoded.

**N4. COM, two commands** [C].
* `CComCmd_PickUpNearWeapon` returns before it looks for a weapon in stage 35.
* The backstage whip (`CComCmd_HThrow2Fance` 0x283be0): it starts the whip, then holds one stick direction. The parameter is one of the eight directions, or
  0xFF = **up or down (away from or toward the camera) at random, half and half**. The code is the same for rooms 30-35, and it looks at no object. Which table rows
  call it and with which direction was not found.

**N5. Weapon spots 469 and 544** (`gmWeaponHitEvent`) [C, corrected 25 Dec: P 13.11]. No place is asked for and no sparks ever start. 469 (TV): dead, its flag is never set.
544 (tyre, rooms 33 and 34): a thrown tyre that has hit a man loses its speed and falls. Other thrown weapons fly on.

**N6. The end.** The count code (`CRef::Miteru`) also runs for the backstage rules [C]. It starts no pin camera there: `MakeFallCamera` returns for men in the backstage [C, corrected 23 Dec]. That no referee is drawn there is [L].
`SelectDoramockType` gives 1 (the winner's scene) for rules 0x10-0x16 [C]. Which scene is picked for whom: re_play_rules 15.4.

**N7. Act 12020** (42 frames, sub 111) [C]. A man attached to the helicopter whose act is not 12000, 12001 or 12020 is let go at once (12503). 12020 is the act of a man who jumps from the pole and takes over the hanging place (re_play_rules 17.3).

**N8. The tower in room 35** (`CTouTranslucence` 0x22c990) [C]. It tests men 0-6: x -22..22 and z 35..140. While one is there, the tower's alpha goes from 128 toward 28,
eased; back when nobody is. Stage 35 only. (Already in re_play_rules 10.1.)

**N9. Room 36's water** [C]. The surface (particle type 20) gets a drop at a man who moves faster than a small limit; the spray type 22 is born at his feet while he moves,
within a height band. Both ask the per-man "in the water" flag of 709.

**N10. Moving textures** [C]. A model file (YOBJ) can carry a list of texture scrolls: count at 0x38, list at the offset in 0x3C, plus 8, two floats
each (u, v). `UpdateScroll` (0x1507d0) adds them at every call and wraps at 1. The stage calls it for the models it draws (`DrawOneModel` 0x2221a0), the
simple gimmick models (fountain water) every update. Entries, taken into -0.5..0.5:

| room | model | what (from the texture names) | (u, v) a call |
|---|---|---|---|
| 30 | stage 41 | `pikapika`, a blinking light [L] | (-0.44, 0) |
| 31 | 1285, 1286 | passing cars, wheels [L] | (0.015, 0) |
| 33 | stage 22 | `smack01`-`04`, boards | (0.01, 0) (0.002, 0) (0.007, 0) (0.004, 0) |
| 33 | stage 43 | `peple01`, `peple02`, people | (-0.001, 0) (-0.002, 0) |
| 33 | 1101; 1108, 1114; 1116 | taxi wheels [L]; rotor [L]; `hsmoke01` | (-0.49, 0); (0.488, 0); (0.04, -0.06) (-0.02, -0.03) |
| 34 | stage 7 | `peple01`, `peple05`, people | (-0.002, 0) |
| 35, 36 | stage 6 | the fountain's water | (0, -0.004) |
| 35 | stage 30 (35), 1213 (35, 36) | `water_a`, two layers | (0.001, -0.001) (-0.001, 0.002) |
| 35, 36 | 1225 water; 1226 bowl | `hun_a`-`hun_c`; `hunsui_c` [L] | (0.001, 0) (0, -0.008) (0, -0.01) (-0.001, 0); (0, -0.004) |

Room 35's stage model 30 is **not a flood sheet** and is drawn in normal play [C for the data and flags; L that nothing hides it, no `e` flag, no code found].
It is the water of the corner basins: flat at 3.6 above the ground, x +-48..204, z -204..-48, with falling water up to 20 round the ornament (stage model 6 at
+-126, -126); added to the picture, faint (vertex alpha 0.16-0.18). Its `l(405)` is a light setting: one frame, one constant value (key 405 of MOT_GAME entry 7,
`g_pKeyStg`), the same kind as `l(404)` and `l(406)` in the arenas. Room 36 has no such model.

Not worked out: which layer each entry belongs to, and whether the full gimmick models (1101, 1108, 1213, 1226, 1285) really get the call; their update was
not followed [L].

**N11. The bike's lamp and shadow** [C]. Parameter row 300 names two models of room 31 after its speed values: 1337 (`bike_shd`) and 1338 (`pairon`).
* **Shadow 1337:** made at the first ride of the match, then drawn at the bike's position and turn, also when nobody rides it.
* **Brake light 1338** (`BreakOn` 0x22a0c0): in every update in which the rider brakes while rolling, or rides backwards, one light is left at the bike's `bone07`,
  0.5 behind it. It lives 7 updates, brightness 0.12 x the updates left (0.84 down to 0.12). At most ten exist, so a moving bike draws a short trail.
* `DrawHeadLight` is an empty function: no headlight.

**N12. Times Square's searchlights move** [C data; not seen]. Stage models 45-47 (flags `a n z m(13300)`-`m(13302)`) are flat 207 x 207 light pools on the ground,
added to the picture. Their keys **are** on the disc: MOT_GAME entry 7, the bank `g_pKeyStg` that `m()` and `l()` read (`__ct__6CStage` 0x221454 makes the
`CObjMotion`). This corrects re_effects 7.2 ("in no motion bank", "still squares") and the port's reason for leaving them out. They loop; frame (x, z) at the keys:

| model | key | loop, frames | frame (x, z) |
|---|---|---|---|
| 45 | 13300 | 240 | 0 (150, 120), 1 (124, 99), 31 (-107, -86), 91 (-150, -120), 121 (-108, -87), 151 (123, 99), 211 (150, 120) |
| 46 | 13301 | 240 | 0 (-150, -120), 1 (-124, -99), 31 (107, 86), 91 (150, 120), 121 (108, 87), 151 (-123, -99), 211 (-150, -120) |
| 47 | 13302 | 220 | 0 (85, 105), 1 (52, 105), 21 (-113, 105), 61 (-150, 105), 81 (-150, 89), 86 (-150, -71), 106 (-150, -85), 111 (-111, -85), 131 (52, -85), 171 (85, -85), 191 (85, -71), 196 (85, 89), 216 (85, 105) |

**30 frames a second** [C] (`SetKey` 0x210590, the light setting 0x20fd20 the same): the counter is halved, and at 50 updates a second every sixth count is
skipped over. So 240 frames = 8 s, 220 = 7.3 s. Straight between the keys [L]. Height and turn stay 0.

**Flashes:** stage model 48 (`a n z l(3305)`, `flight01` / `flight03`, 47 to 85 up, z 173..218; found by hctp-effects). Light 0.01, 0.6 at frame 9, 0.01 again
at 12, back to the start at frame 30: one flash a second. Room 36 has no `l()` or `m()` model.

## Placed or present in the data, but dead in HCTP (nothing to port)

* 30: 200, 204, 205, 211, 214, 216, 219, 223, 900; steam rows 30, 31, 33. 31: 300, 316, 330-332 (a skateboard, with acts 12048-12056 and 12520), sparks 51-53.
* 32: 410 (soap), 475. 34: gas tank, drum, car and the rest of 600-691. 35 / 36: 704, 708, flood 702, the tower's fall, wall 0xE4. No room has the lens flare,
  `CGmStageModelDispOff` or `CGmThrowObjectNear`.
* Rules 0x1E02-0x1E06 of the COM: always false.

## Not decoded (I could not tell what HCTP does)

1. The COM's think tables as a whole: when it uses switches, valves, the cage, poles, lions, the extinguisher; states 706, 707, 1402. Which man answers what in 30's `ST30`.
2. (answered 27 Dec) `CaseWeaponDash`: with a weapon he climbs a 0xFE front only, act 15180 (re_play_rules 17.35).
3. (answered 23 Dec) The `@w` test: skipped only when GamePart is 6, most likely a story scene; in a match all are placed (re_play_rules 8.2).
4. Acts nobody in the code asks for by number: 12013, 12058, 12061-12067, 12504, 12521. The numbers may come from data.
5. The victory scenes of the season (the others: re_play_rules 15.9), and how 2011 is to start one.
6. Move cameras inside the rooms: which acts have which shots (their data is known, not listed here).
7. Which weapon or man 15740 / 15750 needs (+0x160).
8. The helicopter's whole path and when it comes low, as numbers; the value its blast sets.
9. Spray reach and timing of the extinguisher's shots.
10. Who draws the picture back in after a door, and when.
11. The damage a thrown weapon does (the code reads an odd record, re_play_rules 13.5).
12. Story and season rules backstage (Slobber Knocker is read now, ALL-75; run-ins: each room has a run-in point): seen, not followed.
