# SYM backstage: the audit

One row for everything SYM's code and data have in stages 20-38, made from its object, wall, act and text tables.
The SYM column was read, not seen in a running game, so it is "potential" until tested.

* **Section:** W = re_sym_world.md, H = re_sym_vs_hctp.md, M = re_sym_rooms.md (with the room).
* **Owner:** the kind of work: code (game side), rooms (converter), sound.  The SYM main chat puts names to them.
* **Port:** done / differs / missing, with a few words.  Empty = not answered yet.
* Distances are SYM units (10 cm), -y is up; 60 updates a second in the program's counts, 50 on the PAL disc.

## Everywhere

| id | what | SYM | section | owner | port |
|---|---|---|---|---|---|
| ALL-01 | Matches that go backstage | rule byte per match type | W 3.3 | code | |
| ALL-02 | Start places | middle per room, ring layout round it | W 3.1-3.2 | code | |
| ALL-03 | Hit test | one test, no masks: running, in the air or striking; a COM only whipped or striking | H 1.1 | code | |
| ALL-04 | Man who strikes an object | gets its reaction himself, unlike HCTP | H 1.1 | code | |
| ALL-05 | Object rest time | 60 updates | H 1.1 | code | |
| ALL-06 | Immune after a hit | until his act clears it | H 1.1 | code | |
| ALL-07 | Hit in the air | (660, 1) in place of the object's act | H 1.1 | code | |
| ALL-08 | Record interpreter | types 0-70 from 50103, places from 10000 | H 1.2 | code | |
| ALL-09 | Links | a hit switches other records on; delay, chance, off | H 1.2 | code | |
| ALL-10 | Things that break | replacement model, motion, fade | H 1.2 | rooms | |
| ALL-11 | Climbing by running | codes 0xFE 0xFD 0xFB 0xFC | H 3.2 | code | |
| ALL-12 | Whipped into a plain wall | 0xED: act 664, damage 7/7/2/2 | H 3.2, 4.2 | code | |
| ALL-13 | Own run into a plain wall | stops, (50, 2) | H 3.2 | code | |
| ALL-14 | Falling | 660, 0.09 per update; over 25: act 676, damage = his last attack's, stun 95 | H 4 | code | |
| ALL-15 | Damage | key 86 in the motion only | H 4 | code | |
| ALL-16 | Hammer throw into a wall | 1658 for both; damage = thrower's last attack, mostly 0 | H 1.5 | code | |
| ALL-17 | Fire extinguisher | weapon 13, spray updates 21-69, act 341 | H 1.7 | code | |
| ALL-18 | Pick-up spots | stance, empty hands, button | H 1.7 | code | |
| ALL-19 | Coloured mist | with the spit moves | H 1.7 | code | |
| ALL-20 | Sweat | 15 updates after damage | H 1.2 | rooms | |
| ALL-21 | Gates: who and when | after 300 updates, walking or stance, button | W 2.2 | code | |
| ALL-22 | Gate scenes | exit acts 15903-15919, camera | W 2.4-2.5 | code | |
| ALL-23 | Arrival | places and turn at the arrival gate | W 2.7 | code | |
| ALL-24 | COM and gates | uses them by its own pad | W 2.2 | code | |
| ALL-25 | COM way finding | areas and way functions in 23 25 26 27 29 | H 2 | code | |
| ALL-26 | Light areas | 50003 on the men, matches only | H 6 | rooms | |
| ALL-27 | Fixed cameras | 50005 during marked acts | H 6 | code | |
| ALL-28 | Free camera point | 50004 | H 6 | code | |
| ALL-29 | Posts | 50006 | H 6 | rooms | |
| ALL-30 | Fog and clear colour | 60100 | H 6 | rooms | |
| ALL-31 | Weapon and prop letters | 50000: gravity, many men, story, unlock | W 4 | rooms | |
| ALL-32 | Step sounds | by floor byte 1, snow, stairs | H 3.1 | sound | |

## 33 Locker Room

| id | what | SYM | section | owner | port |
|---|---|---|---|---|---|
| 33-01 | Lockers 280, 281 | 1661 / 1662 / 1663; damage = his own last attack's | M 33 | code | |
| 33-02 | TV 282 | 340, falls, glass | M 33 | code | |
| 33-03 | Locker 385 | 341, 384 falls out | M 33 | code | |
| 33-04 | Locker 389 | 380, 388 falls out | M 33 | code | |
| 33-05 | Locker 390 | 319, 387 falls out, weapon 4 | M 33 | code | |
| 33-06 | Bench | climb 0xFD, 10.3 high | M 33 | code | |
| 33-07 | Weapons | 5 13 150 | M 33 | rooms | |
| 33-08 | Bed | 175 | M 33 | sound | |

## 20 Corridor

| id | what | SYM | section | owner | port |
|---|---|---|---|---|---|
| 20-01 | Stall 253 | whipped only, 340, goods fall | M 20 | code | |
| 20-02 | Stall 395 | whipped only, 340, cloud, sound 94 | M 20 | code | |
| 20-03 | Take the thing 219 | weapon 66, act 15475 | M 20 | code | |
| 20-04 | Climb stalls and counter | 0xFB | M 20 | code | |
| 20-05 | Drop off the counter | 660 | M 20 | code | |
| 20-06 | Onlookers | 7, acts 10700-10760 | M 20 | rooms | |
| 20-07 | Weapons | 67 68 97-99 159-161, some locked | M 20 | rooms | |
| 20-08 | Bed | 173 | M 20 | sound | |

## 32 VIP Room

| id | what | SYM | section | owner | port |
|---|---|---|---|---|---|
| 32-01 | Furniture | 163 164 165 165 | M 32 | rooms | |
| 32-02 | Weapons | 4 150 | M 32 | rooms | |
| 32-03 | Fog | 60..800 | M 32 | rooms | |
| 32-04 | Bed | 175 | M 32 | sound | |

## 28 Outside Corridor

| id | what | SYM | section | owner | port |
|---|---|---|---|---|---|
| 28-01 | Object 243 | 340, falls apart, dust | M 28 | code | |
| 28-02 | Door 244 | 319, gives way | M 28 | code | |
| 28-03 | Shelf 245 / 246 | 340, weapon 148 | M 28 | code | |
| 28-04 | Windows 247-249 | 340, glass | M 28 | code | |
| 28-05 | Cart 295 | 340, box 297, weapon 13 | M 28 | code | |
| 28-06 | Cart 296 | 380, boxes 294 | M 28 | code | |
| 28-07 | Cart 299 | 319, one of three by chance | M 28 | code | |
| 28-08 | Weapon | 5 | M 28 | rooms | |
| 28-09 | Sound | no bed | M 28 | sound | |

## 22 / 34 Plaza and Winter Plaza

| id | what | SYM | section | owner | port |
|---|---|---|---|---|---|
| 22-01 | Traffic | four lanes, pushes, no damage | M 22 | code | |
| 22-02 | Braking | for a man in front | M 22 | code | |
| 22-03 | Newspapers | five, 22 only | M 22 | rooms | |
| 22-04 | Steam | 217 218 | M 22 | rooms | |
| 22-05 | Snow, foot prints | 34 | M Snow | rooms | |
| 22-06 | Snowballs | five places, weapon 95, 330 / 380 | M Snow | code | |
| 22-07 | Weapons | 22: 8 9 13 148; 34: 7 8 102 | M 22 | rooms | |
| 22-08 | Sounds | 173 + 185 186 192 | M 22 | sound | |

## 24 / 36 Times Square and in winter

| id | what | SYM | section | owner | port |
|---|---|---|---|---|---|
| 24-01 | Traffic | six lanes | M 24 | code | |
| 24-02 | Newspapers, steam | 24: both; 36: steam | M 24 | rooms | |
| 24-03 | Snow and snowballs | 36: three places | M Snow | code | |
| 24-04 | Weapons | 24: 8 9 10; 36: 8 9 | M 24 | rooms | |
| 24-05 | Sounds | as Plaza | M 24 | sound | |

## 27 Stock Room

| id | what | SYM | section | owner | port |
|---|---|---|---|---|---|
| 27-01 | Alarm box 257 | 3381; sprinklers, alarm, shutter | M 27 | code | |
| 27-02 | Shutter 255 | closes, waits for a man, 301 updates, opens | M 27 | code | |
| 27-03 | Alarm light and sound 259 | red light, 195 | M 27 | code | |
| 27-04 | Sprinklers | 254 258, sound 194 | M 27 | rooms | |
| 27-05 | Electric box 392 | 341, flashes, sets all off after 35 | M 27 | code | |
| 27-06 | Extinguisher box 229 | 340, weapon 13 | M 27 | code | |
| 27-07 | Steam 213 214 | off while the shutter runs | M 27 | rooms | |
| 27-08 | Weapons | 4 149 | M 27 | rooms | |
| 27-09 | Bed | none | M 27 | sound | |

## 29 Boiler Room

| id | what | SYM | section | owner | port |
|---|---|---|---|---|---|
| 29-01 | Boiler doors 220 222 224 | 678 (12/9/3/1), then the area keeps hurting | M 29 | code | |
| 29-02 | Jets 215 216 | 340-342 by chance, 120 on / 120 off | M 29 | code | |
| 29-03 | Extinguisher box 229 | 340, weapon 13 | M 29 | code | |
| 29-04 | Rails | climb; whipped 679 over the rail | M 29 | code | |
| 29-05 | Ladder | 263 up, 282 down, one man | M 29 | code | |
| 29-06 | Drop into the pit | 660 by place | H 4 | code | |
| 29-07 | Weapons | 4 4 7 149 | M 29 | rooms | |
| 29-08 | Sounds | 178 + 115 every 900 | M 29 | sound | |

## 26 Parking

| id | what | SYM | section | owner | port |
|---|---|---|---|---|---|
| 26-01 | Parked cars 100 102 103 | dent when a man is hurt on them | M 26 | code | |
| 26-02 | Climb on those cars | 0xFE | M 26 | code | |
| 26-03 | Cars 264-266 | three hits 340, the fourth explodes, 678 (12/9/3/1); repeats | M 26 | code | |
| 26-04 | Bins 267 272 273 | 1657 1658 1659 | M 26 | code | |
| 26-05 | Tall things 288 289 | 340, fall | M 26 | code | |
| 26-06 | Weapons | 8 9 13 148 | M 26 | rooms | |
| 26-07 | Sounds | 173 + 186 every 3600 | M 26 | sound | |

## 25 The World

| id | what | SYM | section | owner | port |
|---|---|---|---|---|---|
| 25-01 | Barriers | 341, not solid | M 25 | code | |
| 25-02 | Hanging thing 275 | 340, falls | M 25 | code | |
| 25-03 | Set piece 292 | 330, breaks down | M 25 | code | |
| 25-04 | Sheet 293 and glass 309 312 | 341 | M 25 | code | |
| 25-05 | Stage front | climb 0xFE, 12 high | M 25 | code | |
| 25-06 | Crowd | 25 onlookers | M 25 | rooms | |
| 25-07 | Weapons | 4 7 8 9 13 | M 25 | rooms | |
| 25-08 | Sounds | 175 + 197 every 2400 | M 25 | sound | |

## 23 Station

| id | what | SYM | section | owner | port |
|---|---|---|---|---|---|
| 23-01 | Train: timetable | arrives, doors, waits 600, leaves; **men aboard** hidden from update 60, never the train | W 2.6 | code | |
| 23-02 | Train: speed | `CObjMove` numbers | M 23 | code | |
| 23-03 | Train: change of room | man inside, to 24 or 36 | W 2.6 | code | |
| 23-04 | Train: arrival into Station | men carried in | W 2.6 | code | |
| 23-05 | Train: brakes for a man | watched area | M 23 | code | |
| 23-06 | Train windows | 341, break | M 23 | code | |
| 23-07 | Ticket barrier 268 250 | 319, breaks | M 23 | code | |
| 23-08 | Climb out of the track | 0xFD | M 23 | code | |
| 23-09 | Weapons | 8 13 149 | M 23 | rooms | |
| 23-10 | Sounds | 180; 188 189 191 | M 23 | sound | |

## 38 Plaza B

| id | what | SYM | section | owner | port |
|---|---|---|---|---|---|
| 38-01 | Bike | weapon 44, acts 1900-1909, top 2, wheel steering, spin that hits | H 7 | code | |
| 38-02 | Cars 101 103 | acts 1910-1917, top 1; a COM gets off at once | H 7 | code | |
| 38-03 | Two men at most, no gate |  | W 1 | code | |
| 38-04 | Weapons | 8 9 13 148 | M 38 | rooms | |
| 38-05 | Sounds | as Plaza | M 38 | sound | |

## Scene sets 30, 31, 35, 37 (optional)

| id | what | SYM | section | owner | port |
|---|---|---|---|---|---|
| SET-01 | Hit objects | 35: the same nine as The World; 30, 31 none | M sets | rooms | |
| SET-02 | Lens flare | 37 only, story | M sets | rooms | |
| SET-03 | Beds | 175 in 30 31 37 | M sets | sound | |

## Not decoded

* Wall word byte 2; letters h and g of 50001; the exact use of 50004.
* The wind of the snow; the way points of the COM functions beyond their outline.
* What objects 243, 275, 288 / 289 and 292 show; names of most weapon numbers.
* Whether act 285 (hard landing) is ever used.
