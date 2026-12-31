# SvR 2011 port 2.3.0: everything that changed

Up to date as of 31 Dec 2026. **2.3.0 is not released yet.**

**174 changes:** 101 added, 57 fixed, 10 changed, 6 optimized.

| | How far it is | Changes |
|---|---|---|
| ✅ | tested, seen working | 42 |
| 🟡 | partly tested | 74 |
| ⬜ | written, not tested yet | 58 |
| 🔧 | still being worked on | 0 |

Good to know:
- Most tests were done on PC, on test builds. The most important things are tested again on the version meant for release.
- On Android, test builds of 2.3.0 ran on two phones, a Galaxy Z Fold and a Galaxy A51. The Switch version is built, but not tested.
- "Potential fix" means it should be cured, but it isn't proven for the players who had it.

## Added

### Matches

- ✅ Up to 100 weapons in an Extreme Rules match (it was 9): 10 of each, 28 different ones, on thirteen pages of the wheel under the ring. LB turns the page. *(also online between two games on one PC, and at a steady 60 fps)*
- ✅ Up to 15 weapons from under the ring can be out at once (it was 4). *(not checked in a backstage room)*
- 🟡 BACKSTAGE MATCHES option: superstars use their own moves backstage and you win by pin, not by K.O. Off by default, offline only, not in story matches. *(one on one in the game's own rooms works; 2 on 2 not seen)*
- 🟡 The baseball bat, dumbbell, fire extinguisher and tire sit in the hand in Extreme Rules instead of floating beside it. *(seen in the hand, online too; a full six-man match is still to do)*
- 🟡 Go backstage from a ring match, with BACKSTAGE ACCESS on the match card (off at first): up the ramp, press Y at the stage, fight in an HCTP or SYM room and come back. *(there and back with Y in Here Comes the Pain's rooms and Shut Your Mouth's; pins, submissions and count-outs count there; a six-man match went along too. Shut Your Mouth has all eleven rooms on PC and on phones offline, Times Square and The World too: tried on PC with two and with four men, and on two phones with two; the Switch has nine for now. With too little memory free, the game takes nine by itself. Online it works one on one: it stayed in step between two PC games in four tests; with a phone it wasn't tried)*
- 🟡 More match types offline: 96 more tag team, handicap, triple threat and bigger matches, such as 6-WAY TABLE, 6-WAY TLC, 6-WAY CAGE and 1 ON 5 LADDER. *(all are offered, but few have been tested: 36 were played through. Some crashed in tests on phones; there are potential fixes. Not online)*
- 🟡 New kinds of match: I Quit, Gauntlet Turmoil, Defeat the Clock, and picking the three falls of Three Stages of Hell yourself. *(each was played in a test game, partly with a test aid; not online)*
- 🟡 King of the Ring: a page with the bracket, and its matches played one after the other. *(a semi-final and a final were played, the final won by a test aid; not online)*
- ⬜ A random superstar with BACK at character select.
- ⬜ Three options for matches: a match clock, a few seconds of their theme when somebody comes into a running match, and a crowd that cheers louder as the match goes on. All off by default. *(the theme and the crowd work offline only)*

### Backstage rooms from Here Comes the Pain

- 🟡 Seven backstage areas from Here Comes the Pain: Back Entrance, Parking Lot, Training Room, Times Square, Outside the Arena, and Fountain Square dry and with water. *(whole matches played; the two Fountain Squares not seen on the newest builds. The final room files are still to be made)*
- ✅ Walk from room to room in the middle of a match, through doors with their own camera scenes. Things stay broken and weapons stay where they lie. *(eight doors in one go)*
- 🟡 HCTP's weapons with their own animations: chair, pipe, trash can, barrel, lid, locker door, TV, box, hammer, bat, hubcap, fire extinguisher, tire. *(chair, pipe, barrel, can and locker door used, thrown and picked up again; throws of the TV, box, bat, lid and hubcap not seen on the newest builds)*
- 🟡 Vehicles and machines: motorbike, forklift, shopping cart, treadmills, sandbag, steam valves, taxis that run people over. *(motorbike and forklift seen; driving, braking, getting off, being knocked off and climbing on a taxi worked; the solid sandbag, the toilet door and crushed cars have no result yet)*
- 🟡 Climbing, jumping down, falling off edges, and being thrown into lockers, shelves, windows and crates. *(no complete run of every object on one build)*
- 🟡 Everybody fights with their own moves, signatures and finishers in these rooms, and matches end by a counted pin. *(pins and own holds seen; a hold runs its time, can be given up and is let go for a cover, by a test aid; a win by the player only with a test aid, or a quiet opponent)*
- 🟡 HCTP's rules in its rooms: damage, special meter, no stamina, and its own timing for reversals. *(the player's reversals and the damage of strikes seen; no stamina, the cost of a reversed special and each superstar's own ratings not played)*
- 🟡 The computer reverses by HCTP's rules in these rooms. *(it reversed several times in one room; not checked in the others)*
- 🟡 HCTP's own stances backstage, also when worn down. *(they are used by the log; the picture wasn't clear)*
- 🟡 HCTP's water, steam, smoke, glass and explosions, and soft shadows under people and weapons. *(water and shadows seen; no complete check of every effect)*
- ⬜ HCTP's music, background sound and object sounds in its rooms. *(all tests run without sound, somebody has to listen)*
- 🟡 These rooms with three, four and six people. 6-MAN is three against three, and nobody puts a submission hold on their own partner. *(three and six people played there; three against three as teams has no result yet)*
- 🟡 One on one, two on two, three on three and 2-2-2 end in a draw after ten minutes in these rooms, as in the original. *(seen in one on one: a draw after the full ten minutes, then the results and a REMATCH; the team matches and online not seen)*
- 🟡 TIME LIMIT on the match card for these rooms: 10, 15, 20 or 30 minutes, or none. *(offline only; ten minutes was played to the end, the other choices weren't)*
- 🟡 SLOBBER KNOCKER: ANYWHERE from Here Comes the Pain: you against 24 opponents, one after the other, through six backstage rooms, with the ten best times. *(the whole course ran on PC and on a phone, but a test aid beat the opponents: never played for real yet; the 60-minute limit isn't tried)*

### Backstage rooms from Shut Your Mouth

- 🟡 Fourteen backstage areas from Shut Your Mouth: Locker Room, Corridor, VIP Room, Outside Corridor, Plaza (two), Times Square, Stock Room, Boiler Room, Parking, The World, Station, Winter Plaza and Winter Times Square. *(all fourteen entered, whole matches in some; the final room files are still to be made)*
- ✅ Three groups of rooms joined by doors and gates, in one match. *(mostly with the opponent held still)*
- 🟡 The subway train: board it, ride to the next station and back. *(seen, with an opponent and with six people aboard too, and the match can be won after a ride. The ride's own camera shots offline are written, not played (potential))*
- 🟡 A motorbike and two cars to drive in the Plaza, with spins that knock people down. *(driving, getting off and knocking the driver off worked; a throw at a seated driver costs them no health)*
- 🟡 Furniture in the VIP Room is solid and slides when it is pushed. *(works; squeezed between two pieces not seen)*
- 🟡 Snowballs, footprints in the snow, passing traffic, parked cars that dent, lockers and boiler doors. *(some seen, many not yet looked at one by one. The glass pane and the stack of things break as a punch lands, and a swung table leaves them whole: seen)*
- 🟡 Shut Your Mouth's own rules in its rooms: camera, damage, and when the computer uses its specials. *(whole matches played with them; the computer's specials still being checked)*
- ⬜ Teams of two in Shut Your Mouth's rooms (2-2-2), with that game's own partners.
- ⬜ The computer breaks up pins in Shut Your Mouth's rooms when more than two people fight.
- 🟡 TIME LIMIT for matches in Shut Your Mouth's rooms: 10, 15, 20 or 30 minutes, or none. The words TIME OUT and DRAW show at the end. *(a match ended in a draw by time, with the limit shortened by a test aid; offline only; with three or four people each for themselves there is no limit, as in the original)*
- ⬜ Shut Your Mouth's music and sounds in its rooms. *(all tests run without sound)*
- ✅ I QUIT in Shut Your Mouth's rooms, one on one. *(said yes, said no six times and then yes, asked by the computer, and a REMATCH, with a quiet opponent; offline only)*
- 🟡 SLOBBER KNOCKER: ANYWHERE in Shut Your Mouth's rooms. *(the whole course ran to its end twice on PC, but a test aid beat the opponents: never won by fighting; not run on a phone; offline only)*

### Both sets of rooms

- ⬜ The rooms from both games come with the game: they are installed and switched on by themselves. *(no result of a fresh install with them yet)*
- ⬜ One mod can hold many rooms: up to 48 in the backstage menus, installed, switched on and removed as one. *(no complete package has been installed and played)*
- 🟡 The rooms can be played online when everybody has them switched on: one on one, and with three, four and six people. PC with PC, PC with a phone, and phone with phone. *(one on one, three, four and six people stayed in step between PC games, with doors too, and a PC with a Galaxy Z Fold to a real pin. At most three real players were tried, the rest were computer opponents; three or more people together with a phone weren't. Two phones, a Galaxy Z Fold and a Galaxy A51, stayed in step for one whole match. The Switch can't play in these rooms online. The rooms are never sent to the other player. A match goes straight to the results)*
- ✅ A picture of the winner after a match in the backstage rooms, with their theme and the crowd's cheer. *(seen in rooms of both games; offline only)*

### Weapons you make

- ✅ Weapon mods as files you can install and share; up to 42 can be on at once. *(43 were on: the last one is left out, nothing breaks)*
- ⬜ Weapon mods have sounds when they hit, drop and break: those of the weapon they act like, or of another one. *(all tests run without sound)*
- ✅ A weapon mod's own picture on the weapon wheel. *(on the first and the second page, in two picture shapes; not seen while its place is lit up)*
- ⬜ Throw your own weapon with B in normal matches, when it acts like a chair, kendo stick, sledgehammer, guitar, mop, crutch, trash can or title belt.
- 🟡 A weapon mod's own sounds for a hit, a landing and a break, from your own files. *(the first hit sound and the landing sound started in a test game; nobody has listened to them. The break and online play weren't tested)*
- 🟡 WWE 2K24's microphone as a weapon with its own animations, held and swung. *(seen in a test game; how the computer uses it wasn't checked)*

### Superstar mods, titles and entrances

- ✅ New championships, tag titles too: name, brand, first champion, picture, and a belt of your own or one from SvR 2008, 2009 or 2010. Not online; three own belts at once. *(the win celebration and picking the belt up in a match are not checked)*
- 🟡 In a title ladder match, a title mod's own belt hangs over the ring. A new title without a belt of its own shows the one it was made from. *(a new title's own belt hung there and somebody took it; a new title without a belt of its own not seen)*
- ✅ Superstar Threads for a mod's second, third and fourth attire.
- ⬜ Tag team and trio entrances from the PS2 games can be ported.
- 🟡 Entrances, scenes and moves ported from WWE '12 to WWE 2K17 keep the facial expressions of their own game. Those converted before 2.3.0 have to be converted once more. *(seen right in a game: at least one entrance from each of the six games, and one move from WWE '13)*
- 🟡 Announcer calls for your superstar: from your own sound file, or taken from WWE '12, WWE '13, WWE 2K16 or WWE 2K17. You pick the clip by ear. *(the clips were read out, and your own recording was started by the game; nobody has heard one in a match yet)*
- ⬜ Entrance props move by their own motion in ported entrances, such as Jake Roberts' bag from WWE '13.
- ⬜ Moving faces for imported avatars, from the avatar's own face shapes.

### Mod Maker

- ✅ Weapons page: take one of the game's weapons and give it new pictures, or use your own 3D model.
- ⬜ The Weapons page says whether your weapon can be thrown with B, or what its model lacks.
- ✅ Championship page: make a new title, not only change the game's.
- ⬜ It checks room mods and shows them as one mod on the Installed page.
- ✅ Adding an object in the 3D editor can be undone.
- 🟡 Blender: send superstars, weapons, belts and arenas to Blender and get them back with one button. *(the trips there and back worked in tests and with an arena; not all results were seen in a game. Needs Blender 5.2 or newer)*
- 🟡 Arenas in Blender: the ring stands there as the game builds it, with the mirrored half and a guide strip for the way to the ring. What you delete is gone in the arena too; it asks first when more than half is missing. "Make it fit" makes a heavy arena lighter. *(seen in Blender and the Mod Maker; an arena changed this way wasn't played as a check of its own)*
- ⬜ Simple arena: an empty hall shows in 3D at once, and you say where the superstars walk in. A Flat box keeps them on the floor all the way. *(seen in the Mod Maker only)*
- ✅ A stage height of its own for an arena mod, so superstars walk on its stage and not through or above it. *(entrances, Royal Rumble entrants and the way out after losing, on two arenas; not online)*
- 🟡 Announce tables in arena mods: move, turn or leave out each table, or use your own model. *(moved, left out and own tables were seen. At a table turned by about 30 degrees one throw onto it failed, so the Mod Maker advises against that)*
- 🟡 Room Maker: build your own backstage rooms, with a library of objects from other arenas and a preview with two superstars in the room. *(seen in the Mod Maker; no room made with it has been played)*
- 🟡 Backstage rooms from WWE '12, WWE '13 and WWE 2K14 (beta). *(one from WWE '12 and one from WWE '13 were walked through, every door; no fight, computer opponent or online, and nothing from WWE 2K14)*
- 🟡 For mod makers: rooms from your own Here Comes the Pain and Shut Your Mouth discs. *(they came out the same as ours; players need no disc)*
- 🟡 Your weapon in the superstar's hand, with a preview of the swing, and arrows to move and turn it with the mouse. *(seen in the Mod Maker only)*
- 🟡 Your own shape for a title belt, made in a 3D program. *(seen in two entrances and hanging over the ring; a changed belt gets a back side too, seen once)*
- ⬜ Your own clothes for Created Superstars, and hard parts that don't bend, made in a 3D program. *(written and tried on files; not worn in a game)*
- ✅ A part of an FBX superstar can be "Only in the entrance", such as a jacket that comes off for the match. *(a jacket was worn to the ring and off in the match)*
- 🟡 WWE 2K24: superstars, objects, songs, movies and arenas with their crowd. *(a superstar was seen in an entrance and a match, without blinking, moving hair or a moving face; their moves and entrances don't come along; the RAW arena was seen in an entrance and part of a match; songs and movies weren't played in the game. For movies you install a video tool yourself)*
- ⬜ WWE 2K20, 2K22, 2K23 and 2K25: objects and movies only (experimental). *(never tried with a real copy of these games)*
- 🟡 A settings window, with ways to load things faster. *(seen in the Mod Maker)*
- 🟡 The Mod Maker on Android, as an app of its own. *(it ran on a Galaxy A51: every page opened, mods were installed, a title and an entrance movie were made. A movie made on the phone was seen in the game)*
- ⬜ Experimental: an arena's own lights in the Arena Editor. *(never tried in a match)*
- ⬜ Experimental: placing the way backstage in your own arena. *(never tried in a match)*
- ⬜ Experimental: your weapon's own damage, weight and hit area, and how it is turned and placed when it lies, is held, swung or thrown. *(never tried in a match)*

### Online

- ⬜ ONLINE says why it is off: not signed in, a sign-in that has ended, or which game file is different.

### Universe and story

- 🟡 EXHIBITION SCENES (OPTIONS, GRAPHICS, GAME tab): how often a one on one exhibition match gets a story scene before or after it, from 0 to 100. It is at 0 at first. *(all eleven scenes before a match were seen to their end, with the setting as players get it. Scenes after a match, following a pin or a knockout, were seen in test games, but not yet picked by the setting itself. Only for two men, no women and no created superstars)*
- 🟡 Your own music in the Story Designer. A story with your own songs can't be uploaded. *(picking, saving and playing songs works on PC; how loud it is hasn't been checked by ear; songs from superstar mods, Android and Switch not tested)*
- ✅ UNIVERSE SCENES (OPTIONS, GAME tab): how often a WWE Universe match gets one of Universe's own scenes, from 0 to 100, or as the game does it. *(0, 50 and 100 did what they say, read from the game's log)*
- 🟡 Road to WrestleMania, VS. UNDERTAKER with a superstar mod instead of a Created Superstar: MODS below CREATED SUPERSTAR. *(on PC the story started with the mod and went on with the same superstar after CONTINUE; if the mod is gone, the superstar it was made from takes over. On a phone only the start was seen)*
- ⬜ Story Designer: arena mods for scenes too, not only for matches.
- 🟡 Your own sound effects in the Story Designer, from the Sounds folder, over the music. *(picking, saving and playing them worked; a story with your own sounds can't be uploaded)*

### Launcher and RecompLauncher

- ⬜ RecompLauncher can set the game up and keep it up to date. *(needs the final download)*
- 🟡 Recomp Achievements: your achievements and what you are doing show on your RecompLauncher profile. *(tried with a stand-in for RecompLauncher, not with the real one)*

### Discovery, supporters and reports

- ✅ Share weapons and new championships on Discovery. Older versions of the game don't see them. *(on a private server; Android not run)*
- ✅ A Backstage type on Discovery, for room mods. *(on a private server; Android not run)*
- ✅ VIP for supporters: mods up to 1 GB each and 10 GB in all. One Ko-fi donation with your online name in the message is enough. Everybody else keeps 250 MB a mod, and everybody can download the big ones. *(uploading and downloading on a private server; Android not run)*
- ✅ A broken Discovery download goes on where it stopped. *(on PC; Android not run)*

### Android

- ✅ Screen resolution (Display settings): a full, 720 or 540-line picture, for slower phones. *(on two phones. At 720 lines the touch buttons and the frame counter keep their size)*
- ⬜ The touch buttons show the words of the port's own prompts: door, referee and way backstage.

### Saves and match recordings

- ⬜ If the game closes while it is saving, your last good save is kept or brought back, and the game tells you.
- ✅ If a save needs DLC that isn't installed, the game keeps a copy of it and names the missing DLC, so a new game can't overwrite it. *(how the message looks on screen is not checked)*
- ✅ Backstage matches are recorded for problem reports too. *(Royal Rumbles not checked)*

### Graphics, menus and speed

- ⬜ "By Kaiko Clanworth" at the bottom right of the main menu. *(it only shows in a visible game, so somebody has to look)*

### Server and dashboard (only the user sees these)

- 🟡 Give and take VIP on the dashboard, with a log and Ko-fi's last call. *(rehearsed with the server package; not on the live server)*
- ⬜ Kaiko's Ports shows each port's GitHub issues and RecompLauncher reports. *(not on the live server)*

## Fixed

### Matches

- ✅ The baseball bat and the tire now take health. They knocked people down but did no damage.
- ✅ Pick the Winner can choose every wrestler in a Triple Threat or Fatal 4-Way. *(seen in a Triple Threat)*
- ✅ Lumberjack matches without lumberjacks (potential fix).
- ✅ Royal Rumble: two people stuck together for the rest of the match when a man grapples a groggy diva (potential fix). *(7 of 7 were clean; not seen online)*
- ✅ A wrestler frozen in a missing move gets going again after about a second, at any time in the match. *(only with a missing move made on purpose)*
- ⬜ 6-MAN > BACKSTAGE opened the Three Stages of Hell list.
- ⬜ A crash in 6-man Hell in a Cell and similar matches, when a computer wrestler loses the opponent in the middle of a set-up (potential fix).
- ⬜ A crash when a computer wrestler looks for a way outside the match area (potential fix).
- 🟡 Matches with very many weapons and objects no longer overwrite the game's memory; a weapon there is no room for is left out (potential fix). *(long matches with 100 weapons ran without a crash; the limit itself wasn't reached)*

### Weapons you make

- ✅ A weapon mod could vanish for good at the B button.
- ⬜ A weapon mod behaved differently depending on the number it happened to get, so it could differ between two players (potential fix).
- ⬜ A weapon mod let go in the middle of a swing falls like any other weapon. *(struck out of the hand and breaking were seen, this case not)*
- ✅ With too many weapon mods on, the game overwrote its own memory.

### Superstar mods, titles and entrances

- ⬜ Ported PS2 entrances: people stood in the wrong place. The entrances have to be ported again.
- 🟡 Scenes and entrances ported from WWE '12 to WWE 2K17: smaller people no longer float above the floor. They have to be converted once more. *(seen right in two scenes with women; an entrance of a smaller person not seen)*
- ⬜ Ported entrances: caps and sunglasses follow the head (potential fix). The entrances have to be ported again.
- 🟡 Superstars ported from WWE 2K15, 2K16 and 2K17: 73 more get their titantron, such as teams and second looks, and five get a theme song they didn't have. The Mod Maker says when a song is a team's or the game's default one. They have to be ported again. *(three of the films were looked at and two superstars ported whole; not played in a match)*
- 🟡 Shawn Michaels ported from WWE 2K17 gets his own theme instead of D-Generation X's. He has to be ported again. *(the song is the right one, by ear; not heard in a match yet)*
- 🟡 Entrances ported from WWE 2K15 no longer bring that game's ring floor along, which stood as a grey slab through the ring. For a mod made with 2.2.5 to 2.2.9, the Mod Maker's mod check has a button, "Take the ring floor out". *(an entrance that had the slab was seen right without it. The button works in the Mod Maker; a mod cleaned with it wasn't played)*
- 🟡 Solid parts of props in ported entrances, such as John Cena's cap from WWE 2K14, are no longer see-through. The entrances have to be converted once more. *(the cap was seen solid; no other prop looked at in a game)*
- ⬜ Ported entrances from SvR 2010 to WWE 2K17 bring their fireworks at the right moments (potential fix). The entrances have to be converted once more.
- ⬜ Superstar mods past the game's own 322 places say MODDED and get their own name call and title from the announcer. Their move-sets can be copied and edited (potential fix).
- ✅ A crash in group entrances when someone's information is missing (potential fix). *(only with a fault made on purpose)*
- 🟡 CREATE A MOVE-SET: garbled names and a crash with big move packs (potential fix). *(the crash guard was seen; the garbled names were never reproduced)*
- ⬜ CREATE AN ENTRANCE: a crash on Android when the editor opens (potential fix).
- 🟡 Two mods with the same internal name are both kept, when they are by different authors. *(the launcher keeps both; two real superstars side by side in the game not seen)*
- 🟡 Two move packs that use the same move numbers no longer overwrite each other. *(right by the game's log; not looked at in the picture yet. Two clashing submissions stay as before, with a message)*
- 🟡 A theme song whose loudness couldn't be measured came out far too loud when it was converted. *(tried with sound files, not heard in a game)*

### Mod Maker

- ✅ 3D objects with several materials lost some of them, or closed the Mod Maker. An object that looks wrong has to be removed and added again.
- 🟡 Most superstars converted from another game got Big Show's size, moves and commentary when they were installed or saved from the Superstar page. They have to be converted again; the mod check points out most of them. *(seen right in the Mod Maker, not played. Superstars installed straight from the converter's own file were never affected, nor those built on one of the nine fighting styles' own superstars, such as John Cena)*
- ✅ The move preview puts the opponent in the right place for most grapples. *(seen in the preview)*
- ⬜ Moves ported from WWE 2K14 with folded-up bodies, or that played several times over (potential fix). The moves have to be ported again. *(right in the preview, not seen in a match)*
- ⬜ Taunts ported from other games showed as not available (potential fix). They have to be ported again.
- ⬜ Movies in the newer Bink 2 format are made into .mp4; the released versions refused them.
- ✅ Arenas brought into the 3D editor no longer lose half the size of their biggest picture. *(seen on two arenas in the Mod Maker)*
- ⬜ FBX import no longer says that a superstar model with more than about 10,500 vertices can't be built. The game has room for about 85,000, a phone with little memory for about 55,000. *(a model of 21,721 was built; the new messages weren't looked at with a big model)*
- 🟡 The entrance preview no longer shakes when the camera is far away or close. *(measured; not looked at by a person)*

### Online

- ✅ Too many Paint Tool pictures no longer lock you out of online.
- ✅ Editing a Paint Tool attire replaces its old picture on the server instead of adding one.
- ⬜ A rare way for two games to drift apart after waiting for the connection.
- ⬜ The lobby no longer waits up to 30 seconds for a player who has left.
- ⬜ Online against somebody with a slower game: the faster game could stay in its menu mode for the whole match, without the match buttons on touch screens, without the full picture on wide screens, and without FRAME RATE 30 (potential fix).
- ⬜ A rematch online with the same people and arena now checks that both games are set up alike, as the first match does (potential fix).
- ⬜ The menus get their own settings back after an online match: touch buttons, frame rate and picture shape (potential fix).
- 🟡 Online with three or more players: when one of them drops out, the match no longer stands still for good. If it still does, it ends for everybody after about 20 seconds, in a Royal Rumble too (potential fix). *(played on PC with three games, one of them dropping out, backstage: the match went on in step to the end. The way out after 20 seconds and a Royal Rumble weren't tried; the original game had this fault as well, at the ring and backstage)*
- ✅ Online: two players who have the same superstar mod are no longer told that their match setups differ when the mod has another number on each PC (potential fix). *(three people, the mod under another number on each PC)*
- ✅ Online: a match type you picked offline and left again no longer changes your side of a friend's match (potential fix).
- ⬜ Online with three or more players: when somebody quits, the others are no longer told that their games are out of step, though they weren't (potential fix).
- ⬜ An invite you accept right after an online match works (potential fix).

### Universe and story

- 🟡 Superstar mods keep their place in Universe when they are off, moved or deleted. A stand-in wrestles meanwhile. *(works with another mod left; deleting the very last one is not checked since its fix)*
- ⬜ WWE Universe: a load that fails or is cancelled no longer clears what Universe keeps about your superstar mods, such as their rivalries (potential fix).

### Launcher and RecompLauncher

- ✅ Leftovers of an interrupted install are no longer read as mods.

### Android

- ⬜ A report that can't be sent says why: no address found, no secure connection, or the upload broke. *(tried on PC with made-up faults, not on a phone)*
- 🟡 "The GPU stopped answering" on phones: the game measures the wait for the graphics chip and no longer gives up too early (potential fix). *(seen working on one phone with the fault brought on by a test tool)*

### Graphics, menus and speed

- 🟡 A crash when very much is drawn at once, for example with the camera far away and many weapons (potential fix). *(the crowded matches ran clean; no far-away camera check)*
- ⬜ Free camera: zooming in no longer changes the shine on a wrestler.
- ⬜ Windowed mode with Windows scaling: the window could open bigger than the screen (potential fix).

## Changed

### Matches

- ✅ The bat and the dumbbell are swung with one hand and hit sooner than before, with the same damage. *(the fire extinguisher hits a little later)*

### Mod Maker

- 🟡 Bigger arenas: the Mod Maker no longer refuses or shrinks an arena over 350,000 points. It warns instead, and a PC can load up to 1,150,000. If a device has no room for an arena, the game plays its own arena and says so. *(several big arenas were played on PC, among them a whole city, some at 30 to 40 pictures a second. That a big arena's far parts can be seen, and the notice on a phone, weren't checked)*

### Online

- 🟡 FRAME RATE 30 online now only draws half the pictures, and the match itself runs on at full speed, so a slow phone holds the others up less. *(a PC game showing 30 pictures stayed in step at full speed; not tried on a slow phone)*
- 🟡 PC, Android and Switch now round their sums alike, so matches between them stay in step. *(two different phones stayed in step; so did a PC and a Galaxy Z Fold. The Switch wasn't tried)*

### Launcher and RecompLauncher

- ⬜ Mods page: small mods show their size, long type names fit, and mods that need a newer game are marked.

### Discovery, supporters and reports

- 🟡 Reports with big mods wait longer for the server, and one whose upload breaks on Android is tried once more. *(against a stand-in server; not run on a phone)*
- 🟡 Suggestions can be closed, and Report a problem can show a notice. Both are off until you turn them on. *(server side only; the pages in the game and launcher not seen)*

### Android

- ⬜ Sound is in stereo by default, for phones with missing or quiet sound (potential fix). A setting brings 5.1 back.

### Switch

- ⬜ The Switch version is built from the same 2.3.0 and gets what the game itself gets; problem reports from it now show the memory in use. *(built, not tested: 2.3.0 has never run on a console. Shut Your Mouth has nine rooms there instead of eleven, and the backstage rooms can't be played online)*

### Server and dashboard (only the user sees these)

- ✅ The limit for Paint Tool records can be set on the dashboard. *(on a private server)*

## Optimized

### Mod Maker

- 🟡 Theme songs load faster the first time. *(a quick song is as long and as loud as before; nobody has listened to it)*

### Android

- 🟡 Mali mode is much faster: one on one went from 37 to 57-60 pictures a second on a Galaxy A51, with FRAME RATE at 60. Switching the mode off brings your settings back. *(measured on that one phone: 57 to 59 over a first match, about 45 in the second once it is hot, and a steady 30 at FRAME RATE 30; the launcher says so too. The scene after a match ran at 40 to 47; the mode now leaves the glow of bright parts out of the game's scenes, not measured yet. Six people about 30; other phones not measured. The mode still starts at FRAME RATE 30)*

### Graphics, menus and speed

- 🟡 Short freezes on slow hard disks: problem logs and recordings are written beside the game instead of holding it up. *(long freezes were gone with the logs; the recordings' part wasn't compared)*
- ✅ The setting that picks the processor cores for the game (process_affinity) now really holds.
- ⬜ Phones and Switch no longer keep a processor core busy during very short waits, so they should run cooler (potential fix). *(not built yet either; PC never had this)*
- ⬜ Twice the memory for effects such as water and smoke in a match. *(no check of its own)*

## Still to do before the release

- Test the most important things on the release candidate, on PC and phones
- Memory on phones: after several big matches in one go, a match with weapons ran out of memory and the game closed. Open
- Listen to the sounds: every test runs without sound
- Put the new server version live (weapons, titles, backstage and VIP on Discovery need it)
- Your word to release

## Not in 2.3.0

Taken out, or in the files but switched off, so please don't promise these:

- Backstage from the first SmackDown! vs. Raw *(a private try-out, hidden)*
- Rooms from the players' own discs *(dropped: only mod makers need the discs)*
- Knock-outs in SLOBBER KNOCKER: ANYWHERE of Here Comes the Pain *(never seen to work in a test, switched off)*
- A title's own belt when it is picked up in a match *(never seen in a game, switched off: it is still the game's belt)*
- Announcer calls from SvR 2008, 2009 and 2010 *(those games don't say which call is whose)*
- The subway ride's own camera shots online *(online the last view stays)*
- A WWE 2K24 superstar with own 2K24 moves and entrance in one mod *(never put together; the superstars alone are offered since 31 Dec (partly tested))*
- Backstage rooms online with a Switch *(not proven to stay in step, switched off)*
