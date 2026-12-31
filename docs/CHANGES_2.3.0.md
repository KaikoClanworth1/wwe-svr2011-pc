# Everything that changed for 2.3.0: the full record

From v2.2.9 (f57cdce4, 18 Dec 2026) to local `main`.

**Covered up to:** `28b6a0fc` (31 Dec 2026), and `F:\SvR2011 Work\rt230\PC_ROWS.md`, `M41_RESULTS.md` and `PHONE_RESULTS.md` up to 31 Dec, 05:30. Commits between 674e5468 and 6c089cf0 were read by subject only, those after it one by one.
**Checklist as of:** 31 Dec 2026

Kept by the chat "SvR 2011 PC port: Changes". `docs/CHECKLIST_2.3.0.md` is made from the tables here: the words, the state and the note of
each row go into it, the last column doesn't. So the first four columns are written for the user: no commits, no file names.

## States

| State | Means |
|---|---|
| tested | seen working in a test (a game, the launcher, the Mod Maker or a private server), by PC_ROWS.md or a test result |
| partly tested | some of it was seen working; the note says what wasn't |
| not tested yet | written and in main, nobody has seen it work |
| in progress | not finished |

"(potential fix)" stays on crash, freeze and move-porting fixes until they are proven on a player's side, tested or not. A test on a test build
isn't a test of the release: **the version that goes out gets a last short round of its own**. Android: test builds up to 30 Dec ran on two phones, a Galaxy Z Fold and a Galaxy A51. Switch: built, not tested.

Faults made and cured between two test builds aren't listed: no player ever had them.

## Matches

| Kind | What changes | State | Note | Behind it |
|---|---|---|---|---|
| Added | Up to 100 weapons in an Extreme Rules match (it was 9): 10 of each, 28 different ones, on thirteen pages of the wheel under the ring. LB turns the page. | tested | also online between two games on one PC, and at a steady 60 fps | de4b30a3, 2d273590, 565e3e1b; PC_ROWS weapons-100 |
| Added | Up to 15 weapons from under the ring can be out at once (it was 4). | tested | not checked in a backstage room | 1653ea7d, 565e3e1b |
| Added | BACKSTAGE MATCHES option: superstars use their own moves backstage and you win by pin, not by K.O. Off by default, offline only, not in story matches. | partly tested | one on one in the game's own rooms works; 2 on 2 not seen | 188a69ba, d8a01e8c, 1c3c07cd |
| Added | The baseball bat, dumbbell, fire extinguisher and tire sit in the hand in Extreme Rules instead of floating beside it. | partly tested | seen in the hand, online too; a full six-man match is still to do | 3e87e42a |
| Added | Go backstage from a ring match, with BACKSTAGE ACCESS on the match card (off at first): up the ramp, press Y at the stage, fight in an HCTP or SYM room and come back. | partly tested | there and back with Y in Here Comes the Pain's rooms and Shut Your Mouth's; pins, submissions and count-outs count there; a six-man match went along too. Shut Your Mouth has all eleven rooms on PC and on phones offline, Times Square and The World too: tried on PC with two and with four men, and on two phones with two; the Switch has nine for now. With too little memory free, the game takes nine by itself. Online it works one on one: it stayed in step between two PC games in four tests; with a phone it wasn't tried | ef68a8c0, 674e5468, 005377aa; PC_ROWS m22 to m24, FOLD P4, EL1 on m38i, four men 031946 + 033951, OA1Y / OA2 / OA3; d3383508 kElevenRooms (PC), 2765a4a9 (Android), PC_ROWS FOLD EL3, A51 WALK / TRAIN 202991, 10028ede (105 MB), online_access.cpp kProven (4c17a935), OA1Y / OA2 / OA2D / OA3 PASS m43; port/docs/BACKSTAGE_ACCESS.md |
| Changed | The bat and the dumbbell are swung with one hand and hit sooner than before, with the same damage. | tested | the fire extinguisher hits a little later | 3e87e42a; PC_ROWS weapon grips |
| Fixed | The baseball bat and the tire now take health. They knocked people down but did no damage. | tested | | e1337999, 43974f43 |
| Fixed | Pick the Winner can choose every wrestler in a Triple Threat or Fatal 4-Way. | tested | seen in a Triple Threat | 269bbbc7, a3268120; report 31066d |
| Fixed | Lumberjack matches without lumberjacks (potential fix). | tested | | 31f50e7b, 3d5b4409; report 7c294c |
| Fixed | Royal Rumble: two people stuck together for the rest of the match when a man grapples a groggy diva (potential fix). | tested | 7 of 7 were clean; not seen online | d3980f0e; reports 6b6f83, d67769, fd6fe7, 5b54a8 |
| Fixed | A wrestler frozen in a missing move gets going again after about a second, at any time in the match. | tested | only with a missing move made on purpose | d229b97a, ad3f52b6 |
| Fixed | 6-MAN > BACKSTAGE opened the Three Stages of Hell list. | not tested yet | | 71d70af6 |
| Fixed | A crash in 6-man Hell in a Cell and similar matches, when a computer wrestler loses the opponent in the middle of a set-up (potential fix). | not tested yet | | 7e26a2ba; report 6ce2b1 |
| Fixed | A crash when a computer wrestler looks for a way outside the match area (potential fix). | not tested yet | | b80dc569 |
| Fixed | Matches with very many weapons and objects no longer overwrite the game's memory; a weapon there is no room for is left out (potential fix). | partly tested | long matches with 100 weapons ran without a crash; the limit itself wasn't reached | ce9ae739, 0565c8e1, 4eb57c5b |
| Added | More match types offline: 96 more tag team, handicap, triple threat and bigger matches, such as 6-WAY TABLE, 6-WAY TLC, 6-WAY CAGE and 1 ON 5 LADDER. | partly tested | all are offered, but few have been tested: 36 were played through. Some crashed in tests on phones; there are potential fixes. Not online | 35ffd176, 5d696e5d, 62cf3a71; M41_MATCHTYPES, PHONE_RESULTS, PC_ROWS 40 41 42 80 44 9 |
| Added | New kinds of match: I Quit, Gauntlet Turmoil, Defeat the Clock, and picking the three falls of Three Stages of Hell yourself. | partly tested | each was played in a test game, partly with a test aid; not online | match-tools-native, merged 74e8d0fd; PC_ROWS MATCH TOOLS, m24 |
| Added | King of the Ring: a page with the bracket, and its matches played one after the other. | partly tested | a semi-final and a final were played, the final won by a test aid; not online | 74e8d0fd; PC_ROWS m24 |
| Added | A random superstar with BACK at character select. | not tested yet |  | 74e8d0fd |
| Added | Three options for matches: a match clock, a few seconds of their theme when somebody comes into a running match, and a crowd that cheers louder as the match goes on. All off by default. | not tested yet | the theme and the crowd work offline only | 74e8d0fd |

## Backstage rooms from Here Comes the Pain

| Kind | What changes | State | Note | Behind it |
|---|---|---|---|---|
| Added | Seven backstage areas from Here Comes the Pain: Back Entrance, Parking Lot, Training Room, Times Square, Outside the Arena, and Fountain Square dry and with water. | partly tested | whole matches played; the two Fountain Squares not seen on the newest builds. The final room files are still to be made | f46dd04a and the hctp-full-fix merges |
| Added | Walk from room to room in the middle of a match, through doors with their own camera scenes. Things stay broken and weapons stay where they lie. | tested | eight doors in one go | f46dd04a, cf87b4b9; PC_ROWS m9 door walk |
| Added | HCTP's weapons with their own animations: chair, pipe, trash can, barrel, lid, locker door, TV, box, hammer, bat, hubcap, fire extinguisher, tire. | partly tested | chair, pipe, barrel, can and locker door used, thrown and picked up again; throws of the TV, box, bat, lid and hubcap not seen on the newest builds | 7d2d6f63, 1c5cec55, 0d9fd3f8 |
| Added | Vehicles and machines: motorbike, forklift, shopping cart, treadmills, sandbag, steam valves, taxis that run people over. | partly tested | motorbike and forklift seen; driving, braking, getting off, being knocked off and climbing on a taxi worked; the solid sandbag, the toilet door and crushed cars have no result yet | f46dd04a, 581b744a, 4f56c65a, d73a51dd |
| Added | Climbing, jumping down, falling off edges, and being thrown into lockers, shelves, windows and crates. | partly tested | no complete run of every object on one build | f46dd04a; port/tools/hctp/re/hctp_audit.md |
| Added | Everybody fights with their own moves, signatures and finishers in these rooms, and matches end by a counted pin. | partly tested | pins and own holds seen; a hold runs its time, can be given up and is let go for a cover, by a test aid; a win by the player only with a test aid, or a quiet opponent | a81d757d, be16bb80; PC_ROWS m2 to m10 |
| Added | HCTP's rules in its rooms: damage, special meter, no stamina, and its own timing for reversals. | partly tested | the player's reversals and the damage of strikes seen; no stamina, the cost of a reversed special and each superstar's own ratings not played | c1d1672a, 1f85fdb4, f17cd77e, 4d18e3ec |
| Added | The computer reverses by HCTP's rules in these rooms. | partly tested | it reversed several times in one room; not checked in the others | a0fc5a0f, 2adb3aa8; PC_ROWS m13, 26 Dec |
| Added | HCTP's own stances backstage, also when worn down. | partly tested | they are used by the log; the picture wasn't clear | 67a5f80b |
| Added | HCTP's water, steam, smoke, glass and explosions, and soft shadows under people and weapons. | partly tested | water and shadows seen; no complete check of every effect | f46dd04a, 6f183c7e, 67a5f80b |
| Added | HCTP's music, background sound and object sounds in its rooms. | not tested yet | all tests run without sound, somebody has to listen | f46dd04a; docs 30_audio |
| Added | These rooms with three, four and six people. 6-MAN is three against three, and nobody puts a submission hold on their own partner. | partly tested | three and six people played there; three against three as teams has no result yet | 9d896d69; f21c5fdb, 9e769470; PC_ROWS m23 group 1 |
| Added | One on one, two on two, three on three and 2-2-2 end in a draw after ten minutes in these rooms, as in the original. | partly tested | seen in one on one: a draw after the full ten minutes, then the results and a REMATCH; the team matches and online not seen | 6ce3e543, dc46331a; PC_ROWS FULL 10:00 m40c |
| Added | TIME LIMIT on the match card for these rooms: 10, 15, 20 or 30 minutes, or none. | partly tested | offline only; ten minutes was played to the end, the other choices weren't | 1f3a7b39, dc46331a; PC_ROWS m39b, m40c |
| Added | SLOBBER KNOCKER: ANYWHERE from Here Comes the Pain: you against 24 opponents, one after the other, through six backstage rooms, with the ten best times. | partly tested | the whole course ran on PC and on a phone, but a test aid beat the opponents: never played for real yet; the 60-minute limit isn't tried | 46e84738, c8fbdd46, f73f4bb5; PC_ROWS probe 3, FOLD P3 |

## Backstage rooms from Shut Your Mouth

| Kind | What changes | State | Note | Behind it |
|---|---|---|---|---|
| Added | Fourteen backstage areas from Shut Your Mouth: Locker Room, Corridor, VIP Room, Outside Corridor, Plaza (two), Times Square, Stock Room, Boiler Room, Parking, The World, Station, Winter Plaza and Winter Times Square. | partly tested | all fourteen entered, whole matches in some; the final room files are still to be made | 529d82a9 and the SYM merges; PC_ROWS m4 to m11 |
| Added | Three groups of rooms joined by doors and gates, in one match. | tested | mostly with the opponent held still | 529d82a9; PC_ROWS m4 tours, m6 |
| Added | The subway train: board it, ride to the next station and back. | partly tested | seen, with an opponent and with six people aboard too, and the match can be won after a ride. The ride's own camera shots offline are written, not played (potential) | 61d54a50, dde08e59, cdbeef1a; 9e580e25 |
| Added | A motorbike and two cars to drive in the Plaza, with spins that knock people down. | partly tested | driving, getting off and knocking the driver off worked; a throw at a seated driver costs them no health | 88e31636, f7b91a1c, bd9111f1 |
| Added | Furniture in the VIP Room is solid and slides when it is pushed. | partly tested | works; squeezed between two pieces not seen | 3587ecdf, c2ebe9ce, b15f6c4c |
| Added | Snowballs, footprints in the snow, passing traffic, parked cars that dent, lockers and boiler doors. | partly tested | some seen, many not yet looked at one by one. The glass pane and the stack of things break as a punch lands, and a swung table leaves them whole: seen | 529d82a9; sym_modding/90_testing.md |
| Added | Shut Your Mouth's own rules in its rooms: camera, damage, and when the computer uses its specials. | partly tested | whole matches played with them; the computer's specials still being checked | b7f7ca3f, 60ec48e5, 88e31636 |
| Added | Teams of two in Shut Your Mouth's rooms (2-2-2), with that game's own partners. | not tested yet | | eca557ff |
| Added | The computer breaks up pins in Shut Your Mouth's rooms when more than two people fight. | not tested yet | | e7ce5163 |
| Added | TIME LIMIT for matches in Shut Your Mouth's rooms: 10, 15, 20 or 30 minutes, or none. The words TIME OUT and DRAW show at the end. | partly tested | a match ended in a draw by time, with the limit shortened by a test aid; offline only; with three or four people each for themselves there is no limit, as in the original | cafbaa3d, bbae01ba; match_types.cpp SymTimeOffered |
| Added | Shut Your Mouth's music and sounds in its rooms. | not tested yet | all tests run without sound | 529d82a9, 05ecfc2e |
| Added | I QUIT in Shut Your Mouth's rooms, one on one. | tested | said yes, said no six times and then yes, asked by the computer, and a REMATCH, with a quiet opponent; offline only | c4eda82c; M41_RESULTS iquit_n1yes, n2nono, n3com m46 |
| Added | SLOBBER KNOCKER: ANYWHERE in Shut Your Mouth's rooms. | partly tested | the whole course ran to its end twice on PC, but a test aid beat the opponents: never won by fighting; not run on a phone; offline only | 9d4bdfb9 |

## Both sets of rooms

| Kind | What changes | State | Note | Behind it |
|---|---|---|---|---|
| Added | The rooms from both games come with the game: they are installed and switched on by themselves. | not tested yet | no result of a fresh install with them yet | bundled mod backstage_classics; the user, 31 Dec, by Main |
| Added | One mod can hold many rooms: up to 48 in the backstage menus, installed, switched on and removed as one. | not tested yet | no complete package has been installed and played | 7b9bdf8f, 1859cbda, 2b038a0e |
| Added | The rooms can be played online when everybody has them switched on: one on one, and with three, four and six people. PC with PC, PC with a phone, and phone with phone. | partly tested | one on one, three, four and six people stayed in step between PC games, with doors too, and a PC with a Galaxy Z Fold to a real pin. At most three real players were tried, the rest were computer opponents; three or more people together with a phone weren't. Two phones, a Galaxy Z Fold and a Galaxy A51, stayed in step for one whole match. The Switch can't play in these rooms online. The rooms are never sent to the other player. A match goes straight to the results | rooms-online-2, eced03cd, be605579, dfd54aa2, f8beb63e, cf9c92b8, c5c1bde9, e0c957ec; PC_ROWS, M41_RESULTS FOLD2 / FOLD3P / FOLD30, P3M, P3H, S3, H6, D6 |
| Added | A picture of the winner after a match in the backstage rooms, with their theme and the crowd's cheer. | tested | seen in rooms of both games; offline only | 716e1b86, 30bef477, 7ddeb35f, cffe616f (on, the user's yes 30 Dec); PC_ROWS m38d, m38h, m39 FIT |

## Weapons you make

| Kind | What changes | State | Note | Behind it |
|---|---|---|---|---|
| Added | Weapon mods as files you can install and share; up to 42 can be on at once. | tested | 43 were on: the last one is left out, nothing breaks | 46c3d9c3, 481f3b9a |
| Added | Weapon mods have sounds when they hit, drop and break: those of the weapon they act like, or of another one. | not tested yet | all tests run without sound | 4e07546c |
| Added | A weapon mod's own picture on the weapon wheel. | tested | on the first and the second page, in two picture shapes; not seen while its place is lit up | 53c79128, 4b7f5ac0, 35a5bf04 (on); PC_ROWS 124, 125 m40c, 124 m40d |
| Added | Throw your own weapon with B in normal matches, when it acts like a chair, kendo stick, sledgehammer, guitar, mop, crutch, trash can or title belt. | not tested yet | | 6331748c, 51beecdd |
| Fixed | A weapon mod could vanish for good at the B button. | tested | | daee5a82, 12321e32; PC_ROWS m9 |
| Fixed | A weapon mod behaved differently depending on the number it happened to get, so it could differ between two players (potential fix). | not tested yet | | 99fd471a |
| Fixed | A weapon mod let go in the middle of a swing falls like any other weapon. | not tested yet | struck out of the hand and breaking were seen, this case not | 85de7f0f |
| Fixed | With too many weapon mods on, the game overwrote its own memory. | tested | | bdadbb5b |
| Added | A weapon mod's own sounds for a hit, a landing and a break, from your own files. | partly tested | the first hit sound and the landing sound started in a test game; nobody has listened to them. The break and online play weren't tested | 2e63dda9, dd9b9396 (on); M41_RESULTS hctp_sounds |
| Added | WWE 2K24's microphone as a weapon with its own animations, held and swung. | partly tested | seen in a test game; how the computer uses it wasn't checked | k24-weapon-ring; PC_ROWS f1 m38i |

## Superstar mods, titles and entrances

| Kind | What changes | State | Note | Behind it |
|---|---|---|---|---|
| Added | New championships, tag titles too: name, brand, first champion, picture, and a belt of your own or one from SvR 2008, 2009 or 2010. Not online; three own belts at once. | tested | the win celebration and picking the belt up in a match are not checked | f30cabbd, f3caf9a5; PC_ROWS title row |
| Added | In a title ladder match, a title mod's own belt hangs over the ring. A new title without a belt of its own shows the one it was made from. | partly tested | a new title's own belt hung there and somebody took it; a new title without a belt of its own not seen | 36661d66, 8a370c24, a9e70942, 857c9a56; PC_ROWS l32, l32near m39 / m40c |
| Added | Superstar Threads for a mod's second, third and fourth attire. | tested | | 6d8f654e, 9295ce73 |
| Added | Tag team and trio entrances from the PS2 games can be ported. | not tested yet | | 6d8f654e, c6fa76bc; report 76f6f0 |
| Added | Entrances, scenes and moves ported from WWE '12 to WWE 2K17 keep the facial expressions of their own game. Those converted before 2.3.0 have to be converted once more. | partly tested | seen right in a game: at least one entrance from each of the six games, and one move from WWE '13 | 63966cc4, merged 94568d16; PC_ROWS 101, 105, 106, 108, 109, 458, 50285 |
| Fixed | Ported PS2 entrances: people stood in the wrong place. The entrances have to be ported again. | not tested yet | | 39121777, 17fef5c3 |
| Fixed | Scenes and entrances ported from WWE '12 to WWE 2K17: smaller people no longer float above the floor. They have to be converted once more. | partly tested | seen right in two scenes with women; an entrance of a smaller person not seen | fa3c5387, 517ac9f2; PC_ROWS 30 Dec, 5605 / 5606 |
| Fixed | Ported entrances: caps and sunglasses follow the head (potential fix). The entrances have to be ported again. | not tested yet | | 47d65aad, 9ebcba28 |
| Fixed | Superstars ported from WWE 2K15, 2K16 and 2K17: 73 more get their titantron, such as teams and second looks, and five get a theme song they didn't have. The Mod Maker says when a song is a team's or the game's default one. They have to be ported again. | partly tested | three of the films were looked at and two superstars ported whole; not played in a match | b2f11565, 756753b3, 0336bb15, ebef2e16 |
| Fixed | Shawn Michaels ported from WWE 2K17 gets his own theme instead of D-Generation X's. He has to be ported again. | partly tested | the song is the right one, by ear; not heard in a match yet | 745bc592; the user, 30 Dec |
| Fixed | Entrances ported from WWE 2K15 no longer bring that game's ring floor along, which stood as a grey slab through the ring. For a mod made with 2.2.5 to 2.2.9, the Mod Maker's mod check has a button, "Take the ring floor out". | partly tested | an entrance that had the slab was seen right without it. The button works in the Mod Maker; a mod cleaned with it wasn't played | cd74331c, 57d30e79; PC_ROWS 282 |
| Fixed | Solid parts of props in ported entrances, such as John Cena's cap from WWE 2K14, are no longer see-through. The entrances have to be converted once more. | partly tested | the cap was seen solid; no other prop looked at in a game | 43662f24, 97c0b167 (in 076abfc4); 373d5f9d replaces the way it is done, 17:00; PC_ROWS 054047 |
| Fixed | Ported entrances from SvR 2010 to WWE 2K17 bring their fireworks at the right moments (potential fix). The entrances have to be converted once more. | not tested yet | | 4e51b6ea, 4424c36f; by PC_ROWS 30 Dec |
| Fixed | Superstar mods past the game's own 322 places say MODDED and get their own name call and title from the announcer. Their move-sets can be copied and edited (potential fix). | not tested yet | | 14a77d1a; report 4f149c |
| Fixed | A crash in group entrances when someone's information is missing (potential fix). | tested | only with a fault made on purpose | 937cd2ce, e41b6823; reports 094236, d28ee2 |
| Fixed | CREATE A MOVE-SET: garbled names and a crash with big move packs (potential fix). | partly tested | the crash guard was seen; the garbled names were never reproduced | 7a48550b, a0c48122; reports 8807fe, b9b3f7 |
| Fixed | CREATE AN ENTRANCE: a crash on Android when the editor opens (potential fix). | not tested yet | | b9484c4a; report 362944 |
| Fixed | Two mods with the same internal name are both kept, when they are by different authors. | partly tested | the launcher keeps both; two real superstars side by side in the game not seen | bb6b8c38; report 7eb1d8 |
| Fixed | Two move packs that use the same move numbers no longer overwrite each other. | partly tested | right by the game's log; not looked at in the picture yet. Two clashing submissions stay as before, with a message | b354d4a2, merged 44c8eb3d; PC_ROWS CLASH m38i; report eef8df |
| Added | Announcer calls for your superstar: from your own sound file, or taken from WWE '12, WWE '13, WWE 2K16 or WWE 2K17. You pick the clip by ear. | partly tested | the clips were read out, and your own recording was started by the game; nobody has heard one in a match yet | 211c91b8, 0310ab89, ffc022fb |
| Added | Entrance props move by their own motion in ported entrances, such as Jake Roberts' bag from WWE '13. | not tested yet |  | 23df29ff, 07850356 |
| Added | Moving faces for imported avatars, from the avatar's own face shapes. | not tested yet |  | c97fc969 |
| Fixed | A theme song whose loudness couldn't be measured came out far too loud when it was converted. | partly tested | tried with sound files, not heard in a game | 408c06da |

## Mod Maker

| Kind | What changes | State | Note | Behind it |
|---|---|---|---|---|
| Added | Weapons page: take one of the game's weapons and give it new pictures, or use your own 3D model. | tested | | 38894a5b, 43974f43, 908e9949 |
| Added | The Weapons page says whether your weapon can be thrown with B, or what its model lacks. | not tested yet | | eaf64a11 |
| Added | Championship page: make a new title, not only change the game's. | tested | | 21bd0374, bc57962d |
| Added | It checks room mods and shows them as one mod on the Installed page. | not tested yet | | d3128a58, 1859cbda |
| Fixed | 3D objects with several materials lost some of them, or closed the Mod Maker. An object that looks wrong has to be removed and added again. | tested | | d0d81948, d8712b1a |
| Fixed | Most superstars converted from another game got Big Show's size, moves and commentary when they were installed or saved from the Superstar page. They have to be converted again; the mod check points out most of them. | partly tested | seen right in the Mod Maker, not played. Superstars installed straight from the converter's own file were never affected, nor those built on one of the nine fighting styles' own superstars, such as John Cena | 02a1f373, 300189bd; by Main: in every release since 1.0.4; PC_ROWS 30 Dec |
| Fixed | The move preview puts the opponent in the right place for most grapples. | tested | seen in the preview | 2d1ebca0, 65b3e74b |
| Fixed | Moves ported from WWE 2K14 with folded-up bodies, or that played several times over (potential fix). The moves have to be ported again. | not tested yet | right in the preview, not seen in a match | 3239af96; reports 1b3c51, 00acef |
| Fixed | Taunts ported from other games showed as not available (potential fix). They have to be ported again. | not tested yet | | 9ad4fcc9; PC_ROWS row DDP open |
| Fixed | Movies in the newer Bink 2 format are made into .mp4; the released versions refused them. | not tested yet | | fc954984 |
| Fixed | Arenas brought into the 3D editor no longer lose half the size of their biggest picture. | tested | seen on two arenas in the Mod Maker | cb785953; PC_ROWS 29 Dec |
| Added | Adding an object in the 3D editor can be undone. | tested | | 507d3a47; PC_ROWS undo test |
| Optimized | Theme songs load faster the first time. | partly tested | a quick song is as long and as loud as before; nobody has listened to it | cb785953, fc06b3b9 |
| Fixed | FBX import no longer says that a superstar model with more than about 10,500 vertices can't be built. The game has room for about 85,000, a phone with little memory for about 55,000. | not tested yet | a model of 21,721 was built; the new messages weren't looked at with a big model | 89cd97d2, 02ff57f5; the user, 30 Dec |
| Added | Blender: send superstars, weapons, belts and arenas to Blender and get them back with one button. | partly tested | the trips there and back worked in tests and with an arena; not all results were seen in a game. Needs Blender 5.2 or newer | blender-companion, 6ce34fe1, b97aa112, 7c8faceb |
| Added | Arenas in Blender: the ring stands there as the game builds it, with the mirrored half and a guide strip for the way to the ring. What you delete is gone in the arena too; it asks first when more than half is missing. "Make it fit" makes a heavy arena lighter. | partly tested | seen in Blender and the Mod Maker; an arena changed this way wasn't played as a check of its own | 1c24000f, acd153f1, 6cf57fc0, fbd88437, 30d7ae31; the user, 30 Dec |
| Changed | Bigger arenas: the Mod Maker no longer refuses or shrinks an arena over 350,000 points. It warns instead, and a PC can load up to 1,150,000. If a device has no room for an arena, the game plays its own arena and says so. | partly tested | several big arenas were played on PC, among them a whole city, some at 30 to 40 pictures a second. That a big arena's far parts can be seen, and the notice on a phone, weren't checked | f9100c7f, d7f9246a, 99c76142, 772518cc, 45f51e64; docs/ARENA_LIMITS.md; M41_RESULTS limits_* |
| Added | Simple arena: an empty hall shows in 3D at once, and you say where the superstars walk in. A Flat box keeps them on the floor all the way. | not tested yet | seen in the Mod Maker only | 8576cde3 |
| Added | A stage height of its own for an arena mod, so superstars walk on its stage and not through or above it. | tested | entrances, Royal Rumble entrants and the way out after losing, on two arenas; not online | 025d0665 (on), e7e04af7; PC_ROWS 134 to 139, 148 to 154 |
| Added | Announce tables in arena mods: move, turn or leave out each table, or use your own model. | partly tested | moved, left out and own tables were seen. At a table turned by about 30 degrees one throw onto it failed, so the Mod Maker advises against that | 756d7082, c7ff1f71, 497aa136; M41_RESULTS hctp_announce, core_desk* |
| Added | Room Maker: build your own backstage rooms, with a library of objects from other arenas and a preview with two superstars in the room. | partly tested | seen in the Mod Maker; no room made with it has been played | room-maker, 23df29ff |
| Added | Backstage rooms from WWE '12, WWE '13 and WWE 2K14 (beta). | partly tested | one from WWE '12 and one from WWE '13 were walked through, every door; no fight, computer opponent or online, and nothing from WWE 2K14 | 931eba4e; rows 140, 143 |
| Added | For mod makers: rooms from your own Here Comes the Pain and Shut Your Mouth discs. | partly tested | they came out the same as ours; players need no disc | 62bccd53 |
| Added | Your weapon in the superstar's hand, with a preview of the swing, and arrows to move and turn it with the mouse. | partly tested | seen in the Mod Maker only | 23df29ff |
| Added | Your own shape for a title belt, made in a 3D program. | partly tested | seen in two entrances and hanging over the ring; a changed belt gets a back side too, seen once | 328058f9, 818d00e9, 23bd467e; PC_ROWS BELTS, w0back |
| Added | Your own clothes for Created Superstars, and hard parts that don't bend, made in a 3D program. | not tested yet | written and tried on files; not worn in a game | 685ef4d4, 39710d9b, df7e558b |
| Added | A part of an FBX superstar can be "Only in the entrance", such as a jacket that comes off for the match. | tested | a jacket was worn to the ring and off in the match | 98c13c2a; M41_RESULTS hctp_kaiko |
| Added | WWE 2K24: superstars, objects, songs, movies and arenas with their crowd. | partly tested | a superstar was seen in an entrance and a match, without blinking, moving hair or a moving face; their moves and entrances don't come along; the RAW arena was seen in an entrance and part of a match; songs and movies weren't played in the game. For movies you install a video tool yourself | k24 branches; kArenasRow, kStarsRow a1f6358b |
| Added | WWE 2K20, 2K22, 2K23 and 2K25: objects and movies only (experimental). | not tested yet | never tried with a real copy of these games | room-maker |
| Added | A settings window, with ways to load things faster. | partly tested | seen in the Mod Maker | 93180f9d |
| Added | The Mod Maker on Android, as an app of its own. | partly tested | it ran on a Galaxy A51: every page opened, mods were installed, a title and an entrance movie were made. A movie made on the phone was seen in the game | M41_RESULTS A51; PC_ROWS ANDROID MOD MAKER |
| Fixed | The entrance preview no longer shakes when the camera is far away or close. | partly tested | measured; not looked at by a person | f0823055 |
| Added | Experimental: an arena's own lights in the Arena Editor. | not tested yet | never tried in a match | 28b6a0fc |
| Added | Experimental: placing the way backstage in your own arena. | not tested yet | never tried in a match | 28b6a0fc |
| Added | Experimental: your weapon's own damage, weight and hit area, and how it is turned and placed when it lies, is held, swung or thrown. | not tested yet | never tried in a match | 28b6a0fc |

## Online

| Kind | What changes | State | Note | Behind it |
|---|---|---|---|---|
| Added | ONLINE says why it is off: not signed in, a sign-in that has ended, or which game file is different. | not tested yet | | 5382faa2, 582d00bd |
| Fixed | Too many Paint Tool pictures no longer lock you out of online. | tested | | 77117aea; report c5e5d1 |
| Fixed | Editing a Paint Tool attire replaces its old picture on the server instead of adding one. | tested | | 4dc03bf5, d01f501a |
| Fixed | A rare way for two games to drift apart after waiting for the connection. | not tested yet | | 0a5f4346 |
| Fixed | The lobby no longer waits up to 30 seconds for a player who has left. | not tested yet | | a1426d14 |
| Fixed | Online against somebody with a slower game: the faster game could stay in its menu mode for the whole match, without the match buttons on touch screens, without the full picture on wide screens, and without FRAME RATE 30 (potential fix). | not tested yet | | 4115e20a; by Main, 29 Dec |
| Fixed | A rematch online with the same people and arena now checks that both games are set up alike, as the first match does (potential fix). | not tested yet | | 1abd0490; by Main, 29 Dec |
| Fixed | The menus get their own settings back after an online match: touch buttons, frame rate and picture shape (potential fix). | not tested yet | | 180e89df |
| Fixed | Online with three or more players: when one of them drops out, the match no longer stands still for good. If it still does, it ends for everybody after about 20 seconds, in a Royal Rumble too (potential fix). | partly tested | played on PC with three games, one of them dropping out, backstage: the match went on in step to the end. The way out after 20 seconds and a Royal Rumble weren't tried; the original game had this fault as well, at the ring and backstage | dc8d8509, ef1cdf07, cc0ca288; P3H PASS m43; P3RH, P3N, RRH, RRN open |
| Fixed | Online: two players who have the same superstar mod are no longer told that their match setups differ when the mod has another number on each PC (potential fix). | tested | three people, the mod under another number on each PC | 8cfe64bc (merged 3c0ce54a); reports de127d, 5fd005; IDS PASS m40e |
| Fixed | Online: a match type you picked offline and left again no longer changes your side of a friend's match (potential fix). | tested | | b2a1785d; reports de127d, 5fd005; STG PASS m40d |
| Fixed | Online with three or more players: when somebody quits, the others are no longer told that their games are out of step, though they weren't (potential fix). | not tested yet | | 9042dbe9; by Main, 30 Dec: 2.2.9 has the same check, no report known; row P3Q open |
| Changed | FRAME RATE 30 online now only draws half the pictures, and the match itself runs on at full speed, so a slow phone holds the others up less. | partly tested | a PC game showing 30 pictures stayed in step at full speed; not tried on a slow phone | 28ad8b74; PC_ROWS HOME, CPU30 |
| Changed | PC, Android and Switch now round their sums alike, so matches between them stay in step. | partly tested | two different phones stayed in step; so did a PC and a Galaxy Z Fold. The Switch wasn't tried | 4120e019, 1d4d371b; PC_ROWS PHONES ONLINE |
| Fixed | An invite you accept right after an online match works (potential fix). | not tested yet |  | 1f0955e3 |

## Universe and story

| Kind | What changes | State | Note | Behind it |
|---|---|---|---|---|
| Added | EXHIBITION SCENES (OPTIONS, GRAPHICS, GAME tab): how often a one on one exhibition match gets a story scene before or after it, from 0 to 100. It is at 0 at first. | partly tested | all eleven scenes before a match were seen to their end, with the setting as players get it. Scenes after a match, following a pin or a knockout, were seen in test games, but not yet picked by the setting itself. Only for two men, no women and no created superstars | 12a9dd1a, 9d4e5526, 8e54bd4e, 46df5ac8, 7ab8f312 (after); PC_ROWS s1, w1, w2b |
| Added | Your own music in the Story Designer. A story with your own songs can't be uploaded. | partly tested | picking, saving and playing songs works on PC; how loud it is hasn't been checked by ear; songs from superstar mods, Android and Switch not tested | 4e4dbc1c, 16822b03 (Switch: compiled only); test on m23, 28 Dec: storymusic/result_m23, memory svr2011-sd-music |
| Fixed | Superstar mods keep their place in Universe when they are off, moved or deleted. A stand-in wrestles meanwhile. | partly tested | works with another mod left; deleting the very last one is not checked since its fix | 3560eabd, bc810613, 8c641016 |
| Fixed | WWE Universe: a load that fails or is cancelled no longer clears what Universe keeps about your superstar mods, such as their rivalries (potential fix). | not tested yet | | 0c321b4c; by Main, 30 Dec: 2.2.9 has the fault too |
| Added | UNIVERSE SCENES (OPTIONS, GAME tab): how often a WWE Universe match gets one of Universe's own scenes, from 0 to 100, or as the game does it. | tested | 0, 50 and 100 did what they say, read from the game's log | 818cdfc0, f83f2627 (on); M41_RESULTS universe_urows |
| Added | Road to WrestleMania, VS. UNDERTAKER with a superstar mod instead of a Created Superstar: MODS below CREATED SUPERSTAR. | partly tested | on PC the story started with the mod and went on with the same superstar after CONTINUE; if the mod is gone, the superstar it was made from takes over. On a phone only the start was seen | 1651887a, f994852a (on); PC PASS 31 Dec; PC_ROWS T1c, T2 |
| Added | Story Designer: arena mods for scenes too, not only for matches. | not tested yet |  | fa2fe3b9 |
| Added | Your own sound effects in the Story Designer, from the Sounds folder, over the music. | partly tested | picking, saving and playing them worked; a story with your own sounds can't be uploaded | 24abbe0b, 2c468a8b; M41_RESULTS TEST_SFX |

## Launcher and RecompLauncher

| Kind | What changes | State | Note | Behind it |
|---|---|---|---|---|
| Added | RecompLauncher can set the game up and keep it up to date. | not tested yet | needs the final download | 0b9a03d1 |
| Added | Recomp Achievements: your achievements and what you are doing show on your RecompLauncher profile. | partly tested | tried with a stand-in for RecompLauncher, not with the real one | 33c502ff |
| Changed | Mods page: small mods show their size, long type names fit, and mods that need a newer game are marked. | not tested yet | | b3824327, eae0b1da |
| Fixed | Leftovers of an interrupted install are no longer read as mods. | tested | | a7cfb34b |

## Discovery, supporters and reports

| Kind | What changes | State | Note | Behind it |
|---|---|---|---|---|
| Added | Share weapons and new championships on Discovery. Older versions of the game don't see them. | tested | on a private server; Android not run | 77f7184f, 61168b05, 9c8d9feb |
| Added | A Backstage type on Discovery, for room mods. | tested | on a private server; Android not run | a13dd745, 8eb872af |
| Added | VIP for supporters: mods up to 1 GB each and 10 GB in all. One Ko-fi donation with your online name in the message is enough. Everybody else keeps 250 MB a mod, and everybody can download the big ones. | tested | uploading and downloading on a private server; Android not run | 8eb872af, 8c00f24f, 39ad834e |
| Added | A broken Discovery download goes on where it stopped. | tested | on PC; Android not run | 5fa4b4cd |
| Changed | Reports with big mods wait longer for the server, and one whose upload breaks on Android is tried once more. | partly tested | against a stand-in server; not run on a phone | f9a9cf99 |
| Changed | Suggestions can be closed, and Report a problem can show a notice. Both are off until you turn them on. | partly tested | server side only; the pages in the game and launcher not seen | f4965fb4, f619426e |

## Android

| Kind | What changes | State | Note | Behind it |
|---|---|---|---|---|
| Changed | Sound is in stereo by default, for phones with missing or quiet sound (potential fix). A setting brings 5.1 back. | not tested yet | | 996453a5; report 75eca9 |
| Fixed | A report that can't be sent says why: no address found, no secure connection, or the upload broke. | not tested yet | tried on PC with made-up faults, not on a phone | 0cb1a173 |
| Added | Screen resolution (Display settings): a full, 720 or 540-line picture, for slower phones. | tested | on two phones. At 720 lines the touch buttons and the frame counter keep their size | 548651e8, 551dc084 (PASS Fold m41); PC_ROWS P19 |
| Added | The touch buttons show the words of the port's own prompts: door, referee and way backstage. | not tested yet | | 569e93a1 |
| Optimized | Mali mode is much faster: one on one went from 37 to 57-60 pictures a second on a Galaxy A51, with FRAME RATE at 60. Switching the mode off brings your settings back. | partly tested | measured on that one phone: 57 to 59 over a first match, about 45 in the second once it is hot, and a steady 30 at FRAME RATE 30; the launcher says so too. The scene after a match ran at 40 to 47; the mode now leaves the glow of bright parts out of the game's scenes, not measured yet. Six people about 30; other phones not measured. The mode still starts at FRAME RATE 30 | fbcba8ed, 61795c72, 7d2f6a8c, c4e7a367; PC_ROWS MALI, A51 SIX-MAN |
| Fixed | "The GPU stopped answering" on phones: the game measures the wait for the graphics chip and no longer gives up too early (potential fix). | partly tested | seen working on one phone with the fault brought on by a test tool | 86427272 |

## Switch

| Kind | What changes | State | Note | Behind it |
|---|---|---|---|---|
| Changed | The Switch version is built from the same 2.3.0 and gets what the game itself gets; problem reports from it now show the memory in use. | not tested yet | built, not tested: 2.3.0 has never run on a console. Shut Your Mouth has nine rooms there instead of eleven, and the backstage rooms can't be played online | aed3d94c, 5cf966c9 |

## Saves and match recordings

| Kind | What changes | State | Note | Behind it |
|---|---|---|---|---|
| Added | If the game closes while it is saving, your last good save is kept or brought back, and the game tells you. | not tested yet | | acf5010a, 87a412c3 |
| Added | If a save needs DLC that isn't installed, the game keeps a copy of it and names the missing DLC, so a new game can't overwrite it. | tested | how the message looks on screen is not checked | 0c116168, db00270e; PC_ROWS N1 to M1 |
| Added | Backstage matches are recorded for problem reports too. | tested | Royal Rumbles not checked | c30d017c, bfc259f7 |

## Graphics, menus and speed

| Kind | What changes | State | Note | Behind it |
|---|---|---|---|---|
| Added | "By Kaiko Clanworth" at the bottom right of the main menu. | not tested yet | it only shows in a visible game, so somebody has to look | 26cf0444 |
| Optimized | Short freezes on slow hard disks: problem logs and recordings are written beside the game instead of holding it up. | partly tested | long freezes were gone with the logs; the recordings' part wasn't compared | f8d0c2ce, 8dee95f6 |
| Optimized | The setting that picks the processor cores for the game (process_affinity) now really holds. | tested | | 0793d9e5 |
| Optimized | Phones and Switch no longer keep a processor core busy during very short waits, so they should run cooler (potential fix). | not tested yet | not built yet either; PC never had this | 3ce28b8f, adc7494f, ff2868c3; report 0a0703 |
| Optimized | Twice the memory for effects such as water and smoke in a match. | not tested yet | no check of its own | 418562bf |
| Fixed | A crash when very much is drawn at once, for example with the camera far away and many weapons (potential fix). | partly tested | the crowded matches ran clean; no far-away camera check | 3e6f9b87, 565e3e1b |
| Fixed | Free camera: zooming in no longer changes the shine on a wrestler. | not tested yet | | 64d59265 |
| Fixed | Windowed mode with Windows scaling: the window could open bigger than the screen (potential fix). | not tested yet | | d251d1a8 |

## Server and dashboard (only the user sees these)

| Kind | What changes | State | Note | Behind it |
|---|---|---|---|---|
| Added | Give and take VIP on the dashboard, with a log and Ko-fi's last call. | partly tested | rehearsed with the server package; not on the live server | 8c00f24f, 39ad834e |
| Added | Kaiko's Ports shows each port's GitHub issues and RecompLauncher reports. | not tested yet | not on the live server | 6214070d |
| Changed | The limit for Paint Tool records can be set on the dashboard. | tested | on a private server | 98b75ffa |

## Still to do before the release

| What | Behind it |
|---|---|
| Test the most important things on the release candidate, on PC and phones | NIGHT_PLAN.md, from 01:30 |
| Memory on phones: after several big matches in one go, a match with weapons ran out of memory and the game closed. Open | PHONE_RESULTS 22:27, NIGHT_PLAN.md |
| Listen to the sounds: every test runs without sound | PC_ROWS |
| Put the new server version live (weapons, titles, backstage and VIP on Discovery need it) | server package 2.3.0 |
| Your word to release | NIGHT_PLAN.md |

## Not in 2.3.0 (don't promise these)

| What | Why | Behind it |
|---|---|---|
| Backstage from the first SmackDown! vs. Raw | a private try-out, hidden | 5c6bb40f |
| Rooms from the players' own discs | dropped: only mod makers need the discs | the user, 25 Dec |
| Knock-outs in SLOBBER KNOCKER: ANYWHERE of Here Comes the Pain | never seen to work in a test, switched off | SVR2011_TEST_HCTP_KO |
| A title's own belt when it is picked up in a match | never seen in a game, switched off: it is still the game's belt | kPickupForAll |
| Announcer calls from SvR 2008, 2009 and 2010 | those games don't say which call is whose | PC_ROWS 30 Dec |
| The subway ride's own camera shots online | online the last view stays | PC_ROWS 30 Dec |
| A WWE 2K24 superstar with own 2K24 moves and entrance in one mod | never put together; the superstars alone are offered since 31 Dec (partly tested) | newer_page.cpp kStarsRow |
| Backstage rooms online with a Switch | not proven to stay in step, switched off | online_rooms_core.h |

## In main, but nothing a player notices

Test aids, a match log that a chamber no longer floods (f5d873ac), more log lines (long stuck pairs, the entrance editor, full lists), test scripts, converter tools and notes for the rooms, and guards that never
fired: 844e4e08 (online search results too big for the game), 48354173 (damaged mod list for Universe), e2037aad (DLC lists cut short).

## Notes from the last pass (30 Dec)

The way backstage from the ring is offered by backstage_choice.cpp kProven (normal, extreme, table, ladder and TLC kinds among them); not in cages, cells, chambers, over the top rope, or the new kinds of match.

Left out by the rule "made and cured between two test builds", no player ever had them: a room mod that used the game's own motion numbers (wrong motions, one
colour, a crash after the bell; the Room Maker and the rooms' converters were never released), the lights in SYM's room 128, and Mali mode leaving its new settings behind.
Also one-take entrances of WWE 2K14 to 2K17: greyed out for a while (6d549e0e, 2058ff8c), offered again, uncut (a6b1c03e, d91c836d, d3904bfa). 2.2.9 already ported them, so
nothing changes for a player. Played: 2K15's 282 and 2K17's 715, stage to ring, 715 on into the match. Open: skipping, as a tag, HAVE A LOOK, online; fireworks not seen.

Nothing new, but worth knowing: women online already work, the host picks CREATE SESSION > MATCH RULES > GENDER = DIVAS (guide text only, 3ecaf2ec; played in step, PC_ROWS WOM).
