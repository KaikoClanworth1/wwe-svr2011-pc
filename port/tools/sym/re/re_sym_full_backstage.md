# From the ring to every room: Times Square, Plaza B, the winter rooms

Asked by SYM Main, 27 Dec 2026, for the build after m23. Reading only: nothing here was built or played.
Marks: **[c]** read in SYM's code, **[d]** read in its data, **[l]** likely; "ours" is `sym-merge-hctp` at 2c706134 and the sets `mods_12`.
The base is `re_sym_world.md` 2.1 to 2.8 and 7; this page adds what was missing there and puts it together.

## In short

| room | does SYM get there from a ring match? | how |
|---|---|---|
| Times Square (24), The World (25) | **yes** | stage gate, Corridor, Plaza, Station, train; The World by gate 125 in Times Square |
| Plaza B (38) | **no, never.** No gate and no train leads to it, and nothing leads out of it | only as the starting room picked in the menu, two men at most |
| Winter Plaza (34), Winter Times Square (36) | **not from an exhibition match in the ring.** In the season yes, in five of its months | they take the place of Plaza and Times Square, all at once; never both kinds in one match |

What stops us is one thing: rooms 124 and 125 are not in the set a ring match loads. The train's code, the doors and the way back are there.

## 1. Station to Times Square by train

**The way there** (`CTrainGimmick::MyAction` 0x2935b0, at 0x293bf8) [c]

1. The train has shut its doors with nobody in a doorway. In that same update it asks: is no room being loaded, does the match type allow backstage
   (rule byte +0x0C), is a **player's** man inside (`IsAreaIn2` & 2). A computer's man alone doesn't count.
2. All yes: `CGmMoveStage(24, gate 140, camera act 15921)`; **36 in place of 24 if `snow` is set**.
3. Its constructor (0x29ad60) stops the pads and the match camera and asks at once for `/STG/24` to be read **in the background**, while the
   train still rolls. Update 60: the camera trip starts and the match clock stops. Update 360: the music fades out in 60.
4. The change comes when two things are true: **the file is read and the camera trip is over** (0x29af10). There is no fixed length: a slow disc only makes it later.
   The match clock runs again from then on.
5. `Action__5CGame` (0x1348b8) hands the number to `SetAny`. It first asks two "forbidden rooms" of the rule (+0x2D, +0x2E);
   they are 255 (none) in every type that has backstage [d].

**What is thrown away and what is made** (`SetAny` 0x13f0b0, in this order) [c]

| | |
|---|---|
| thrown away | the sounds of the place; weapons 0 to 63, **also one in a man's hands**; the whole old stage with its models, collision, moving objects; a page of memory |
| kept | the men themselves, the same objects: so health, marks, stored specials, who is out [l: nothing in the routine writes them]. The match clock's count, the score |
| made anew | the stage, its light, its objects and gates, the place's own weapons, the camera, the music. The microphone in I Quit; the three hardcore weapons only in an arena |
| set on every man | "inside a room" (+0x166), gravity from zero, stance, a new target by pairs of places; pads off for 30 updates while the picture fades in |

So a broken thing is whole again whenever one comes back, and only **one place is ever in memory**.

**Who goes, and where they appear.** Everybody in the match, also who stood on the platform, the opponents and the referee. They appear at gate 140 in Times Square
(24.4, 0, -106.6, turned 180), at the eight places of any gate (`re_sym_world.md` 2.7), in a normal fade: no train is seen there.

**The way back.** Gate 140 is an ordinary gate (exit act 15915) and leads to 23 with arrival gate 0. `SetAny` knows that pair, "Station, no gate" (0x13fcb4): it plays the
arrival camera 15920 and puts the first seven places inside the train as it comes in (`m_TrainStartPoint`).
From there to the ring one walks: Plaza, Corridor, gate 118. There is no short way.

**Locks don't matter**: item 77 and the others are asked by the menu only, never by a gate or the train.

## 2. Plaza B

**SYM never links it.** Three places were checked:

* the table of where every gate leads (0x3860b0, gates 115 to 143, all 29 read): stages 0, 20, 22 to 29, 32, 33. **38 is not in it** [d];
* the room's own 50000 text: no gate stands in it, so nobody gets out either [d];
* the two routines that change the room in a match: `CMoveStage` (gates) turns only 22 into 34 and 24 into 36; `CGmMoveStage` (train) knows only 24 and 36 [c].

It is a starting room of the menu (unlock item 75) and is refused with three or more men. The match begins and ends in it.
Whether a season script starts a match there was not searched; that too would be a start, not a way.
**So a way from the ring to Plaza B would be an addition of ours.** That is for the user to decide.

## 3. The winter rooms

`snow` is one switch for the whole match. It is cleared as a match is set up (0x130c80) and set in only two cases [c]:

1. the match **starts** in 34 or 36 (`CGameSetup` 0x13d454);
2. a **season** match in the months 9, 10, 21, 22, 23 of the season's own count, which runs over two years (`GameStart` 0x372250, `AdvStart` 0x373200). Which calendar
   months those are was not looked up; a winter each [l].

With it set, every gate to 22 leads to 34 and every way to 24 leads to 36 (`CGate4::Action` 0x14c48c, the train 0x293c80). The gates, their numbers and places are the same, the neighbours too.

* **An exhibition match that starts in the ring never has snow**, so it never sees 34 or 36. A match started in Winter Plaza can walk to the arena and back, and keeps its snow.
* Never Plaza and Winter Plaza in the same match.
* Beside it: in the season's two shows in England (13, 14) the gates to the Plaza are dead, so the train and Times Square can't be reached there.

SYM's own way for ours would be: snow is a property of the match, not a place one walks to. A choice for it on the match card would be ours, not SYM's: a question for the user.

## 4. What is in the way in ours

**Not in the way** (read): the train's trip is the core's door 900 to 140 (`train.cpp` `Trip` -> `GoThrough`), the same call as every other door in a ring match; `sleep`, `RoomChar`, the camera
of each room and the grid take whatever rooms the set has. If a set has no door 140, `room_data.cpp` leaves door 900 out, and `Leads()` then plays SYM's train of a match without backstage: it opens, stands
as long as somebody is inside and leaves empty. That is what one sees today. Both rooms lie well behind the line between ring and rooms (z -157): 124 z -511 to -309, 125 z -482 to -344.

### 4.1 A first test without any code: symcity in place of symworld

`symcity` has 122 123 **124 125** 126 and **120, the Corridor**, at the same place as in symworld. The access takes the first installed row with `hctp=120` (`backstage_choice.cpp` `RowOf`) and reads the files of the
row's `world=`. So a test folder whose only row for 120 says `world=symcity`, `gimmick=SYWC`, `hctp=120` should give, on exe_m22 as it is: ring, Corridor, Plaza, Station, **train, Times Square, The World**, and all the way back.
Smaller than what is loaded today (106 models against 156, 128 objects against 115, arena.pac 15.2 MB against 16.3).
Missing in it: Locker Room, VIP Room, Outside Corridor, Stock Room, Boiler Room. So it is no answer, but it proves the train from a ring match before anybody builds a bigger set.
Pass: `fighter N is aboard: on to Times Square`, `hctp: door 900 (room 123) -> door 140 (room 124)`, then gate 140 back, and the ring as it was left.

### 4.2 One set with all eleven rooms (what I recommend)

Counted from the finished sets. Sizes unpacked in MB; "eleven" is symworld plus 124 and 125 as they are in symcity.

| | nine (today) | eleven | limit | who |
|---|---|---|---|---|
| models | 156 | **193** | 209 free in the fullest stock arena: fits, 16 left. An arena mod may have fewer | - |
| meshes in the file | 920 | 1205 (with arena 1 about 1610) | none known; only what is shown is drawn | test |
| models + pictures | 13.2 | 17.4 | memory: sym-rooms | sym-rooms |
| triangles | 1163 | 1290 | none known | test |
| rooms, in blocks of 20 models | 9 | 11: numbers to 219 | **200** in `HctpWorldVisibility` (0 to 199) and in the `behind` line (`room_data.cpp`) | hctp-core, small |
| objects | 115 | **177** | **140 in our converter** (`build_world.py` `MAX_OBJ`). HCTP's set uses numbers for 160; the highest seen in a game is 140. The game's own list is noted as 400 | sym-rooms, then a test |
| first motion key per room | 9 of 10 | 11 | **10** in `sym_tables.OBJ_ACT`, 12700 to 13800. The next hundred, 13900, is taken by SYM's own acts (blown away, climbs), so the eleventh room needs another free run | sym-rooms |
| the set's arena.pac | 16.3 | about 19 (e) | **17.8** in the converters, 22.0 in the game's `kArenaFileMax` | sym-rooms |
| the made arena file, arena 1 | 17.9 | about 20.6 (e) | **20.97** (`access_stage.cpp` `kFileMax`): just fits. 21.5 has held in play one on one, 27 crashed | hctp-doors |
| lines of the model table 50001 | 369 | **406 or more** | **399**: over in the fullest arena. Lines without letters could be left out, if the game takes a model without one | hctp-doors |
| free memory asked before the load | 80 | about 85 (e) | `kFullNeeds`, still a guess | sym-rooms measures |
| effects | 580 KB | not counted | 793 KB | sym-rooms counts |

(e) = my estimate from today's packing, not made.

No new load on the way, no second stage, no change to the train. If the memory for eleven is short, the match should take the nine, not one room alone: a step between that isn't there today.
The winter pair can't go in as well: with it 231 models, more than are free. It would be a second set of eleven, 134 and 136 in the places of 122 and 124, and the match takes one or the other, as SYM does.
Plaza B on top is 20 models more (213): it doesn't fit either beside all eleven.

### 4.3 Changing the set at the train (SYM's own technique)

The train is the right place for a cut: it is the only way between the nine and the other two, and SYM hides its load behind the same camera trip. But SYM throws the **whole** old place away and builds
a new one. Ours must keep the ring as it was left. What it would need:

* **hctp-doors:** a load in the middle of a match, which 2011 never does. The models one by one into the stage, but the stage's draw lists are made once as it is built and what comes later is in none of them, so it isn't drawn
  (`BACKSTAGE_ACCESS.md`, BA23): that has to be redone while the match runs. The pictures, the rooms' collision (place 5), the object package (slot 2), its motion bank and effect slot 3 thrown out and read again. The same on the way back.
* **hctp-core:** `RoomLoad` once more with other rooms, while the match keeps its men; the state of the nine kept or made anew.
* **me:** the train waits in the black until the load has come, and its state over the change.
* one more made file per arena (the two rooms alone), and an agreed step for online.

It saves about 4 MB of loaded models and pictures against 4.2. That is a lot of risk for little. Only if the eleven don't fit in memory.

## 5. Proposed order

1. sym-rooms: 4.1 on exe_m22, no code. It answers whether the train works out of a ring match, and gives the memory at that size.
2. sym-rooms: count the eleven with `test/world_count.py` (objects, effects, keys), then a trial set with the three converter limits raised.
3. hctp-doors: the 399 lines; eleven, nine or one by the memory. hctp-core: 200 to 220 models.
4. The user, by way of Main: Plaza B from the ring (SYM: never), and snow (SYM: never in an exhibition match from the ring).

## Not settled

* Whether 2011 takes object numbers above 1159: no game has shown it.
* Whether a season script starts a match in Plaza B; which calendar months the snow is.
* That health and marks are kept is read from what `SetAny` doesn't do, not seen in play.
