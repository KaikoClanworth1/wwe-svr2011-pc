# HCTP backstage - test status (test lead: hctp-baseline)

CORRECTION, 27 Dec 16:55: the kit's switch "computer plays both" was dropped in every scripted trip row so far. In tm19_bc17, tm20_bc22*, tm21_bc23*, tm22_b8h and tm22_bc26b person 0 was a player nobody played; only his opponent was the computer. The rows below are reworded. Whole matches started in a room (nb120, nb122, cc120, cc30b) are right: their logs say "person 0 - the CPU". Cured in the kit (ba.ps1).


NOTE, 29 Dec (core): in HCTP's rooms 30-36 a computer man who had chosen to fetch a weapon, whip, break up a cover or go for the boxes stood still instead, in every build with 2c5ff24e (25 Dec) up to m29. Results below that count what computer men do there do not hold and are to be played again (m31 cures the standing still; taking a weapon waits for m32). Rows with players only, the ring and SYM's rooms are not touched.

## Build m34 (main 3dca3f2f, exe_m34, SHA-256 d5f7e842...), 29 Dec: FIT (core), 08:06

| On m34 | Run | Result |
|---|---|---|
| Start check (core) | start check runs | PASS: menus, ring, room 30, SYM's Station with highlights; both rooms without the test switch. |
| Winner's scene after a room match (core, with test aid) | m34_vic30 | FAIL: banner, 22 s of replays, then 2011's scene 7014, but winner and loser stand in the black outside the room and 8 too low. Potential fix dd5fb26d, not built. |
| Slobber Knocker ANYWHERE, row 1 (core, exe_m34s = d662a63f) | row 1 | FAIL: room 35 plays to its gate, room 33 never loads; the men fight about 1000 outside the room. Potential fix b7a6fd8d, second try today. |
| Computer's reversals, the set's own chances (mods_trial_m12), scripted player | tm34_comrev0, tm34_comrev3 | NO VERDICT: only 3 rolls on Easy and 5 on SmackDown! (40 each wanted), all eight by the rule; no crash. Repeated with two computer men. |
| Computer's reversals, two computer men, room 30, mods_trial_m12 | tm34_rc0 (Easy), tm34_rc3 (SmackDown!) | Easy PASS (core): 88 rolls, none breaks the rule; 11 presses, 6 reversals, 5 blows that missed. SmackDown!: 37 rolls, none breaks the rule; 16 presses, 9 yes, 1 no (in a strike of his own), 6 without an answer; core's verdict open. |
| Referee's slide in the ring (Extras, rows 68, 69) | Extras' runs, picture referee_slide_m34.jpg | PASS: 9 of 9 slides with the count, 4 of 4 when the pin ends first. Flaw: he pushes the two men about 5 units when he slides in close (potential fix 54b8b151, m35). |
| Slobber Knocker ANYWHERE, row 1, second try (core, b7a6fd8d) | row 1 | FAIL both ways, no crash: men about 1200 outside the room; the match starts over, or the next room is not loaded. Third version 826b240f under test. |

## Build m33 (main 5cd5ffbc, exe_m33, SHA-256 e40a248f...), 29 Dec: FIT (core), 06:16

| On m33 | Run | Result |
|---|---|---|
| Start check (core) | m33_where, m33_ring, m33_start30, m33_sym123 | PASS, one run each: menus and Universe; Edge v Kane at the ring to the end menu, 60 fps; room 30 with mods_b55 (median 60, lowest 53.8) and SYM's Station with mods_13 (median 60, lowest 55) to the end, highlights played from the history. The Station game was closed at the very end by core's memory guard (7.8 GB free). |
| Point 12, boxes broken late, then the highlights (core) | 20261229-061103_m33_late30 | NO VERDICT: the boxes never broke, five whips missed them. |
| B at a run (core) | 20261229-061550_ctest | NO VERDICT: B came in a running strike (3381). |
| C1, HCTP room 30 between two games on one PC (Online) | 20261229-064411_net33_C1 | PASS: same room, arena file and walls (239 of 475) in both, in step from clock 60 to the end, no check differed, no crash; the pair 3.48 GB private. The first try (20261229-062740_net33_C1) is NOT JUDGED: both games ran from one folder and the host never got the room's file (potential fix c2454d2c, for m35, not played). First match between two games in an HCTP room ever. |
| S1, SYM BACKSTAGE between two games (Online) | 20261229-065421_net33_S1 | PASS: same room and file, 953 walls in both, in step, same loser, no crash; pair 3.44 GB. |
| OA10, ordinary ring match, only the host has the rooms (Online) | 20261229-070339_net33_OA10 | PASS: in step at clocks 600 to 2300, same loser, no word of rooms in the match, no crash; pair 3.52 GB. |
| OA1, ring match with the way backstage, two games (Online) | 20261229-071120_net33_OA1 | FAIL: the way never opened on either side; in step otherwise, same loser, no crash. Both made the access ready only about 10 s after the match's end. Cause open. |

Package for online: E:/SvR2011 Work/hctp/lan_m33/set, 11 entries with match.txt, from mods_b55 and mods_13. NOT the release form (21 entries).

On m32, besides the table below: announce tables of the arena mods (Mod Maker): the arena's own table PASS with a rough model (tm32_at_own_k24); moving them (tm32_at_moved) and leaving them out (tm32_at_off1) FAIL; four more rows NOT RUN. The standing computer man in the Plaza: NOT RUN a second time (both men in one hold for over 60 s, script cured since).
On m29 (sym-rooms): throws in rooms 125 and 123 (NB61) PASS; three-man match from the card PASS.

## Builds m29 and m30, 29 Dec (core's start checks)

- m29 (main 033ab753, exe_m29, SHA-256 2b0effd6...): FIT, with mods_b54. Seen: menus, ring, B at a run slides into the pin 3 of 3, highlights in HCTP's world and SYM's city, throws in sym129, sym123, sym125. Open: F21's kick-out, angle, tag, outside, no-covers match, LAN, replay.
- m30 (main 8e3cb1b9, exe_m30, SHA-256 086fc65d...): NOT FIT. No crash, but a computer man in HCTP's rooms creeps to what he chose (about 0.03 an update) and takes no weapon. No rows on it.
- m32 (main 1f1edbb0, exe_m32, SHA-256 981e9950...): FIT (core). The computer man in room 30 takes his weapon again: 2 of 2 in a free two-minute match, once when made to fetch. Rows with an armed computer man of HCTP's rooms can be played on it.

| On m32 | Run | Result |
|---|---|---|
| Point 10, a man with the table is knocked back (sym-rooms, room 128) | m32_glasstable | HALF, aid (opponent held), the player's man: he drops the table before act 12516, both times. Way over the act: 17.1 into a pane, 17.2 into a stack that is no pane, 12.0 without a weapon; the user's m25 log 29.7. The last 5 are pushes as he lets go, the falling table (sym-rooms, from the log). A computer man's own swing at a pane, the run into it and a man put through the table: NOT ASKED. |
| Player referee, tag match (Extras): 43 weapon foul, 44 blow at the referee | tm32 | PASS, one run each: first foul let run out, second called, match over by disqualification; names right in DISQUALIFY and KICK OUT. |
| 47 tap in a normal match, 42 tap called by the player referee (Extras) | tm32 | PASS, forced state (all body parts at 0): the holder's right stick held fully, 5.8 s and 7.8 s; 2 of 8 holds ended in a tap. A tap the referee ignores: NOT SEEN. |
| 46 run-in sent out by the referee (Extras) | tm32 | NOT REACHABLE by the game's rules (Extras, read in the code): ONE ON ONE with a referee has the ally's run-in off and locked, TAG TEAM is full with 5 people. Sending the tag partner out (45) passed. |
| 2K24 crowd_s, Cena's entrance and the walk ring to stage | 20261229-050559, 051123 (stock 051411) | PASS: his film on the big screen and the small ones; hall darker, still a violet tint; floor rises from z 97 to -18.0 at z 235 as in stock. OPEN: at z 320 a red-brown surface covers the view; dark crowd in the entrance. |
| 2K24 seth_d, entrance | 20261229-050825 | PASS: bright line and bluish patch gone; a faint seam only when enlarged. |
| The standing computer man in the Plaza, NORMAL | tm32_plazawalkcard | NOT RUN (script); to be repeated. |

- m31 (main 6bdf0761, exe_m31, SHA-256 11f81dc1...): FIT. Computer men in HCTP's rooms walk at a normal pace to what they chose (rooms 30 and 35; longest stand 2.1 s) but pick up no weapon in room 30, 0 times (cure with Main for m32); in room 35 that is HCTP's own rule, its computer men don't go for weapons there; SYM's station: 4 pick-ups. No rows on it that need a computer man of HCTP's rooms with a weapon.

| On m31 | Run | Result |
|---|---|---|
| SYM PLAZA (CARS) picked on the match card by pad, trip and back (sym-rooms, mods_13) | tm31_plazaarmedcard | PASS. First way in by the test's GO (aid), second by his own Y at the ramp's top; Y back at the kerb twice; legs move whenever the body does in the armed run. NOT RUN: bike, out of the ring on foot, the armed walk's nine-room file. |
| The free computer man in Plaza B, DIFFICULTY 0 | the same | OPEN: 14 halts, about 60 of 140 s, longest 9.6 s. Cause unknown; row at NORMAL with a ring part follows. |
| Special referee ONE ON ONE: false submission by Y (Extras) | tm31, 03:07 | PASS, one run: submissions count, the call 3 ms after the player's press. |
| Tap in a normal match, row 47 (Extras) | tm31 | NO VERDICT: eight holds on a badly hurt man, nobody tapped. |
| 2K24 asuka_b, entrance | 20261229-031140 | PASS. |
| 2K24 seth_c, entrance | 20261229-031406 | Jacket good; a thin light line across the upper chest where head and body meet. |
| 2K24 crowd_q, Cena's entrance | 20261229-030919 | FAIL: big screen blank though the film runs; dot pattern on the side panels; violet stands, dark crowd. |
| 2K24 crowd_q, barricade walk and access | 20261229-032628, stock 032927, access 031703 | PASS: he stops at 56 to 57 (stock 63 to 64); the backstage choice is accepted. Trip NOT RUN, height on the stage not measured. |

## Build m28 (main a419c690, exe_m28, SHA-256 98d6c887...), 28 Dec: FIT TO PLAY, the user's build with mods_b54 (core)

All ends forced (scripted loss), hidden, 0 critical errors, no failed allocation. m26 crashed in an HCTP room and is deleted, m27 replaced by m28.

| Check | Run | Result |
|---|---|---|
| HCTP's world, clip in MATCH HIGHLIGHTS | m28_start30 (second run) | PASS, 59.7 fps. The first run had 56.6 fps with stalls from the menus on, not repeated |
| SYM's city, clip in MATCH HIGHLIGHTS | m28_symend | PASS, 59.2 fps |
| Ring match, highlights, victory scene | m28_ring | PASS, 59.5 fps |
| U18, scene 6702 after SYM WINTER | tm28_vic6702 | PASS (m25 crashes). One on one; the user's kind of match: next line |
| Menus; from the ring through rooms 30, 31, 32 and back | on m27 | PASS; the doors taken by the test aid only |
| SYM Plaza B (138), its own match, set mods_13_138x (by sym-rooms) | m28_place138 | PASS: starts right, no crash, median 60 fps, lowest 58.8, three vehicles driven. NOT RUN: the near end of the road (z -245 to 72), not reached in time |
| SPECIAL REFEREE TAG TEAM with SYM WINTER, player 1 referees (arena 1, all others CPU, end forced) | 20261228-225224_tm28_vicref | NO CRASH after the match, 90 s watched at 60 fps. Not proof for point 18: another victory scene than 6702 played. NOT RUN: results and menus after it. |
| U5, HCTP half: a room reached from the ring by the real doors (set mods_b55; quiet COM and the first way in are aids) | 20261228-210236_tm28_u5h_2 | PASS 10 of 10: can taken, swung, thrown, button, ladder, four doors, Y back to the ring; median 60 fps. armed_walk.ymb and stances.ymb load without a warning. |
| Point 7: room 30's metal floor with the camera moving, 14 pictures each | 20261229-004837_tm28_plate (b55), tm28b54_plate (b54) | PASS with mods_b55: mean brightness 105 to 112. With mods_b54 it jumps between 82 and 138: the user's flicker. |
| Point 9: the legs of a man running with the bat, six passes each | on exe_m29: 20261229-012900_tm29_aw200 (b55), tm29b54_aw200 (b54) | LOOKS RIGHT with mods_b55. No proof of the cure: b54's still pictures look normal too, the user's fault was not reproduced. Chair, barrel, locker door NOT RUN. From the two files (hctp-weapons, read back frame by frame, not from play): b54's run with the bat (20413 x 100) holds the feet still for 5 of 31 frames and jumps 6.5 units at the loop's start; b55 has no still frame, largest step 1.1. The same for every type. Whether that is what the user saw: open until they look. |
| Trip from the ring to SYM PLAZA (CARS), set mods_13 (by sym-rooms) | tm28_plaza, tm28_plazakerb | PASS: arrival, the whole road from z 68 to -584, bike and both cars taken, driven and left, 40 s at the ring afterwards, no crash. Back by Y at the kerb: PASS in the second run (in the first the script pressed beside the spot). |
| Referee: KICK OUT (row 45, by Extras) | tm28_45kick | PASS, one run. FAULT: the prompt lacks the name. |
| Referee: CALL A FALSE SUBMISSION (row 41, by Extras) | 20261228-215232_tm28_41falsetap | PASS in the tag match, one run. In ONE ON ONE the call is not offered. |
| Referee: a real tap (42), DISQUALIFY after a weapon (43) and after a hit on the referee (44), run-in (46), tap in a normal match (47), by Extras | tm28_42tap and others | NO VERDICT for 42 (seven runs, nobody tapped) and 43 (two, the chair missed); 44, 46, 47 NOT RUN. |
| Running slides into a pin (point 21) | 20261228-222311_ctest, 20261228-223210_ctest, -223443_ctest, -224148_ctest | FAIL: the dive picks the man up (act 1101). Standing over him: stick +1 is the same pick-up, -1 a leg grab, button B the cover with the count to three. |

Open, cures written for the next build (potential): MATCH HIGHLIGHTS shows only 28 objects as they were (7d3484a2); a weapon thrown off a height falls twice, point 13 (b5c55f4c, e4493f0d). Unseen: a replay during a match with the objects' history. Point 9 needs mods_b55.

## Build m25 (main c32929fd, exe_m25), 28 Dec
The user's play build since the morning. Hidden runs below by the test lead; the user's own points: E:\SvR2011 Work\play\feedback_1228\FEEDBACK.md.

| Row | Run | Result |
|---|---|---|
| Stock arena: seating areas and people | tm25_k24_women_ent | PASS: "crowd areas: 102 lines, 10646 people", nothing left out. |
| The user's point 5, nothing reacts in a room reached from the ring | (the user's log, read) | CAUSE, by hctp-doors: the room's own code ran only with SVR2011_TEST_BACKSTAGE_ROOM=1; the play start file lacked it, every hidden trip row had it. Cure in m26, its rows run WITHOUT the switch. |
| HCTP way from an ordinary ring match, that switch SET, quiet opponent (aid), real pad | tm25_b5u | PASS: 50 objects shown, trash can picked up, swung, thrown, hits; back to the ring, second trip, RESTART and a trip after it. Proves the awake room, not the user's case. |
| The same as special referee match with every SYM room installed | tm25_b5v | NOT RUN: the script never left a menu. |
| 2K24's Alexa Bliss, entrance (file of 17:39) | tm25_k24_alexa_ent | Looks right: jacket over one top, face, hair, boots. The file the user played was an older one, not looked at. |
| 2K24's Asuka, entrance (file of 17:36) | tm25_k24_women_ent | FAIL: mask and hair right; the robe's fur drawn as solid grey cards, hem and sleeves pulled into points. |
| 2K24's Seth, entrance (file of 17:41) | tm25_k24_s25_ent | Loads, plays to the ring, face and hair good. FAIL: the coat's feathers are solid black cards. |
| BEFORE of the user's crash (point 18): arena 3, SYM WINTER chosen, victory scene 6702 | tm25_vic6702 | CRASH, the same address and registers as in the user's log, 0.5 s after "objects of the room are freed (slot 1 is filled)". Scene forced by a private test superstar, end forced, one on one. Undertaker's attire 2 alone gives 6103, no crash. PASS on m28. |
| 2K24's Asuka, entrance (file of 17:49) | tm25_k24_asuka2_ent | FAIL, better: the shape is whole; the fur still solid tiles, wide sleeves stiff, pattern blurred. |
| 2K24's Cena with the mouth cure | tm25_k24_cena_h | PASS by picture. |
| 2K24's arena k24_arena_crowd_o | match and entrance | Match GOOD: full stands, red. Entrance FAIL: big screen blank, violet light, crowd nearly black, the legs in the stage. Cure in crowd_q, not played. |
| 2K24's asuka_b and seth_c, entrances | tm25_k24_asuka_b_ent, _sethc_ent | NOT RUN: closed by the memory guard before the entrance. |

## Build m24 (main bbbd3db3, exe_m24, SHA-256 3e3e49d5...), 28 Dec
Start check by core PASS (menus, Universe, ring match, room 30): fit for TESTS. Not judged fit to play; the user's build stays m9. All runs hidden.

| Row | Run | Result |
|---|---|---|
| Replay recorder: nine stock kendo sticks, no mods, end FORCED so that a replay plays | tm24_hb_s1 | PASS: 130 parts, room for 100, "the rest is not recorded", replay played, every heap block whole. FAIL on m23. Not looked at: whether the weapons past the 100th part are missing in the replay's picture. |
| The same with four weapon mods | tm24_hb_m1 | PASS: replay played, blocks whole. FAIL on m23, twice. |
| The user's Mankind against Sabu (copies), end FORCED | tm24_hb_u1 | FAIL, known: a block of 512 bytes (asked by 82258BE8) is broken 1.3 s after the match is placed. Match and replay went through, no crash. Cure planned for m25; this is its "before". |
| AID: heap 29 forced to fail from the start (SVR2011_TEST_HEAP_FAIL=29@0), stock men | tm24_hb_h1 | CRASH while the match loads: over 200 blocks came from the fallback, then sub_8269E130 ran over object FFB86000 in it. One run. An extreme case: everything of the person in the fallback. Cause not proven; again on m25. |
| A match clip saved during a match while the recorder is full (TEST) | 20261228-045107_ctest | PASS: refused in words in the log, the viewer stays open, no crash. Not checked: the message on screen, the match going on afterwards. |
| SYM: train ride there and back, then the match ends (by sym-rooms, damage slider 255 = aid) | tm24_e7citypinned, _3, _4; short tm24_e0pinned | COUNT-OUT ends the match (twice), SUBMISSION ends it (twice, called 95 and 113 s after the hold began). PIN not played: the computer never covered. Nobody lost on the ride. |
| Extras (its report): I QUIT, PICK THE FALLS, KING OF THE RING final | tm24_29kingwon and others | I QUIT PASS (answers by aid), PICK THE FALLS PASS 2-1 (falls by aid), KING final NOT PASSED: a pin stayed uncounted for 28 s after a run-in; again on m25. REMATCH not played. |
| 2K24's arena with 2011's moving crowd: kits i, k, l; match, entrance, density quarter / medium | tm24_k24_crowd_* | Load and play, no crash. k: near stands full, some far blocks still have empty lower rows. The stage's big screen stays dark, its floor hides a man's legs. Kits g, h NOT usable (g draws nobody, h crashes at load: too many areas). |
| 2K24's Cena, kits e and g, entrance | tm24_k24_cena_e_ent, _g_ent | Eyes and closed mouth good; the OPEN mouth shows black patches over the teeth. |
| Does a man stop at the 2K24 barricade | 20261228-062217_ctest, 20261228-062514_ctest | NOT RUN although the runner says PASS: he never moved, the steps ran before the match was live. |
| SYM: PIN after the train ride (by sym-rooms, momentum slider 255 = aid) | tm24_e0pinfin, tm24_e7citypinfin | PASS: short trip, seven covers, the seventh wins; whole ride, the computer covers, the referee counts, the match ends. |
| SYM: RESTART after the ride | tm24_e7cityrestart | The new match begins at the ring with all in place. Only 1.6 s seen, then the test aid sent both backstage again. |
| Frame rate, Edge v Kane, 110 s, nothing compiling, one run each | tm24_fps_m24, tm24_fps_m23, tm24_fps_m24_n | m24, m23 and m24 with 2K24's crowd kit n: 60.0 fps (the cap) in every 5-s span, no frame over 35 ms. |

Not on m24: superstars over 512 bones (2K24's Seth, Asuka, Alexa) wait for m25.

## Build m23 (main d2ed370d, exe_m23, SHA-256 c9ab7330...), 27 Dec
Fit for tests. Not for the user yet: the rows below are the first group. The user's build stays m9.
fps (core, quiet PC): menu, ring and room 30 at 60. Judge fps only in runs without state files (52 fps and hangs came from them).
All runs hidden, 0 critical.

| Row | Run | Result |
|---|---|---|
| Arrivals, HCTP, two computer men, 5 trips and back with RESTART | tm23_e9h | PASS: 10 of 10 held after 5 updates, nobody alone in act 102. The pause menu opened in the fade takes the pad, the match goes on. |
| Arrivals, SYM 120, the same | tm23_e9s_2 | PASS: 10 of 10. (tm23_e9s is void: my script waited for the wrong room.) By pad: open, sym-rooms' E rows. |
| Restart: six RESTARTs from room 30 and a REMATCH in one match | tm23_rs6 | PASS: 23 objects, 21/48, 27/64 all eight times. m22's fault (four weapons more per restart) is gone. |
| BC23: the second at ringside | tm23_bc23f | PASS: he stays at the ring for 7,200 updates and after the way back. FAIL on m22. |
| Three-man win in room 30 and 120, with REMATCH | tm23_v3h, tm23_v3s | PASS, end FORCED by the test switch: scene 7014 at ringside. |
| Three-man win by a real pin | tm23_v3p | PASS, no aid: a computer man pins player 1 in room 30, the judge counts 1-2-3, highlights, scene, menu, stage unloaded, least memory free 86 MB. A pin by player 1 was kicked out at 1. |
| The third man isn't in the scene | tm23_v3o | 2011's own: the same match without a trip doesn't show him either (other scene, 6139, in the ring). |
| Six men with the largest model files (Edge, Orton, Cena, Mysterio, Triple H, Undertaker), SYM's nine rooms loaded, 6-man tag, two trips, REMATCH, to the menu | tm23_a4w | PASS, ends forced. Six men were LOADED, but only the TWO legal men went to the room, the four partners waited at the ring, so six men in a room is NOT tested: least memory free over the whole load 61 MB (115 at the choice, 103 stage, 74 table motions, 64 room's objects). The stage's fallback memory reaches 8,519 KB, the same in both matches. fps median 60, lowest 48. Only room 120 was visited. To check: at EXIT the log chooses "one room only, 70 MB free" while the old stage is still loaded. |
| RESTART from room 30 with an ally there, twice | tm23_rsa | PASS: nobody left over, each new match starts with two men and the referee, a new run-in comes, arrivals held. |
| QUIT and a new match in a room's own match | tm23_doorquit | PASS. |
| Six men IN SYM's rooms (rule 4C), all nine rooms, train to Times Square, The World, back | tm23_e7citymem6c | sym-rooms' report, not checked by me: all six go; 445 of 512 MB at most in the ring, 439 in the rooms, least free 67 MB, no crash. |
| Ways back by pad in SYM's rooms | sym-rooms' E rows | sym-rooms' report: 10 of 10 right. |
| Pin in the ring after the way back from the train | tm23_e7citypinned2 | FAIL (sym-rooms' report): not counted, the referee stands on the stage. Potential fix 83268981, next build. |
| 2011's folding table let go of in a room | sym-rooms' E rows | FAIL (sym-rooms' report): falls through the floor. Potential fix 85bfad06, next build. |
| Six men, EXIT, a second match | tm23_xex | First match fine, least 61 MB. Second NOT RUN (my script hung in the save questions). At EXIT "one room only - 69 MB" is chosen before the old stage unloads; whether it reaches the next match is open. |
| Three-man win by a real pin, again for pictures | tm23_v3p_2 | No winner in 18 minutes (counts 2 and 1), nobody stuck. The picture is still missing. |

Not answered yet: a RESTART with a ring weapon carried into the room (tm23_rsw: the weapon was never made, its model isn't loaded in a normal match); a RESTART in a room's own match after 30, 31, 30 (tm23_door3r: my script sat on the forklift). Not covered by any script: a room weapon carried out, then RESTART.
m22, not in its table: tm22_lie = NOT ASKED (the man never lay down).

Later on m23 (28 Dec), all hidden:

| Row | Run | Result |
|---|---|---|
| Heap block broken during a match: four weapon mods | tm23_hb_m1 | FAIL, and again: broken, no crash. |
| Nine stock kendo sticks (130 parts), no mods | tm23_hb_s1 | FAIL: broken too, so the mods are not the cause. |
| Two stock kendo sticks | tm23_hb_k1 | Whole, with a replay. |
| Cause (Limit Breaking) | - | 2011's replay recorder has room for 100 weapon parts a frame and clears past it from the 401st recorded frame on. Players can reach it without mods. Cure in m24. |
| Extras' match tools, set 1 | Extras' runs | Extras' report: I QUIT crashes (sub_82219830); PICK THE FALLS and the second KING OF THE RING match gave no result. |
| Story music | - | No FAIL in the log. Nobody has heard it. |
| 2K24 arenas full, crowd, lights, first kits | tm23_k24_* | Load and play. FAULTS: far too dark, floor black; crowd: people the wrong way round and in the announce desk; lights: no coloured light seen. New kits wait for m24. |
| K24 CENA, match and entrance | tm23_k24_* | Match and entrance run (cap, shirt, theme, name plate). FAULTS: lower lip tears open, hair through the cap, skin white on the ramp. New kit waits for m24. |
| K24 SETH | crash_20261228_031347 | CRASH at load: the person's heap has no room for 225 bones (14,400 bytes). |
| Least room in one piece, big arena, 100 weapons (Limit Breaking) | bh4, bh6 | Four people 6,415 KB, six people 5,468 KB; a clip saved during the match needs 5,632 KB. No crash. That save itself is not played yet. |

## Build m22 (main 6c37cdff, SHA-256 83682fe1..., E:\SvR2011 Work\hctp\exe_m22, 27 Dec)

Start check by core PASS (menu, Universe, ring match, room 30). Not yet judged fit to play. 0 critical in all rows below.

| Row | Aid | Result |
|---|---|---|
| B3 again: the room's own code on a trip, HCTP, arena 1 (m22_b3b, played by core) | test switch, forced end | PASS: 4 weapons in the room (0 on m21), boxes knocked over, no light board of the arena in five pictures, back and to the end at the ring, 60 fps median. One frame at the arrival leaves draws out (render queue), in the black, not seen |
| B3, first try (m22_b3) | placing aid | NOT VALID: the aid pulled both men out of the room |
| B8: two and a half minutes in room 30, HCTP, arena 1 (tm22_b8h) | test switch; computer against a player nobody plays | PASS: 35 pictures in the room, 3 of them close cameras out of the open side, no light board of the arena; 0 men stuck. Arena 0 open |
| F3, first part: QUIT from room 30 (tm22_f3h) | trip by test switch, then by pad | PASS: practice ring clean, room unloaded, least memory free 90 MB. 40 draw commands left out at the arrival (render queue). A second went along again (BC23) |
| BA26: an ally runs in, then a trip (tm22_bc26b) | test switch; player 1 nobody plays | PASS for the way: no way backstage while he runs in, then three men to room 30 and back, the ally goes on towards the ring |
| B6 as a tag match (tm22_b6t_2) | test switch, forced end | PASS: the two legal men go, both partners wait on the apron unmoved for 3,000 updates, the match goes on to its end |
| F2: RESTART from room 30, then a trip (tm22_f2h_2, tm22_b5y_3) | test switch | WORKS: clean ring, first arrival again, 4 weapons, back on the stage. FAULTS: the four room weapons of before stay in the weapon tables (4 more each restart, seen twice; with doors for m23); a second who was taken along stays at the room's place (part of BC23) |
| Two real computer men in room 30 and back (tm22_two) | test switch for the trip | PASS: 19,218 updates, nobody stands longer than 6 s, both climb the cage, both walk back to the ring; 60 fps median, lowest 42.7 |
| E7: side gates 1 and 2; six-man TAG by gate 1 (tm22_e7g1, _e7g2, _e7six) | test switch | PASS; six men: two legal men go, four on the apron unmoved, 99 MB free at the least (with ONE SYM room loaded, not nine) |
| B4 by pad in room 30 on a trip (tm22_b4h_2, 52,904 updates) | trip by switch, no aid in the room, opponent on easy | PASS: cage climbed by a run, opponents follow and fight on the roof, cage wall torn down, button/shutter/cart, ladder, a can picked up, back by Y; 60 fps, 0 critical |
| B4 rest and B5 by pad (tm22_b4i, tm22_b5y_3) | AID: quiet opponent | PASS: box and can picked up, swung, thrown; boxes knocked over; back by Y with the opponent on the cage roof; second trip by Y (weapons laid out again, none new); RESTART and a trip after it. NOT RUN on a trip: roof giving way, barrel, cart, crates, man into the fence, other gates, REMATCH |
| Room 31's own match, forklift and bike by pad (tm22_veh15f, _veh15b) | AID: quiet opponent, forced end | PASS: gets on, wins sitting on it, results, REMATCH, rides again, gets off; 0 critical |
| Room 33: climbing the taxi from the front and both sides (tm22_taxi20) | AID: quiet opponent, parked | PASS: 10 climbs, stands on it 10 times; it creeps on while he is up |
| Room 34: runs with the shopping cart (tm22_cartrun, second try; the first is void, script pressed Y instead of A) | AID: quiet opponent | PASS: goes the way of the press, no steering, letting go changes nothing, slides along a wall, stops head-on; 11 of 12 runs, the twelfth began at a wall and ended there at once |
| A4, worst case: SYM's nine rooms, arena 1, six men (tm22_a4w) | test switch | RUNS: all rooms taken by itself; free memory 115 / 103 / 74 / 64 MB (64 = lowest read, not proven the lowest); stage's heap full, 6,392 KB more in the fallback memory; 0 critical. NOT SEEN: run-in, other rooms, match end |
| SYM's side gates and rides by pad (sym-rooms, tm22_e...) | trips by switch | E1 to E4, E6, E8 NOT ANSWERED. FAULT: after one way back a man stays in act 102 for good (tm22_e2c); "arrival: not held" in 4 of 8 games, in none of 29 arrivals of the HCTP and gate games. Pad stop for m23 |
| BC23: player 1's second (m22_b3b) | none for this point | FAIL: Evan Bourne, on his way up the ramp, is taken backstage and stands idle in the room. With doors |

## Build m21 (main 57b4b50f, SHA-256 4c2597a6..., E:\SvR2011 Work\hctp\exe_m21, 27 Dec)

Start check by core PASS (menus, Universe, ring match, room 30). Not yet judged fit to play: with the rooms' own code in a ring match (SVR2011_TEST_BACKSTAGE_ROOM=1, off by default) the room has no weapons. 0 critical in all rows below.

| Row | Aid | Result |
|---|---|---|
| B3: the room's own code on a trip, HCTP, arena 1 (tm21_b3h) | test switch, forced end | FAIL: 0 weapons in the room (the lookup knows only a room's own match; with core), and the arena's light board shows at the room's open side in a close camera (with doors). WORKS: room awake and asleep, about 65 s there, back on the stage, end at the ring, 60 fps median. B4 to B6 wait for the cure |
| B7: a trip there and back, HCTP (tm21_b7t) | test switch | PASS. All rooms load with the ring match: 89 models, 951 triangles; memory free 139 / 111 / 98 MB. Median 59 fps, one frame of 2.7 s at the load with other programs running |
| B7: match end backstage, scene at the ring, rematch with a trip (tm21_b7e) | test switch, forced end | PASS, 60 fps median, 92 and 97 MB free |
| B7: computer against computer in SYM's Corridor (tm21_cc120) | none | PASS, 9,896 updates, longest stand 34 |
| B7: getting on the bike, room 31 (tm21_offb_on) | quiet opponent | PASS from the east side, twice. The west side was not tried (script stood on the wrong side) |
| B2, HCTP, arena 1 | log | 160 records, 0 of them the arena's by the game's search; motions in two banks (places 29 and 62) |
| BC23: player 1's second waits at the ring, SYM's Corridor (tm21_bc23, _2, _3) | test switch | NOT RUN: the game loaded no second in three matches; doors is asked for a sure way. The first trip was clean, longest stand 8 s |
| BA26: an ally runs in, then a trip (tm21_bc26a, _bc26b) | test switch | NOT RUN: the ally came in both times, but the idle player sat in a submission until the match ended, so no trip. Next try with two computer men |
| A whole match computer against computer in room 30 (tm21_cc30b) | none | PASS. It ended by itself with a win after 20,169 updates; median 60 fps, lowest 57.2. Core read the whole log: nobody gets stuck while both are free (longest both in 20500: 113 updates); every longer stand is beside a man lying or getting up. They stayed in one corner and used no door, one game only. First try tm21_cc30 not run, a fault of the kit |

## Build m20 (exe_m20, main a7ab49f3, SHA-256 964c95fa, with mods_b53): FIT TO TEST, start check passed 27 Dec 09:13; exe_m9 stays the one to play

0 critical in every run so far. More rows follow.

| Row | How | Result |
|---|---|---|
| BC22: a computer man against a player nobody plays, room 30 after a trip, ten minutes (tm20_bc22h_2) | test switch, falls count anywhere, no aid in the room | PASS for the computer man: he fights to the end, also after 60 to 100 apart; longest stand 7 s in 611 s (m19: 573 s); 60 fps median. OPEN (doors): one of them has the goal (-50.6,-74.0) at the ring in more than half of his lines and walks to the ring-side wall for 5 to 7 s |
| BC22 with the cure switched off (tm20_bc22g) | the same, GRID_OFF, 70 s backstage | NO PROOF either way: the man who stood 67 s was player 1's second, there from the load and caught walking out by the trip (Main), so he says nothing about the grid; the two opponents stood 11 s at most in this short run |
| BC22 in SYM's Corridor (tm20_bc22s) | test switch, 610 s, player 1 nobody plays | The computer man fights on: PASS. The second at Cena's side stands at the ring-side wall most of the time, longest 82 s: FAIL, cure (he waits at the ring) in m21, row BC23. The goal at the ring was a weapon beside it; cure d4addeac in m21, not played |
| NB42: computer against computer in SYM's Corridor and Plaza, started far apart, about 15,700 updates each (tm20_nb120, _nb122) | no aid | PASS by my count (sym-rooms judges): nobody free to walk and more than 25 from the other stays within 4 for 300 updates; longest 146 and 48. Frame rate not counted, another game ran on the PC |
| BA26: the ally again (tm20_bc26a, twice) | test switch | NOT RUN: stopped before the trip, too little free memory on the PC; goes to m21 |

## Build m19 (exe_m19, main 56f8d4e5, SHA-256 ac4b9682, with mods_b53): FIT TO TEST, not yet judged fit to play, 27 Dec 08:50; exe_m9 stays the one to play

0 critical in every run. All trips below were started by a test switch, not at the gate. More rows follow.

| Row | How | Result |
|---|---|---|
| BC20: ring to room 30 and back by the match card's choice HCTP, four men, arena 1 (tm19_bc20) | test switch | PASS: no black panels, soft shadows, the dark patch is gone, room and stage whole in 24 pictures, 60 fps median (lowest 47.5) |
| BC20 with SYM's Corridor (tm19_bc20s_2) | test switch | The way PASS, four men there and back, 60 fps median. FAULT: when the camera pulls back, the floor's near edge shows with black below it (doors, sym-rooms) |
| BC17: falls count anywhere, pin in the room (tm19_bc17h) | test switch, then by pad | PASS for a pin: the computer man pins the player, 1-2-3, match end, winner's scene at the ring, results. NOT SEEN: kick-out, submission, the referee in a second match |
| BC17, a computer man against a player nobody plays (tm19_bc17) | test switch | FAULT on m19: the computer man stops about 40 s after they arrive and stands 23 from him for about 9.5 minutes; no cover came. Not seen on m20 (BC22). With two real computer men NOT RUN |
| BA26: ally's run-in, trip at 2400 (tm19_bc26a) | test switch | PASS: the ally fights all the time (on m18 he was still running in). The same FAULT as above for 14 s: the opponent stands 24 from a player who stands still |
| BC7: shadows after the trip (tm19_bc7b_2) | test switch | PASS: both men have their soft shadow in the room, as in an ordinary room 30 match (tm19_bs7a), by picture and by log (15 of 15 lines shown, there 9 of 9). m18's open row is closed with it |
| BC19: the walk up the ramp, Y at the gate, Y back | by pad, put on the floor | NOT RUN: five starts, each spoiled by the script or the start placing. The gate's cure db3ed920 is still not played |

## Build m18 (exe_m18, main d19bc41f, SHA-256 6302abb6, with mods_b53): FIT TO TEST, not yet judged fit to play, 27 Dec 06:48; exe_m9 stays the one to play

By pad and script, 0 critical in every run. "aid" = quiet opponent. Group 5 and LAN not run.

| Row | How | Result |
|---|---|---|
| Walking and running at the parked forklift (tm18_fork16) | aid | PASS: nobody walks through it. 9 of 10 ways, nearest to its middle 9.0-10.2 at the sides, 24-26 before the crate's end (HCTP 28; not judged, he ran and was off the middle line), then he slides round it; no step over 4 in 11610 updates. The tenth way (walking at the crate's end) not run |
| The wedge place beside the trailer (tm18_offf) | aid | PASS: 4 of 4 off on a free place and out 25-41; 46 times held off a wall, 46 times free again |
| On to the bike (tm18_offb_on), off it (tm18_offb) | aid | PASS 3 of 3 each. On: from the bike's middle out to the side in 8 updates, as in HCTP (re_play_rules.md 17.36), with one step of 8-11 to the middle at Y, by HCTP's code (10.2 and 17.36 [C]; nobody has seen it in a running HCTP). Climbing to riding (12946 to 12940) not judged. Off: beside the trailer and in the open |
| Sandbag from four sides, the toilet's open door from three (tm18_bagdoor) | aid | PASS: nearest 6.0-6.7, never in. Running at the bag not run |
| BA23, BA25: ring to room 30 and back, two men and four (tm18_ba9, _ba25) | access variables, test switch | PASS for the way: room whole, view never leaves it (24 pictures in a row), stage right |
| BA26: a third man (tm18_ba26a, _ba26s) | the same | The way PASS with an ally's run-in: three there and back; OPEN: the ally stood idle in the room at (130.7,-415.8) while the two fought (doors, from the log), again on m19. A scene's third man NOT SEEN; the match's end while away and the rematch are right |
| BA6: the gate by foot and Y (tm18_ba6_2) | access variables, put on the floor before the ramp | FAIL: he stops at z 288.7, the gate wants 290 (z 300, reach 10), so no Y. Cure db3ed920 in m19, not played. The way back by Y not seen |
| Black panels in room 30 after the trip | seen in BA23, BA25, BA26 | FAIL: they stand still in the room and hide the men for seconds. They are the room's light glows (model 14), drawn solid because the merged file's model letters were never read (doors); cure 99c076a2 in m19, not played |
| The men's shadow in the room after the trip | seen in BA23 | OPEN: none there, an ordinary room 30 match has one |
| A taxi's roof (tm18_taxiwalk) | aid | FAIL (found by core in this run's log): he runs into the bonnet of a standing taxi, climbs on, stands and walks on bonnet and roof (seen), but slid off again after 10 of 18 climbs. Potential fix 279115ca, for the build after m19. The script's own part, jumps off the pole, went at the opponent |
| SYM (sym-rooms): four people in nine rooms twice, walks at the parked bike and cars | aid | PASS |

## Build m17 (exe_m17, main 0cea76e8, SHA-256 9ebe8229, with mods_b53): NOT FIT TO PLAY, replaced by m18

- FAIL BA23: room 30 without floor, walls and ceiling after the trip (cure 6ff1072f, seen on m18).
- PASS BA25 (four men), BA21 twice (the match ends backstage, forced; results, rematch). BA26 not seen, BA6 not run.

## Build m16 (exe_m16, main 28fb2b30, with mods_b53): NOT FIT TO PLAY: one walks through the parked forklift (new against m15)

SHA-256 1fdfe5530cadcac54b27bbf18060468dbb9291786f99725e0a4be4c42de43581. Core's start check passed (menus, Universe, a ring match, a match in an HCTP room). For the user exe_m9 stays the one to play. 27 Dec from 01:47, 0 critical errors in every row below.

| Row | Aid | Result |
|---|---|---|
| BA9: from the ring to room 30 and back in arena 0 (tm16_ba9) | access variables, the trip started by a test switch | The way works: both men there and back, arena whole after it, 60 fps. FAULT: in the room only the objects are drawn, no floor and no walls, a strip of the arena's lights on top, the camera stays at the arena. Causes named by hctp-doors, cure 68ee756b for the next build (BA23) |
| BA21: the match ends in the room (tm16_ba21) | the same, end forced | PASS: victory scene in the whole arena, results, nothing of the room. FAULT: a third man, loaded for a run-in but not in the match, was taken along and stood still there; cure 7b0394f0 (BA26) |
| BA22: match and rematch at the ring (tm16_ba22_3) | access variables, ends forced | PASS: 184 models of the arena and 160 objects both times, the same scenery in two wide pictures. The part with arena 3 NOT RUN |
| BA1b: arena 15 with all five rooms (tm16_ba1bw) | access variables, end forced | PASS to the results |
| BA4: a match in room 30 with the access variable set (tm16_ba4) | access variable | PASS: 28274 updates to a real pin by the computer, no access line |
| Loading, last "entrances over" to "match started" | - | One room 2.4, 2.4 and 3.0 s, five rooms 2.4 s, the rematch 1.7 s (m15: 10.1, 18.2 and 14.0 s) |
| BA6: walking to the gate and pressing Y | - | NOT RUN: held by hctp-doors until the room can be seen |
| Walking and running into the parked forklift (tm16_fork16_2) | quiet opponent | FAIL, 10 of 10: from both ends, both sides and a corner he goes through its middle and comes out on the other side, once he stands inside the crate. Letting go he rests at 15.5 at the sides and 21 to 24 at the ends. No step over 4. m15's block held him; new since 79dd4195 |
| Forklift driven into the corner of trailer and black crates (tm16_offf_2) | quiet opponent | FAULT: it wedges at (57, -422) and moves less than 0.2 in 18 tries to back off or drive on. Not tried on m15 |
| Forklift, off and on again (tm16_offf, _offf_2) | quiet opponent | PASS seven times, in the open and with the trailer on the other side. Off into a wall or the trailer: NOT SEEN |
| Motorbike, off along the truck (tm16_offb) | quiet opponent | PASS: "held off a wall", he stands between bike and trailer, the bike slides 6 aside with him, he walks away and is on again; twice in the open as before |
| Six chair blows and six bare strikes at the empty forklift (tm16_ridn196) | quiet opponent | PASS: his body moves 0.0 at the end of all six chair blows, only the root follows it |
| The driven forklift against a standing or a lying man (tm16_push, tm16_stand) | - | NOT SEEN: the opponent never stood in its way. He struck the player off the lift from its side and drove it himself |

## Build m15 (exe_m15, main cd35118e, with mods_b53): FIT TO TEST, not yet judged fit to play; m16 follows with the cures below

SHA-256 7e21c2bc2c8a99d4b5fdda203e39c74f5aca0cb97826ec1fadcaf9adc7e83b2c. Core's start check passed (menus, a ring match, room 30). For the user exe_m9 stays the one to play. 26 Dec 22:15 to 27 Dec 00:01, 0 critical errors in every row below.

| Row | Aid | Result |
|---|---|---|
| BA1: ring match, arena 0 with room 30 hidden in it (tm15_ba1w) | backstage access variables, end forced (TEST_LOSE) | PASS: the room's 160 objects are there at frame 128, match end, victory scene, results; m14's crash did not come back |
| BA3: the same without the room (tm15_ba3w) | end forced | PASS, fps median 60, lowest 55.3 |
| BA1b: arena 15 with all five rooms (tm15_ba1b, tm15_ba1bw) | access variables; ba1bw end forced | PASS: loads and plays 180 s; and victory scene and results. The stage's heap is full (6111 of 6112 KB, 4355 KB more in the fallback) |
| BA2: rematch with the room (tm15_ba2) | access variables, ends forced | PASS: freed after the first match, there again in the second, both to the results. The arena's own scenery in the rematch only partly seen; the part with arena 3 NOT RUN, on m16 (BA22) |
| Loading, "entrances over" to "match started" | - | Arena 0: 2.4 s, with one room 10.1 s. Arena 15: 8.4 s, with five rooms 18.2 and 14.0 s. FAULT: the room's package is read up to three times with 3 s of waiting each; cure 3e230992 for m16 |
| BA4: match in a room with only the access variable set | access variable | NOT RUN. Walking from the ring into a room: NOT RUN on any build |
| Match ends while the WINNER rides, motorbike and forklift (tm15_veh15b, _veh15f) | end forced, quiet opponent | PASS, once each: seated under the results for 25 s, no "time limit", no "knocked off"; rematch, on, drives, off. A win by a real pin while riding: not seen |
| Motorbike, buttons in HCTP's order, standing and rolling (tm15_veh15k, _veh15km) | quiet opponent | PASS: with A held B does nothing, A let go of with B down reaches while still rolling at 1.29; RB+B only once he stands; X goes before B and Y; B alone reaches at once |
| Motorbike, B with a man (tm15_veh15k, _veh15g) | quiet opponent | PASS: a tap catches and drags on, the second B throws (2 of 2), else he is thrown after 301 updates; B held throws at once (2 of 2). In the open his place goes 20.8 at a speed of 0.65, twice (HCTP 32 x speed) |
| Motorbike, off at full speed head-on into the white car (tm15_veh13bw) | quiet opponent | PASS: off onto a free place, on again |
| Motorbike, off along the truck (tm15_veh15km) | quiet opponent | FAULT: he ends inside the trailer, unseen, at (39.9, -412.9); walks out again by himself. Cure 78669fc4 for m16 |
| Forklift, off while rolling, on again, drives (tm15_veh13fw) | quiet opponent | PASS |
| Six chair blows and six bare strikes at the empty forklift (tm15_ridn196) | quiet opponent | PASS for the place: never inside it. FAULT: one chair swing ended with the whole body going back 12.0 in one update (also in tm14_ridf196); cure c6bd16a7 for m16 |
| Driver grabbed off the forklift from behind and the front (tm15_ridg196) | computer sits still on it (RIDER=1) | PASS: behind 2 of 2 (21.2 and 22.8 away), front 0 of 2, which is HCTP's rule. m16 has a new forklift (79dd4195): its rows are played afresh there |

SYM's nine-room world on m15 (sym-rooms' report, m15f_gates9): loads and plays 7 minutes, no crash; heap 10 full with 151 KB in the fallback; six of the nine rooms not seen.

## Build m14 (exe_m14, main 77ff0962, with mods_b53): FIT TO TEST, rows still open, not yet judged fit to play

SHA-256 64b6b994a647f28cab410f948aa8c9d9c60507363975c7729bf9faaf97618531. Core's start check passed (menus, a ring match, room 30). For the user exe_m9 stays the one to play. 26 Dec, 20:00 to 21:03, 0 critical errors in every row.

| Row | Aid | Result |
|---|---|---|
| BA1: ring match, arena 0 with room 30 hidden in it (tm14_ba1) | backstage access variables | NOT PASSED. Loads now (the heap cure acts), 73 s of match at 60 fps, the arena as always. FAULTS: crash while the victory scene loads (read of C68), and none of the room's objects there during the match. Cause named by hctp-doors (own code), cure for the build after |
| BA3: the same without the room (tm14_ba3, tm14_ba3w) | none; end forced in ba3w | PASS: 180 s; and match end, victory scene, results menu, no crash |
| BA1b: arena 15 with all five rooms (tm14_ba1b) | backstage access variables | FAULT: the 89 models load, then the same read of C68, before the match. BA2 and BA4 NOT RUN, they wait for the cure |
| Motorbike: off standing, at full speed, after reversing, on again (tm14_veh13b) | quiet opponent | PASS: at speed Y counts once A is let go of, he loses 0.03 an update and rolls on with the bike; Y with A held and X+Y do nothing; X let go of: stands at once. Beside a wall: NOT SEEN |
| Forklift: off standing and while rolling (tm14_veh13f) | quiet opponent | PASS: 0.37, then 0 at once with 12684, as in HCTP. On again after the rolling one: NOT SEEN (script went to its old place) |
| Match ends while the WINNER rides, motorbike and forklift, twice each (tm14_veh12br, _veh12fr) | end forced (TEST_LOSE), quiet opponent | PASS for the end: banner, results menu, rematch, on again (m12 stood for good). FAULT, small: under the results his act runs out of time and he counts as knocked off; on the forklift he is seen to fall, on the bike not. Cure c5ffe266 for the build after |
| Driver grabbed off the forklift, from the side (tm14_ridg196, _ridf196) | computer sits still on it (RIDER=1) | PASS, 3 of 3 (11.9 to 16.2 away): 12691, 12970, no damage, the grabber free after it. From behind and the front: NOT SEEN |
| Driver struck on the forklift (tm14_ridf196) | the same | PASS: thrown chair 2 of 2, chair blow, bare strike, running strike; on again each time; the player's body never nearer than 6.7 to its middle. Corrected on 26 Dec: the chair blow did end with a jump back of 12.0 (u 4309), see m15 |
| Strikes at the forklift with nobody on it (tm14_ridn196) | quiet opponent | NOT SEEN: closed by the memory guard at the start |

## Build m13 (exe_m13, main 41dd3fe5, SHA-256 d0355da5cdc091cfbae3cba0c06ba00b977ac383a0f33833b6cf885dce7afdd0): replaced by m14, no more rows

BA3 PASS (180 s). BA1 and BA1b FAULT: crash while loading, 2011's own allocator at a completely full heap 10; cure adb79c4f is in m14.

## Build m12 (exe_m12, main 3b85a3ec, with mods_b53): FIT TO TEST, not yet judged fit to play

SHA-256 6ddbf3fc29db508f54613aa34758abce8cfa65b3d99e33aa1d735ff88ca9ef79. Core's start check passed. Known fault (core): with the comreverse lines of mods_trial_m12 the computer never reverses; cure 2adb3aa8 for the build after. For the user exe_m9 stays the one to play.

| Row | Aid | Result |
|---|---|---|
| A man's own technical rating counts for his reversal time (tm12_rat_cena, _sant, _show) | none | PASS: first window Cena (15) 26, Santino (11) 24, Big Show (12) 24, each = 18 + (technical + 1) / 2 rounded down; one shorter step per reversal, 19 yes all in time, 4 no all too early. On m11 all began at 28. 0 critical, median 60.0 |
| Chair thrown after a turn, with the stick to the side, and out of a run (tm12_thr196_back) | quiet opponent | PASS for the direction (cure fdc501af): it leaves about 18 in front of him in all three and flies his way; on m10 it left behind him. Picked up again each time. Two of the three hit: the close one (opponent 22 away) for 0, act 300, as in HCTP for a victim who has never attacked, the one out of a run for 7, act 307; the one to the side goes past him as aimed. A hit doesn't stop the chair, so it flies on over his head: HCTP's own (core) |
| Motorbike: on, off standing, RB, off at full speed, on again (tm12_veh12b, _2, veh12bs_2, _3) | quiet opponent | PASS: RB from 1.28 to 0, 0.030 less an update, never backwards; Y at 1.29 brakes to 0 in 41 updates (0.04 each), then 12947, free beside it; on again where it was left, also after it was moved |
| Rider struck on the motorbike (tm12_ridb196) | computer sits still on it (RIDER=2) | PASS: thrown chair (act 330, 0 damage), chair blow (381, 17), bare strike (306, 8), grapple (act 100): off each time, the bike stays, he gets on again after the first three. That he then sits in 12948 is only the aid (core) |
| Forklift: on, off standing, RB, on again after it moved (tm12_veh12f_2, _3, veh12fs_2) | quiet opponent | PASS: top way 0.375 an update, rolling loss 0.0125, RB 0.0186 (= HCTP's 0.05 of speed), never backwards; it stops when the crate on its forks meets the barrels |
| Forklift, off while rolling | quiet opponent | NOT SEEN (my script pressed late, it stood). HCTP: stops dead, 12084 at once (core) |
| Driver struck on the forklift (tm12_ridf196_2) | computer sits still on it (RIDER=1) | PASS: thrown chair, chair blow, bare strike: 12691, 12970, forklift stays, on again. FAULT: a grapple never reaches him (held 14 off, a grab reaches about 7), in HCTP it takes him off; potential fix in hctp/rides.cpp for m13 |
| Rematch after a ride, won on foot (tm12_veh12wr) | end forced (TEST_LOSE) | PASS: two ends, two rematches |
| Match ends while the WINNER rides (tm12_veh12br) | end forced (TEST_LOSE) | FAULT: "wins" shows, then the match stands for good, no results; potential fix in hctp/victory.cpp for m13 |
| A man's stance (tm12_stance2) | none | 1700 PASS in the pictures. 1705: switched to at u 7746, its look NOT SEEN (pinned right after; in tm12_stance3 he lost before it) |
| Locker door flat (tm12o_lk190, tm12o_thr190; mods_trial_m12, room 30) | quiet opponent, door given | PASS: no gap at the start and after three throws, picked up again each time. NOT SEEN: put down, raised floor, beside a wall |

## Build m11 (main 88e31636, SHA-256 e233e23b..., set mods_b53): FIT TO TEST (26 Dec)

Known faults: throw after a turn (cure fdc501af comes later), an armed man can still reverse (63665b9f comes later).

| Row | Aid | Result |
|---|---|---|
| Start check by core: menus, Universe, room 30, SYM Times Square | aid | PASS by core's report |
| HCTP's reversal time, John Cena, empty hands, normal opponent, four spells of 70 s: timed, steady, hammered, timed (tm11_revers) | none | PASS: 46 asked presses, 29 yes all inside the window, 17 no all outside it. Window 28 at the first reversal, 2 less with each (26, 24, 22, 20, 18), 16 from the seventh on; a hit takes one off the count. Hammering (419 presses) gave 4 reversals, steady (64) 4, timed 13 (21 presses) and 8 (18). 0 critical, median 60.0, lowest 56.4 |
| The same with Undertaker (tm11_winna) and Santino Marella (tm11_reversb) | none | FAULT, known and explained: all start at 28 like Cena, the ability has no effect (the match's record holds 20 for every rating; core). Santino's run was closed by the memory guard after 3700 updates (8.0 GB free), his windows 28, 26, 24 were read before. Cure 4d18e3ec for m12, not played |
| Whole match, room 30 (tm11_winna) | none | NOT VALID as a whole match: closed at 352 s by the memory guard (7.9 GB free, another program compiled), no crash. Until then 0 critical, median 60.0, lowest 56.6. The computer (Rey Mysterio, difficulty 1) reversed once in about 21,000 updates |
| Reversal against a special, after heavy damage, the ring for comparison | | NOT SEEN yet |
| Stance of a Diva, 1775 (tm11_stance, Melina, player 1 left alone) | quiet opponent | PASS by 14 pictures over about 7 s: feet on the floor, not sliding, arms at her sides, she brushes her hair back once a loop. 0 critical, median 60.0, lowest 58.0 |
| Stances of a man, 1700 and worn out 1705 | | NOT SEEN. The log has both (1705 from update 12316 on), but in this run the aid IDLE1 holds the opponent on his spot while he tries to run, so he runs on the spot: the aid's doing, not a fault of m11. Repeat without the aid, the worn-out man as player 1 |

## Build m10 (main c2ebe9ce, SHA-256 e41d4b62..., set mods_b53): FIT TO TEST, fit to play not judged yet (26 Dec)

One whole match and rematch played by pad, no aid. New in the set: round weapon shadows, stances.ymb.

| Row | Aid | Result |
|---|---|---|
| Start check by core: menus, Universe, room 30, SYM symcity (mods_10e), two ring matches | aid | PASS by core's report: no crash, no new error lines |
| Door 203, the real scene by pad (tm10_d203) | quiet opponent | PASS: first try, skin right in all seven pictures, 0 critical |
| The same with SVR2011_TEST_HCTP_EYE_OLD=1 (tm10_d203old) | quiet opponent | white in all seven: the cure is what helps |
| Lying can 198 on the steel plate, round shadow (tm10_lk198) | aid | a soft dark spot on the floor under it, by eye. NOT PROVEN to be the round one: 2011's own shadow (about 0.85 on m9) is drawn too. Pair with SVR2011_TEST_HCTP_BLOB_ONLY=1, mods_b53 against mods_b52c, still to play |
| Whole match and rematch, room 30, pad only (tm10_winna) | none | PASS: both to their end (309 s and 238 s, player 1 loses by pin), results, rematch, back to the menus; 0 critical, median 60.0, lowest readings 57.6, 57.6, 57.8 |
| Worn-out stance in that match | none | log: fighter 0 goes from 1700 to 1705 once in each match (updates 7854 and 13534); 1775 never used. How it LOOKS: no clear picture yet |
| Chair 196 thrown after a turn (7e570892), tm10_thr196_back | quiet opponent | FAULT, the cure does not work: the man turns (yaw 0.35 to 3.14), the chair keeps 0.35 and is let go about 18 behind him, then flies in his direction. Thrown without a turn (once at the opponent, hit, damage 0; once out of a run) it leaves right. Sent to core |
| Lying chair 196 and locker door 190 on the steel plate (tm10_lk196, lk190) | aid | lie flat; a round shadow is not to be seen by eye under either; pair with only the round shadow still to play |

## Build m9 (exe_m9, main 85de7f0f, 856f0759..58a9), set mods_b52c, 26 Dec 06:00 to 10:17: FIT TO PLAY (whole match without aid, a win by pin, throws and all eight doors passed; the open faults below are small or short)

| Row | How | Result |
|---|---|---|
| Whole match, Undertaker v Rey, room 30, then the rematch (tm9_winna) | PLAYED, no aid | PASS: lost by pin after 293 s and 253 s, end menu, exit, save question, 0 critical, frame rate median 60, lowest reading 55.8 |
| Win by player 1 by a cover, then the rematch (tm9_winaid_2) | aid (quiet opponent) | PASS: won after 499 s and 489 s, count, banner, menu; three covers got out of before. Lowest reading 50.3. Without aid: NOT SEEN |
| Chair 196, pipe 189 thrown (tm9_thr196, tm9_thr189) | aid | PASS: fly, land, taken again, three times each (on m8 they vanished) |
| Chair thrown without the stick, back to the opponent | aid | FAULT, open: leaves beside him. Potential fix 7e570892, after m9 |
| Barrel 201, can 198 thrown: standing, with the stick, out of a run | aid | PASS, own act numbers (.33), taken again. The barrel never came to rest on the cage roof, so m8's stuck case was not repeated |
| Locker door 190 thrown three times standing | aid | PASS. Out of a run (15100.5): NOT SEEN |
| Hammer 193, room 34: blow (35 on one part), throw, put down (tm9_fallb) | aid | PASS |
| Hubcap, can, extinguisher in room 34; damage of a thrown weapon (tm9_thn196) | aid / none | NOT RUN (the test scripts' fault) |
| Damage of a thrown weapon to a man who has not attacked | aid | 0, as the rule was read (re_play_rules.md 13.10) |
| TV 188 lying, in the hand; chair, can, locker door lying | aid, fixed camera | light right (hctp-effects). Locker door's height -1.42: not confirmed |
| Shadow of a lying weapon | measured on pairs of pictures | can 15 % and locker door 12 % darker floor (hctp-effects); chair: none measurable on the concrete (it lies almost flat). HCTP's round spots: the build after m9 |
| All eight doors in one walk, 30-31-34-33-34-31-30-32-30 (tm9_tour) | aid | PASS: each on the first try, the opponent came along each time, 0 critical, lowest frame rate reading 58.0 |
| Door 203, the way out of room 32 | aid | FAULT, open, short: his skin is burnt out white in the door scene. Whether older builds have it: not looked at |
| Rooms 31, 32, 33: walked in and out only. Rooms 35 and 36 | | the rest NOT RUN on m9 |
| Start script for the user, hidden check | | PASS: menu, save loaded, 0 critical, save unchanged |
| An OLDER set (mods_b49) on m9: can 198 taken, blow, put down, a grapple tried, doors 204 and 205 (tm9o_oldset) | aid | PASS: 0 critical, both doors on the first try. B: the can stays in the hand, one log line "can't throw 198: the room set has no motion 15090 for type 33"; the missing 15000 motions are named once each. So a throw's landing with an old set: NOT SEEN; no weapon was left in 15170. The blow took nothing (no hit seen), the grapple did not start: not judged. mods_b47d, mods_b49 and mods49_shadow_solid are released after this row |
| Whole match and rematch started in room 35 (fountain), pad only, set hctpfountain + hctp36 (tm9_winnaf) | none | PASS: both to their end (374 s and 340 s, player 1 loses by pin), results, rematch, back to the menus with the save question; 0 critical, median 60.0, three lowest readings 54.8, 57.6, 58.0 (exe_m10 was being built beside it, so no speed row). Seen: fight in the fountain, lid 191, ways to the street and the Parking Lot. Water close up (waterC) and room 36: NOT SEEN here |
| Door 203's white skin, cause (tm9_w203a_2, b_2, c_2): fixed camera in room 32 at the scene's own place | aid | With the scene's view scale (56) white; same place without the scale right; with the scale and 2011's own light (SVR2011_TEST_HCTP_LIGHT=0) white. So the view scale is the cause, not HCTP's light. Open: why 202, 204, 205 look right with the same scale. Cure in m10: potential fix, not played |

The mark "NONE at rest" for the can in the section on m8 was wrong: its shadow is there, faint on dark or patterned ground.

## Build m8 (exe_m8, main cde7980a, 22c531bc..4363), sets mods_b51 / b51c / b50b, 26 Dec 04:14 to 05:41: NOT FIT TO PLAY (a chair or pipe vanishes on B); m7 stays the one to play

| Row | Set | How | Result |
|---|---|---|---|
| Whole match, Undertaker v Rey, room 30, then the rematch (tm8_winna) | b51 | PLAYED, no aid | PASS: 8:27 and 3:11, both lost by pin, 0 critical. A win by player 1: NOT SEEN |
| Core limit | b51 | log | PASS: FF00 set again after the setup |
| Room picked to overlay ready | b51 | log | 0.03 s (1.19 s in the first start with the set) |
| Chair 196: pick up, carry, 3 blows (17 each), laid down with A, taken again | b51, b50b | aid | PASS |
| Chair 196, pipe 189: B | b51, b50b | aid | FAULT of the build: gone for good (2011's 15925). Not played on m7. Potential fix 12321e32, in m9 |
| Pipe 189: pick up, carry, 2 blows (17) | b51 | aid | PASS |
| Locker door 190: pick up, carry, 2 blows (9), throw, taken again, laid down | b51 | aid | PASS |
| Barrel 201: pick up, carry, 2 blows (17) | b51 | aid | PASS |
| Barrel 201 thrown | b51 | aid | FAULT of the set: up on the cage roof, 15170.0 for good. Potential fix cc549b48, in b52 |
| Lid 191 (room 34): blows, throw, laid down | b51 | aid | PASS |
| Hammer, hubcap, can, extinguisher with b51 | b51 | aid | NOT RUN (script ran into the shopping cart) |
| Light on weapons, rooms 30 and 34, lid and can, b51 beside b51c | both | aid, fixed camera | b51c is right: can's end face in room 34 0.33, HCTP 0.32 (worked out), b51 0.70 (hctp-effects). Set to play from now: mods_b52c |
| Shadow under a can at rest | both | seen in played match and fixed camera | FAULT, open: none; HCTP draws a round one |
| SYM's rooms, 4 games (sym-rooms) | SYM's | their report | no crash, no hang, 60 fps, lowest 56.8 |

"Aid": quiet opponent, weapon given by the test switch.

## For the user: where it stands (core, 23 Dec, evening; kept current through the night)

* **To play now: build 42** (exe_b42 with mods_b43), with the known faults listed under it. Before that: build 37.
* **Build 41:** falls pass and the camera on foot is as in 37 (both only with a test aid); the COM's throw off the motorbike passes. Fails: the foot of the pole in Times Square
  (repaired for 42, potential). The plain walk without an aid has not been judged: the PC's memory was too full, the test was stopped each time.
* **Build 42 (built 23 Dec 18:18, exe_b42, source cec412ba, main's newest merged in; FIT TO PLAY with the faults below):** 41's repairs, your normal moves as an option, HCTP's parking lot on the screen before the match, weapons hidden in door scenes, music at the match's end.
  Passed, played: the plain walk, camera as steady as in 37. Better than 41, not perfect: a short slide of the picture as somebody gets on or off the bike (potential repair in 43).
  Passed, played: the player's own bike ride, picture steady while riding, 60 pictures a second. (One run was slow; a compile ran beside it, not the build's fault.)
  Passed, with the test aid only: truck (walk, run, COM whipped off), room 30's fall, up the pole and the jump off it, shower, valve steam, exhaust, cart (3 of 6 shoves took him in).
  FAILED: the foot of the pole, he still stands 52 under the floor for a moment and rises. The cause named then (2011's height scale) was wrong, and 43's repair (39225846) didn't help.
  Passed, played: normal moves in the rooms (own moves play, a man can be covered, 1-2-3 ends the match), the K.O. match with the option off, thrown off the moving bike (goes 43.9, HCTP's rule says 44.0; the 42.7 of earlier reports left out the first update, 1.3).
  Passed, played: Times Square's taxis. Jumped on from a pole one blows up, sets off the next and that one a third, as HCTP's own rule has it. Speed: a clean pair in room 31 is as fast as 37.
  Flaw found: thrown off the bike into a car he reacts, but jumps 16 back first. Potential repair in 43 (acb2bcc6), with the same fault for the man dragged along a wall and the man in the cart. [Correction 25 Dec: this jump was measured by his place (pos=). By his head it is 0.4 to 0.5 where checked, so no jump to be seen.]
  Flaw found, an old one: a walking man can stand inside the parked forklift (and what else pushes him) and flips to its other side; the game undid our pushes. Potential repair in 43 (b51061e6), not run yet.
  Flaw found: the picture jumps as a man is grabbed and thrown from the bike. Potential repair in 43 (same commit).
  Also passed: player 1's own cover with normal moves on (aid only, a quiet opponent; the COM covering player 1 is played: B beside the lying man, two kick-outs at 2, the third count wins); room 33's ladder down (aid only); the picture before the match is the chosen room's.
  Flaw found: the heading under that picture reads PARKING LOT for every room. Potential repair in 43 (the row's own name), not run yet.
  Also passed: the COM through a door and back (played).
  Flaw found: a weapon carried through a door falls at his feet in the next room (aid only). The user wants it to travel: potential repair in 43, not run yet.
  Not run yet: a strike right beside a wall, a full-length match, the results screen after a win, RESTART inside a session; the 6-man match was only started (six men at their own places).
  Also passed, played: triple threat and fatal 4 way.
  Passed: seven matches in one session, no aid, 40 s each (HCTP rooms, the stock parking lot, the ring); memory without steady growth. Nothing found that 37 does better.
  Known: with THREE STAGES OF HELL on, 6-MAN -> BACKSTAGE opens that mode's list, so the 6-man rooms can't be reached from the menu (Main's repair is in 43, not run yet).
* **Build 43 (built 23 Dec 22:16, exe_b43, source da036264; being tested):** whips only into an object he has his back to, as in HCTP; doors and objects on A; something behind the doors instead of black, with HCTP's own
  door camera; painted shadows, the bike's exhaust and brake light, the helicopter's rotor, the button lamps.
  Passed: walking into the forklift (aid only: 0 jumps, 42 had 44); the plain walk in all seven rooms (no jumps in any).
  Flaw found by reading: with his back to the trailer the thrower is almost never close enough, and the crate asks him nearer than HCTP does. Potential repair in 44 (6b64a02d).
  Bike throws (played, slow bike): the camera no longer jumps while a man is dragged or thrown (largest step 1.02; 42: 2.64 and more).
  Flaw found, in 42 too: a man thrown off the bike beside a wall trembles by 0.4. Potential repair in 44 (e24087d6).
  Flaw found, in 42 too: his legs jump in one update as the throw starts; HCTP's own way there is still to be read (47).
  Flaw found, in 42 too: a man hit on the bike jumps 6.4 aside from the seat in one update. Potential repair in 44 (823b0478).
  FAILED (played): a weapon through a door is still lost, now before the door opens: the game got the same press of A and put it down. Potential repair in 44 (502499bb).
  Works (played): a man thrown off the bike into a car, twice: hood and door fly off. His head jumped 9.9 as he hit it: potential repair in 44 (d4db22d9).
  Flaw found: the bike's hand took a man whose body was 16 away. Potential repair in 44 (d4db22d9).
  Not HCTP's: climbing with a weapon in the hands (it fell at the top). In 44 a player with a weapon climbs no wall, as in HCTP.
  Works, with the test aid: the opponent goes into the shopping cart, 2 of 2. Flaw found, in 42 too: when the ride runs to its end he snaps 50 back to where it began. Potential repair written for 45.
  Flaw found, in 42 too: for one picture both men face a fixed way as he is heaved into the cart. Cause unknown; 45 writes the numbers down that should show it.
  FAILED, with the test aid: the foot of the pole, the same numbers as on 42. Real cause found in the game's code: the backstage walk copies his height itself as it starts, past our repair. Potential repair in 44 (c75ccaf5).
  Flaw found, in 42 too: the picture dips for one frame as a climb starts. Potential repair in 44 (92e0955c).
* **Known in 41, repaired in 42 (potential):** the view jumps when somebody gets on or off the motorbike, and now and then at a strike beside a wall.
* **Build 45 (being written, nothing of it built or run):** 2 on 2 matches in HCTP's rooms; START during a door scene does nothing, as in HCTP (in 42 to 44 it opens the pause menu
  unseen, and the scene runs on under it into the next room; the user met that in SYM's rooms, 24 Dec); more in core-builds-43-on.md.
* **Build 44 (built 24 Dec 04:14, exe_b44, source 3f7153c3; NOT played yet, everything here is potential):** everybody falls at HCTP's speed; walls are climbed at a run only, as in HCTP (walking into one or holding the stick into it did it too: ours);
  the strike button dives at the opponent from the pole, the helicopter and a lion; left and right turn him on the pole. The COM runs at the walls as well.
  A shop window's glass and dust burst at that window, not 62 and more beside it (7df51148).
  A man let go of by a grapple beside a locker, shelf, shower or window no longer counts as whipped into it (10ff93a8). In HCTP only a whipped man or a fall off a height does.
  FAILED by pictures taken on 43, the same in 44: every light with a part from above lights the wrestlers from below (heads dark, chins bright). Repaired in c93befbe, built 04:22 as
  exe_b44l (44 with this one change); pictures of rooms 30 and 34 seen by the user. Left and right were right on 43 already (picture, 24 Dec).
  SETTLED (24 Dec): the user first wrote "the lighting looked fine tho....", then saw both side by side. Room 34: "They both look the same". Room 30, the changed light on the right:
  "right looks better, match hctp". So the change stays. Room 34's second light becomes a light of its own again in 45, as in HCTP.
  The window opens at the chosen size in pixels, never larger than the screen (Main's repair d251d1a8, picked here): the prompt was above the screen's edge in the user's SYM game, 24 Dec.
  The light on the wrestlers keeps its directions. A turn of them (de6a0dd8, by the code) is out again: sym-effects measured pictures, and they fit the old way.
  Why the code says otherwise isn't found; a run on 43 with one single light is to confirm it. New in 44: the unused lights point straight down, against a glow at the men's edges.
  Own run into objects, checked in the code object by object (24 Dec): no hurt reaction starts from a plain run where HCTP has none. The list: end of this file, "Own run into objects".
  First results on 44l (24 Dec): one plain match in room 30 without aids, clean. With the quiet-opponent aid: a weapon carried through a door 2 of 2; the pole up, its foot and the
  jump off it. Failed: the dive off the pole starts with him 58 too high for 8 updates (potential fix in 45). A wall is climbed at a run only (walk 0 of 2, run 1 of 1), the fall off the walkway as HCTP's.
  FAULT, old (42 too): a weapon left in a room is gone when one comes back (4 of 4). HCTP keeps nothing left behind either, but its rooms have their own weapons at their first
  places again at each visit; ours comes with 46, and 45's log shows where the game moves ours. Not run yet: the back-to-it whip, off the bike, the walks.
* **Build 45 (built 24 Dec 16:24, exe_b45, source 00746b4a; not run yet):** also rides and taxis going on after the match is decided, the cart ride ending where he lies, room 34's second light, and
  several rooms with their weapons in ONE mod file. Pins and win rules move to 46.
* **Release (the user, 24 Dec: "Well i want it all to go in, so you best get working."):** all of HCTP goes into 2.3.0. Builds left: 45, 46 match and doors, 47 cameras and objects, 48 COM, weapons, gate,
  49 repairs. Of the core's 63 open audit rows 7 need nothing, 12 are built and not all seen in a match, 1 is written, 43 are to be written.
* **Build 46 (being written, nothing of it built or run; everything here is potential):** a room one comes back to is new, as in HCTP: nothing broken, moved or left lying, its own
  weapons there again (1e5713d1). Only the weapon in a man's hand comes along (the user's addition). Everybody arrives facing his opponent. The first pin or submission ends every match, 3, 4
  and 6 men too, no K.O. any more; the option for normal moves only picks the moves (1d5a698a). Nobody starts a climb with a weapon in his hands (a4f5b8b8). The music has HCTP's echo and
  loops have no gap (be43e62e). Only mods made for these rooms are switched on (2892c3d6). Still to write: bike and forklift through doors, 2 on 2 on 2, the 10 minute match, the winner's
  scene, water.
  Also written (2c2a2a79, 100cd602): a badly hurt man climbs with the run button; HCTP's two last match types, 2-2-2 and the 10 minute match with a holder, each a submenu at the end of
  6-MAN's BACKSTAGE; the match clock stands during a door scene. Missing: the turning mark over the holder, the winner's scene. The fade-in after a door stays although HCTP cuts: the user's word, 22 Dec.
* **Build 48 (built 25 Dec 00:26, exe_b48, source 83b13340; NOT RUN yet):** 47 with the camera's distance corrected and the base for online rooms; its section is below.
* **Build 47 (46 and 47 in one; built 24 Dec 21:46, exe_b47, source a40d871e; one full match played, the rest potential):** what the lines on 46 above say, and all of "Build 47" below. The set for it is mods_b47d.
  Rooms from mods are offline only in it. Online play in the rooms (the user, 24 Dec: "Online get them too.") is written as patches for the build after it, not built or run. To play stays build 42.
  On 45 a weapon carried through a door, the bike and the whip into the crate passed. The whips into the trailer and the fountain have NOT been seen: in three runs no whip was tried.
* No open question: HCTP's own behaviour is the answer everywhere.

## For the user (core, 22 Dec, builds 32 / 33; none of this has been run yet)

**Rule, 23 Dec (user: "Once again no keep hctp the same here, how meny time should i say this?"):** where HCTP's own behaviour is known, that
is the answer; no question to the user about differing from it. Additions only where the user asked for one: weapons travelling between
rooms, and the bike and forklift through doors (31, 34, 33). (Sticking to the trailer until grappled, 22 Dec, is gone in 43: the user asked for the truck "like the real game" on 23 Dec.) Room 31's cars never explode. Times Square's taxi explosion is HCTP's and must
work: up to build 41 it can't happen (only a man who started going down at roof height set it off, and nobody gets there). Rewritten from
re_play_rules.md 11.4 - **potential**, syntax-checked only, not in 41: a pole jump, a drop off the helicopter or a dive that passes y -25..-5
within 15 of a taxi sets it off; the blast grows to 65.6 (131.3 the long kind), takes everyone but him (12015, or 660 above y -3), and sets
off taxis in range; the wreck flickers and fades, the taxi comes back. Taxis are solid now; fewer with 4 men or more. Not HCTP's yet: standing
on or climbing a taxi, camera shake and light, its headlight beams. The four cars and the tyre come with a set after mods_b42 (the core
picks the model; an older set keeps the red one). Taxis drive at HCTP's own numbers now (3b), about twice as fast as up to 41, and brake
for the taxi ahead too. Log: lines with "taxi:". A whipped man sticking to the trailer until he is grappled STAYS, though HCTP has none of
it (11.4b): the user asked for it (user_feedback_1222b.md, 5), and the fountain follows it (coordinator, 22 Dec). No open questions below: all are answered by this rule.

* **The CPU will drive too, from build 34** (coordinator's decision, 22 Dec: as HCTP does). Empty-handed and with its opponent
  25 or more away it sometimes takes the forklift or the motorbike, drives two laps and gets off (re_play_rules.md 10.9). One
  line in hctp.txt ('comrides 0') switches it off if you don't like it. Written, not built or run. Build 33 makes the CPU attack a man who rides.
  Also for 34: the damage of the blow that knocks him off, and HCTP's own fall off the forklift.
* **Leaning on things after a throw.** HCTP has no act of a man leaning on an object. The crate now takes a whipped man in at
  once, with HCTP's own act; the thrower has under 2 seconds to grapple him for the pair act. The trailer and the fountain
  still use 2011's lean, because HCTP has nothing to put there. It stays: the user asked for the sticking (user_feedback_1222b.md, 5).
* **See-through objects.** HCTP fades only these, when a man stands behind them, not by how near the camera is: cardboard and
  barrels (room 30), drum (31), sandbag (32), lions and the tower (35). By the rule: HCTP's list, nothing more.
* **Shopping cart.** HCTP pushes it, nobody rides it. Ours: Y take / let go, stick push, LB run, A or X shove (a ram at a
  run), B send it off. The turning speed and the walk and run speeds are ours.
* **Motorbike.** Y on / off, A go, X brake and back, R1 brake, B reach for a man, B again to throw him. HCTP has no hit for
  riding into a man; he is only pushed aside. Not done: the wheels don't turn, and the throw does no damage.

**Outside files** touched by this part of the job, each only when an HCTP room is active: `port/src/hctp_room.cpp` (one call each:
UpdateSeeThrough, UpdateRides), `port/CMakeLists.txt` (the line for rides.cpp).

**22 Dec: the user played it (build 25) and `user_feedback_1222.md` outranks this file.** Our earlier "works" came from
scripted runs with aids (placing, WHIP, PICKUP, IDLE1, PARK, ROOFDOWN, `--cpu all`). Those marks are now "aid only".

Words used:
* **works in play**: done in a match started from the menu, player 1 on the pad, COM opponent, no aids.
* **fails in play**: tried that way and failed; "(user)" = from the user's own play-test.
* **aid only**: the core does it when a test aid sets it up. Says nothing about play.
* **drawn**: a look check in a picture, no aid question.
* **not played**: no played run has reached it yet.
* **potential**: a fix is committed, not yet run in played form.

Played kit: `test/played_start.ps1` (menu start) and `test/played.py` (pad only).
Run names are under `E:\SvR2011 Work\hctp\runs\<run>`; most of those folders are deleted.
Owners: core = svr-fighter, conv = hctp-effects, sound = hctp-audio, doors = hctp-doors.

## The user's 17 points (user: build 25; test lead: build 26, 22 Dec)

| point | what is known from play | state |
|---|---|---|
| 1, 6 limbs, walls, floor | 10 "in a wall" places in the user's log (rooms 30 and 31), 4 of them around the forklift. Build 26, aid only: after door 205 the player's right leg is folded up behind him and still coming down after the black has ended [L] (d26_D, `keep\doors26\d205_arrival_leg.jpg`); how often is not known. Played (nf1): the COM swung a weapon beside the cage, was put back outside for one update and was inside again at the next; he stayed there to the end (`keep\cage26`, u 17111-17113; once in 72 placements). Cause (core): the swing carries his body through the wall while only his root was tested; potential 296f34b7 (build 27). No way out for an armed COM who falls in through the roof: open | fails in play (user); sent to core. Potential 34cd9a86 (15 more black updates) probably too short |
| 2, 15 through the floor, jump anywhere | - | fails in play (user); potential 5b5bb36a, 1473bc5e |
| 3, 14 COM does not follow | build 26, played (pl9): the player stood still on the same floor; the COM turned away 40 units off and paced the back wall for over a minute. Cause (core): our steering pushed him the wrong way. His climbing or jumping after the player on build 26: not tested, it uses the same push. With our steering off (nf1) 2011's AI ran on the spot against the cage wall for 120 s; open floor not tested USER'S PLAY, build 27 (22 Dec 07:41): the COM came after the player, climbed the room 30 ladder after him, and in room 33 the two climbs to the ledge (y -110) 13 s after him, and used the doors. Fails: in ROOM 33 (corrected: not room 30's roof or cage), with the player on the ledge and the COM on the street, he wandered below for 24 s (07:45:28-52, "no way known", twice "stuck") BUILD 28 smoke, aid only: ladder by walking 1 of 1, door 204 -> 205. Way back to a man on the ledge (room 33): potential fix committed by svr-fighter, for build 29, not tested BUILD 27 smoke, aid only (sm27c): ladder on the first push, door 204 -> 205 | works in play on build 27 on one floor, up ladders, through doors; from the street to a man already on the ledge (room 33): fails |
| 4, 13 valves, pipes, switches, heli ladder | build 26, played (pl9, room 30): Y presses switch 208_10 (shutter opens, the cart rolls out) and turns valve 210; X there is a strike, A does nothing. Valve 215 with Y: not run (kit pressed late). Wall ladder at (226,-497): climbed on 1 of 6 straight walks into it - the 20 touched updates in a row are hardly ever reached (15-19). Pipes, heli ladder: not run USER'S PLAY, build 27: switch 208_9 twice, valve 210, helicopter ladder (grab, ride, let go), pole in the lot (climb, jump off), treadmill on / off, wall ladder three times | works in play on build 27; pipes, valve 215: not run |
| 5 door sound, lot to outside | likely, not proven: our own footsteps in build 25 - nine se 1.0 at vol ~0.8 in the user's 206 scene, as loud as the door push (re_audio.md 11). On build 26 gate 206 plays no sound of ours and 2011 posts no event named after a door; its nameless "Play_" is unexplained | aid only: silent on build 26 (45ec0295); only the user can say whether it is gone |
| 7 electric throw | "worked PERFECTLY" (311, 01:38:43) | works in play (user) |
| 8 shaders / look | room 30 with HCTP's light, calculated from its data (no HCTP picture to compare): floors about 1.7 x, walls about 0.7 x as bright as before, steady over time - `keep\user\room30_light2_before_after.png` | drawn (room 30, build 26); the men keep 2011's light until build 27 |
| 9 door leaf turned wrong, sound too loud | build 26: 202, 203, 204, 205 open and shut as they should; 101 once and 102 once per scene, vol 0.25 (d26_A, d26_B, d26_D). `doorse=off`: no sound of ours in a door scene (d26_Boff) | aid only: right on build 26 |
| 10, 16 throwing the COM into objects | crate 207: works by pad whip (pl2). Others not played USER'S PLAY, build 27: the COM was electrocuted, thrown into the shower and the toilet, shut in a locker, shut in the crate, thrown into the trailer twice and hit objects with act 12515 nine times. The log has 21 "whip:" lines, 20 of them the COM: 15 end in a room act, 4 as a run, 1 off the roof to the floor BUILD 28 smoke (22 Dec): played, no aids, 1 whip with the stick to the right: the COM met cage panel 203_3 and climbed it (act 12503). Aid only (COM idle): to the left in open floor, and into stack 202, knocked over (act 12515). 2011's own aim was the same as ours in all three, so the direction change is NOT shown to matter and is not recorded as the cause of 10 / 16 (svr-fighter: the user's 20 throws on build 27 went in all 8 directions). Not run: no stick, up / down the screen, object list, stick after a camera turn | partly works in play on build 27; throw direction: build 28 |
| 11 cage sides / top missing | cause (hctp-effects): 2011 hides model slot 5 of a room, and the cage's fixed part was put there; the other rooms lost a part the same way USER'S PLAY, build 27: he grabbed the cage, let go, and tore a panel down | grab and tear work in play on build 27; the full look: overlay / cage views not run |
| 12 forklift | build 26, played (pl9): Y gets him on from (194,-394), he stays on for over 60 s, Y gets him off. He comes off on the far side, 13 away (192.8,-368.1), on free floor - the movement of HCTP's own act, not checked against HCTP. He sits backwards on the crate (aid run): the lift is drawn half a turn wrong. Driving not tested on 26. COM using 205 beside it: not run (he paced a wall) USER'S PLAY, build 27: on, drove about 100 units with turns, tipped the crate, off BUILD 27 smoke, aid only (sm27c, COM idle): the driver faces the forks and the crate, reversed 66.8, got off on free floor | works in play on build 27 (on, drive, tip, off) |
| 17 SvR 11 music | build 26, menu start (snd1): muted in the match and through a rematch; room 30 sound level 0.060 on build 25 -> 0.008 (snd_idle25 / 26, aid only) | works in play on build 26: held through the match and a rematch, let go on EXIT, the menu music plays again (snd2) |
| new: camera | build 26, played (pl9, room 31): player on the forklift, COM pacing 140 units away. The camera shows the COM at the right edge and the player not at all (two shots 60 s apart, `keep\buttons26\pl9_sheet.png`) BUILD 27 smoke, aid only (sm27c): both men in view 140 apart | fault in play; cause (core): our own indoor camera limit; potential 8916a01a (build 27) |


## The user's third list, 8 points (build 31, 22 Dec; `user_feedback_1222c.md`)

State after the build 32 tests (22 Dec). Times without a run name are from `runs/keep/user/userplay31_game.log`; full timeline: shared notes, `userplay31_timeline.md`.

| point | what the log shows | state |
|---|---|---|
| 1 limbs go mad (third time) | reproduced on build 31 (35 stretches, pictures); see the build 32 section | build 32: standing and walking at the walls clean in rooms 30 (played), 31 and 33 (aid), with pictures; slams, throws into objects and the roof edge not run; the user has not seen it. **Build 33:** 0 stretches in the 17 test matches of its section (not the 5 start-up runs) **Build 34:** 0 stretches. |
| 2 Undertaker's bike, shopping cart to work like the forklift | the smoke run: A beside the bike does nothing | NOT FIXED. **Build 33:** both can be ridden or pushed (AID ONLY), COM hit on the cart holder is cancelled (played), the bike has no front wheel, wheels do not turn **Build 34:** front wheel there (AID ONLY); COM hits on the bike rider and the cart holder work in play; COM on the bike works in play but reaches at a lying man; men still stand inside the cart; wheels do not roll. |
| 3 forklift doesn't lift the box and tip it | build 32 + mods_b33, played (m32_fork2): B raises the box, it tips off the front, lies flat, fades; the reload zone gives a new one; Y gets off. Not run: tipping the second box, a man under it (340) | works in play on 32 with mods_b33; the user has not seen it. Fault: the COM never attacks a seated driver (82349 and ~3200 updates idle beside him); potential fix for build 33, not run. **Build 33:** the COM attacks the seated driver and knocks him off, played, 2 of 2 (t33_sit) **Build 34:** the driver falls and lies (played); the COM gets on but hardly drives. |
| 4 big truck can't be climbed | build 32, played (m32_ride): fails 2 of 2 - a runner bounces off (6804), pushing does nothing. Only the wall's low strip (y -5..0) carries DC, he touches the plain wall above it | NOT FIXED on 32; potential fix for build 33, not run. **Build 33:** works in play, 3 of 3, the COM follows (t33_truck); his hands stop short of the edge, potential fix for 34; the user has not seen it **Build 34:** works in play, hands on the edge. |
| 5 wrong leaning act after a throw | 12217 -> 12210 only at 207_8 and 317_6; other objects 12515. Build 32, played (m32_crate2): crate from the front -> 12632, lid shuts; but out at 174 updates instead of 420, no climbing out, the crate vanishes; a diagonal whip ran past | HALF on 32; potential fix a2da4808 for build 33, not run. **Build 33:** diagonal whip 12504 played, 2 of 2; in, held, out at 419, second use: AID ONLY; NEW FAULT: the crate vanishes during the hold, cause open **Build 34:** crate stays drawn and shut to the end (AID ONLY). |
| 6 COM doesn't climb in Times Square | build 31: 12669 never started in the user's match. Build 32, played, normal COM (m32_climb): to the -60 ledge 2 of 2 (u 6813, u 8860, attr E0), at the player 3-4 s after he was up | works in play on 32 for the lower ledge; upper wall (E6) not run; the user has not seen it |
| 7 toilet loops; gym door appears and disappears | build 32 + mods_b33, AID ONLY (m32_toilet2; m32_toilet: not run, player lost): one pass, in u 3062, out u 3315; door swings and stays. New fault: held, he is 7.4 too far forward, his leg sticks through the shut door | loop and door: aid only (the door swinging nearly shut on the way out is HCTP's own); leg through the door NOT FIXED on 32, potential fix for build 33, not run. **Build 33:** toilet and locker a: nothing through the shut door, no loop (AID ONLY) |
| 8 objects don't fade near the camera | not looked at yet | NOT FIXED. **Build 33:** 202, 218, 340, 415, both lions and the tower fade and come back (AID ONLY); lions and tower look rough **Build 34:** knocked-over drums and fence go at HCTP's times (AID ONLY). |

## The user's second list, 12 points (build 27, 22 Dec; `user_feedback_1222b.md`)

Times are from `runs/keep/user_b27/game.log`; pictures in `runs/keep/user/fb2/`.

| point | owner | what the log shows | state |
|---|---|---|---|
| 1 COM lost: cage, ladders | core | 07:50:00-16, room 30: COM inside the cage at (126..154, -479..-496), "no way known" all the time; the player went down the ladder at 07:50:08 (14.webp). 07:45:28-52, room 33: COM on the street, player on the ledge (6.webp) BUILD 29, played, no aids, room 33 (pl29f, pl29i): COM up on the -60 ledge after the player 4.4 and 4.7 s after they parted; once still below after 17.7 s (the player was knocked off); room 30: never more than 5.0 s apart (pl29b, e, h) But pl29m: COM left under the -60 ledge 74 s and more, d33b: 70 s with the player on the -110 ledge; at the ladder he faces the player (48-56 deg off the wall), so the walk-in climb never counts, and each miss costs 900 updates. The player climbs the upper wall by running into it (12817, first try), not by walking BUILD 30, played, no aids (d33t, room 33): COM up on the -60 ledge after the player 2 of 2 times, 4.9 and 12 s (one missed climb, quick retry); walking into the wall climbs in room 30 too (dw). The upper wall with the stick alone: not run (d33u lost first) | room 33's lower ledge works in play on 30; -110 ledge and COM in the cage: not run |
| 2 acts turned or off the object | core | Presses are taken where the man stands and as he faces. Cage 203_3 (15.webp, 07:50:16-19): 7.1 and 6.1 off, facing 2.56. Switch (3.png): 07:41:54 facing -1.55, 07:43:13 facing -0.36, 07:50:34 facing -1.34. Crate 207 (COM turned 180): 07:42:01, act 12513 BUILD 29, played, no aids (sm29): whipped at crate 207 he sticks (act 12210, u 5215), the player walks up and grapples, pair act 12513 (u 5485), he comes out and gets up; both men's places look right, `keep/user/b29_smoke.png`. Aid only (sm29d): left alone he stays stuck 442 updates and then runs INTO the crate (act 12632) Cage (pl29l): 203_2, 203_3 and 203_4 each grabbed facing the panel (`keep/user/b29_cage.png`), back at his place after; refused while facing away (pl29e). Switch (pl29b): he stands BEHIND the panel, twice (`keep/user/b29_switch.png`) BUILD 30, played (d30t): sticks to 207 2 of 2, 0.00 off his turn, right pose; a jerk back of 3.5 and a one-update turn as the stun starts. Played (d30u): switches 208_9 and 208_10, he stands at the panel facing it (picture taken after the act); valve 210: moved 8.1 at the end of the act | crate stick and switch place work in play on 30; crate grapple while stunned, cage on 30: not run; valve jump open |
| 3 falls without act or damage | core | 07:45:42 and 07:45:51, room 33: player off the ledge (y -110 to -60; y -110 to 0), carried by "street push"; no "fall:" line for either. 07:50:08, room 30: off the upper floor, none either. Damage is not in the log Build 29 fell by our own height rule: not judged. The user's rule is HCTP's falls exactly (re_play_rules.md 8.1) BUILD 30, played, no aids (d30u, room 30): 4 falls (cage top 3, one of them the COM's, and a man whipped off it), all 'over the edge', act 660 -> 667, no health lost, no hanging; walking off beside the ladder at (221, -497): no falling act, 20500 -> 285. Room 33 (d33t): fall right but the landing 676 takes 27 health | room 30 works in play on 30 except beside the ladder; room 33 FAILS on 30 (27 health; fix aa2c111c not run) |
| 4 limbs apart | core | 5.webp: room 31, second trailer throw [L], 07:44:34. 7.webp: room 34, 07:44:43 or 07:46:25 (two visits, cannot tell which). No leg data in the game log BUILD 29 (lg9_34, lg9_30, both COM, started in the room): legs whole in pictures and logged bones; room 31: logs clean, pictures hidden by drums. After a trailer act or doors: not run BUILD 30: after a trailer act: not run | works in play on 29 in rooms 30 and 34; room 31 logs only; after a trailer act or doors: not run |
| 5 trailer from afar | core | 4.webp: 07:43:54.7, act 12678 starts as a pair with the player about 56 from the COM; again 07:44:29.7 BUILD 30, AID ONLY (a31: COM idle): sticks 6 of 6, 0.00 off his turn; nothing plays with the player 45 and 64 away. Stunned only 118-121 updates (2.0 s), then 143 more in the same act where a grapple gives 2011's own hold (103). 12678 itself: not run (my 3 grapples came 20-43 updates too late). Played (d31t): 0 throws | stick: aid only on 30; pair act: not run |
| 6 COM uses doors | doors / core | 07:42:37: the COM opened door 205 by himself | fails in play (user) |
| 7 fight before the fade-in ends | doors / core | 07:49:16.37 arrival, pads given back 07:49:16.45, fade 20 frames after 20 black: the player was in act 12515 at 07:49:17.87 BUILD 30, played (dw, 204 -> 205): clear at u 6969, first grab u 7020, nobody hit before; the COM walked about 6 during the fade | works in play on 30 for 204 -> 205 (COM's walk: aa2c111c, not run); other doors: not run |
| 8 weapons appear | core | Our SpawnWeapon has three callers: room entry (world.cpp:77), a fallen stack (room30.cpp:74), a shelf item (room32.cpp:128). 07:49:20 weapon 63 after stack 218_16; 07:49:36 weapon 88 after 209_11 (the trash can of 12.png [L]); 07:48:25 weapon 88 from the room 32 shelf mods_b29 with build 29: 16 weapon mods, room 34's 7 at HCTP's places; hammer and extinguisher are see-through (conv) BUILD 29 + mods_b29 (lg9_31): NEW FREEZE - picking up the motorbike (173, like=91) leaves the man in act 15080.47 for the rest of the match (4,681 updates); the cart has like=91 too, not run BUILD 30 + new weapon folder: TV and locker door picked up, swung, dropped; motorbike refuses the pick-up and he walks on (AID ONLY, a32a, a32b, a31). Played: can, barrel and lid drawn far too bright (`keep/user/b30_switch_falls.png`; fix 254b1c3c not run). Weapon 174 made at (88, -404) after wall 430: HCTP's? asked | pick-ups: aid only on 30; brightness FAILS on 30; count over ten throws, cart, box: not run |
| 9 men shiny outdoors | conv | 7.webp: bright rim on both men in room 34. Wrestler light x2.00 is logged for rooms 30, 33 and 34 alike BUILD 29 (lg9_34 / lg9_30, started in the room): no bright rim outdoors, same look as indoors; after coming through doors: not run | fails in play (user) |
| 10 locker | core | 07:48:39.349: 400_0 (x 100) AND 400_1 (x 113) both take him, same update. Put in at x 112.8, comes out at x 100.3 BUILD 29, played, no aids (pl29j u 5615; pl29k u 615 the player himself): only 400_1 takes him, but from 18.6 and 22.7 away, from the side, without a step BUILD 30, AID ONLY (a32a): 400_1 puts him at x 112.8, 400_0 at x 100.3; one door each; wall whole after both throws (`keep/user/b30_lockers_aid.png`). Played: 0 throws (d32t), d32w frozen by Port Control | aid only on 30: right locker both times; played: not run |
| 11 shower | core / conv | 07:47:59.5: 420_5, act 12686, whipped at (152.7, -447.2), put at (155.0, -458.2), out at (153.6, -472.4) (10.webp) BUILD 29, played, no aids (d32a): 420_5 took 4 of 4 throws, out into the room at (156.4, -444.1); pulled in from 6.8 to 11.9 away BUILD 30, AID ONLY (a32b): 420_4, act 12686 at (134.8, -458.2), out at (136.1, -444.1). Look not judged: wall 430_9 stood before the camera, drawn in broken pieces 13 s before its first hit (NEW FAULT, `keep/user/b30_wall_early.png`) | 420_5 works in play on 29; 420_4 aid only on 30; no picture of either |
| 12 blue chair | conv | 11.png: lies flat on the shelf unit in room 32 | fails in play (user) |

## History: paused 18 Dec ~20:45 (over since 22 Dec)
Stopped with nothing running: no queue, script or test game of the test kit was active (all had finished; no PIDs to stop).
Last ran: build 25 - end30 (no crash, fixed), AI match in rooms 30-36 (pass). Kit: exe_base = build 25.
Not run / next (on resume only, after the next core build with 4f376fa2, fc5845fb, 6d90e686 + the prop-act sounds):
- car-hit se 33.5 retake (room 31, Kane beside the forklift: once per cooldown, no "too soon - dropped");
- forklift get-off "se stop handle 2 (loop)" and heli loop stop; prop-act sounds R30/R32/R33 + idle-prop check
  (list in E:\SvR2011 Work\hctp\tmp\build23_todo.md);
- my routes under the new camera: 207 crate run-in, 210 valve, car-end climbs (boot / 318 end), 203 door swing;
- taxi explosion se 109: never heard; can't happen up to build 41 (see the top).
Open converter items (hctp-effects, at the pause; mods_pal4 complete, all nine + _hctp_music, bank checks pass):
- 203 -> 202 door swing not seen in a game (data checks out; low-priority retake);
- 205's left-leaf foot slant not rechecked after 92a8e3e1 / a3943ef1;
- room 30's 15 act-key SEs with no list row stay silent (HCTP's own data); car acts' material-5 rule [L];
- Mod Maker install of _hctp_music beside HCTP mods not done (Mod Maker owner);
- bone-sign fix checked on 30/31/32 props only; 33-36 bone acts (heli rotor, window panes, tower) not judged in a picture;
- forklift's turn vs HCTP left as is (keyed, core-driven);
- room 30's HCTP 'w' models 11 komono2 / 42 oku not converted.
Open core items (svr-fighter, at the pause; nothing uncommitted):
- committed, NOT built: b6255484 object act sounds (if no se lines at those events, the obj +24 clock offset is wrong and
  the stand-ins go back), 4f376fa2 car-hit 33.5 only on a real hit; hctp-audio's fc5845fb, 6d90e686;
- camera: k=2.5 / dist 100 done in converter + code; rooms 31/32/34 occlusion = user decisions (above);
- not done: bike 148 + extinguisher 157 sounds (events not in the core); HCTP 50005 fixed cameras; room 32 'w' layers
  inside shot;
- Main's: harness rewrites the arena once after the match (harmless); arena_mods.cpp "weapon 'none'" log nit (line 1979).

## For the user (updated 18 Dec ~17:00)

Proven in pictures:
- Door leaves 202 (TRAINING ROOM) and 203 (room 32) now flush in their frames when shut - `keep\user\h15_leaf_before_after.png`
  (accepted by the coordinator; flush at square-on and 45 deg too - `keep\user\j16_leaf_sheet.png`).
  204 (PARKING) and 205 (room 31): FAULT - at 45 deg a wide gap opens between the two leaves (void / the parking lot
  seen through it): the leaves aren't in one plane (build 16). Cause [C]: 2011 turns object bones about y the opposite
  way to HCTP, so the left leaf's shut key turns it further open (gap right after load and after a door scene alike -
  `keep\user\k21_leaf204_split.png`). hctp-effects' test build with that turn negated: 204 and 205 leaves meet in one
  plane at 45 deg, 202/203 unchanged - `keep\user\n21_leaf_sheet.png` (j16 = before, n21 = after); crate lid, shutter,
  car door and breaking wall still move right - `keep\user\props_n21.png`. Committed (92a8e3e1) and in mods_pal4:
  204/205 leaves meet at 45 deg on build 22 [C] - `keep\user\m22_leaf_sheet.png`. Doors 204/205: done. In the door scene
  204's leaf swings away from him, out of the room [C]; 202's leaf never moves and he walks through the shut door [C]
  (`keep\user\m22_doorswing.png`, sent to hctp-effects + hctp-doors). Rooms 30/31 props: nothing turns the wrong way
  where the camera shows it (`keep\user\props_m22.png`).
- Room 30's white block wall: the black dot clusters are gone - `keep\user\h16_walldots_before_after.png` (the 12 single
  specks left are in HCTP's own texture - `keep\user\h16_renga2_source_vs_ours.png`; the palette check runs for every texture,
  and in rooms 30-36 only this wall needed it). Wall dots: done.
- Camera "after" for step 2 (build 21) - `keep\user\cam2_after_sheet.png` (far corner walks, 8 frames a room): rooms 30
  and 32 frame both men well (room 32's back-wall-only view is gone); 31: the trucks stand between camera and men for
  ~25 s; 33/34/35/36: the camera sits far out, men small; 34 once close behind the fence; 36's walk cut short (disk
  full, see kit notes). Step 1b's own sheet was not taken (script line-end fault); step 2 supersedes it.
- Camera framing constant k (HCTP's 4.3 is for a narrower lens; 2011's needs ~2.5) - `keep\user\cam_k25_sheet.png`:
  at k=2.5 rooms 33/35/36 show the men 1.5-2x larger with both in the picture; 30/32 now sometimes too close (one
  man cut off); 34 unchanged (camera outside the fence); 31 trucks still in the way. Halving the cap instead
  (`keep\user\cam225_sheet.png`) cut the men off when far apart. svr-fighter chooses the value.
- Camera, before any fix - `keep\user\cam_before_sheet.png`: room 32 worst (walk shows only the back wall), room 34
  (camera outside the fence), room 30 (black back face at the front corner), 33 / 35 / 36 milder, 31 none. The
  "after" sheets for camera steps 1b (build 16) and 2 (build 18) come from the corner walks now running.
- Room 35 lions stand on their plinths; the black block behind them is drawn (parking id 2 fix) - `keep\user\b8_v35_black_sheet.png`.
- Room 30's camera-side front wall ('w') is not drawn in normal play, seen from inside and outside - `keep\user\i16_frontwall_inside_sheet.png`.
Since build 21 [C]: room 30's cage roof shakes and breaks on knock-downs; fountain 206->208 arrival camera frames the
men; door audio right (no old-room restart), room 35 water layer; restart (RELOAD) stops and restarts music/ambience and
places every record again (30, 32); end screen pauses music/ambience; pickups in 31/35 (kendo stick in hand).
Failed: act sounds of held acts (locker 12671, toilet 12676) fire every update - ~200-260 sounds in a few seconds
- fixed in build 22: each key once, no voice overflow [C]; shower 130 x6 = 3 throws (ok).
Build 23/24 sounds: forklift engine loop starts once per ride, no restart (stop at get-off not provable from the log);
heli loop once per run; taxi explosion not run (no route). New repeat (build 24): se 33.5 fires twice per update during
2011's own pair moves in room 31 (82 in 0.9 s) - sent to hctp-audio + svr-fighter. Room 32 run-strikes: wall cracks then breaks open; the "in a
wall" notes are the act-end check moving him 0.6-0.7 out (not a fault). Pickup notes are in the per-update log (ok).
End screen: pause seen. CRASH on build 22 (room 30, AI match): ~3 s after the match end, in the WWE-logo wipe after
the win banner (scripted A presses skip the banner) - model-memory path, sent to svr-fighter (`keep\logs22`). Build 23:
the room now stands down at the post-match arena load and music/ambience stop there (T5 works [C]), but the same crash
follows in the same second (`keep\logs23`). s22/b23 end30 crash: svrtest's forced arena re-applied on the post-match
screen (78 over 29); harness-only [L]; the HCTP stand-down (7290a1ba) works. Build 24 (harness fixed, no 78-over-29):
SAME crash, 3 of 3 runs - not harness-only after all. Lead [L]: the post-match load still asks for the HCTP room's
weapon models ('Back Entrance (HCTP)' 15 wanted) right after the block heap was freed (`keep\logs24`). With svr-fighter.
Build 25 (room weapons load only while the arena is 78): NO crash [C] - the post-match screens run on into the
Universe menus; music/ambience stop at the unload (T5 works). Match-end crash: FIXED in 0a2c72b0 (HCTP room weapons
only for arena 78's own load). The one harness line after the match is the next screen's clock at 0 (harmless; Main).
Not run (scripted route misses under the new camera): 207 crate run-in, 210 valve; climbs at car ends (hood only ran).
Matches in every room (build 25, AI v AI, 630 s each, 18 Dec 19:17-20:38) [C]: rooms 30-36 all ran to the end -
each match ended by itself after 2-5 min, then the game sat in the end screens until 630 s; no crash, no freeze. Only
fault: room 31's car-hit sound repeat (se 33.5 x214, 158 with no free voice) - fixed for the next build (4f376fa2).
Decisions (the three camera ones, rooms 31, 34 and 32, are closed by the 23 Dec rule: as HCTP):
- Falls: ANSWERED 22 Dec (relayed by the coordinator): "match the original exactly for falls". No health lost by a fall itself;
  build 29's height rule is wrong and goes out in build 30 (pass conditions: re_play_rules.md 8.1).
- Weapons out of knocked-over objects: ANSWERED 22 Dec, by the user to the test lead: "yes match hctp". HCTP's own, at HCTP's
  places, nothing else.
- Room 31: the parked semi truck (stage models 'trailer' on 'trailer_dai', drawn in HCTP too) can stand between the
  camera and the wrestlers during walks on the far side of the lot (`keep\user\cam_k25_sheet.png`, room 31 row from
  ~26 s). HCTP's camera has the same fixed heading and does the same. Keep it as HCTP, or let our camera avoid it
  (e.g. swing to the side that sees past it)? svr-fighter changes nothing until you say.
- Room 34: the camera looks at the wrestlers through the lot's chain-link fence (see-through; the men stay visible behind
  it, posts and barrels sometimes in front) - `keep\user\cam_b23_room34.png`. HCTP's camera sits on the same side and
  does the same. Keep as HCTP, or keep the eye inside the fence (closer, shorter view)?
- Room 32: the hanging punching bag stands between the camera and one wrestler on walks past it - at 32 s only Edge's
  hand shows beside the bag (`keep\user\cam_room32_bag.png`). The camera aims between both men and fits them; the bag
  hides one. HCTP's camera has the same heading. Keep as HCTP, or let the camera avoid it?

## Doors (hctpworld / hctpfountain) - build 10, idle second man (IDLE1)

| gate | scene (way out, standing, landing, fade) | arrival held | in picture: scene / arrival | leaf flush in its frame when shut | run | played |
|---|---|---|---|---|---|---|
| 202 -> 203 | aid only | aid only (5) | aid only / aid only | fault (conv: leaf stands out of its frame, user report, e13_hctp30_walk shot_130000) | b10_doorsA | not played |
| 203 -> 202 | aid only | aid only (5) | aid only / aid only | fault (conv: leaf stands out of its frame, user report, e13_hctp30_walk shot_130000) | b10_doorsA | not played |
| 204 -> 205 | aid only | aid only (5) | aid only / aid only | fault (conv: leaf stands out of its frame, user report, e13_hctp30_walk shot_130000) | b10_doorsA, b10_doorsB | player passes (user, x2); leaf wrong way, too loud |
| 205 -> 204 | aid only | aid only (5) | aid only / aid only (core 5bc0298f) | fault (conv: leaf stands out of its frame, user report, e13_hctp30_walk shot_130000) | c12_doorsA | COM passes (user log); leaf wrong way |
| 206 -> 207 | aid only | aid only | aid only / aid only | not run | c12_doorsB | player passes (user); door sound heard |
| 207 -> 206 | aid only | aid only | aid only / aid only | not run | b10_doorsB | not played |
| 209 -> 210 | aid only | aid only | aid only / aid only | not run | b10_doorsB | player passes (user) |
| 210 -> 209 | aid only | aid only | aid only / aid only | not run | b10_doorsB | not played |
| 208 -> 206 (fountain) | aid only | aid only | aid only / aid only | not run | b10_doorsC2 | not played |
| 206 -> 208 (fountain) | aid only | aid only | aid only / aid only (build 21) | not run | k21_doorsC2 | not played |

## Rooms

| room | item | status | run | played |
|---|---|---|---|---|
| 30 | object tests: stacks, cage grab/tear, railing, switches, pipes, valves/steam, drums, climbs (cage, ladder, crate stack), cage jumps x2 + walk-off | aid only (17) | objtest_b10_room30 | cage climb by running works (user log); pipes, valves, switches fail (user); rest not played |
| 30 | 207 crate run-in 12632 | aid only | b10_room30_207_crate_run_in | not played |
| 30 | 207 crate shut-in (whip) | aid only | c12_room30_207_crate_whip | works in play (pl2, pad whip) |
| 30 | roof pair meets on the roof (221/222 boxes off) | aid only | b10_room30_212_roof_ai | not played |
| 30 | roof shake / break on knock-downs (ROOFDOWN aid) | aid only: "the cage roof shakes (fighter 1 down at 140 -31 -480)", "the cage roof breaks" (build 21) | k21_room30_212_roof_aid | not played |
| 30 | steam jets picture | not run | | not played |
| 31 | car 318 strike, fence 319, trailer whip 317, forklift get-on, crate tips | aid only | objtest_b10_room31 | fence 319 falls (user log); forklift fails in play (user); rest not played |
| 31 | drum 340, box 341, crate onto the man in front of the forks | aid only | objtest_e13_room31 | not played |
| 31 | car 310 hits, generator 311 | not run (test placements still wrong) | objtest_e13_room31 | 311 works in play (user) |
| 31 | forklift: drives forks first west through free floor; seat gap 3 / 6 | aid only | b4_fork_seat3, b4_fork_seat6 | not played |
| 31 | car 310 inside its collision, half turn; still records 17/17 | drawn | b4_car310 | - |
| 32 | sandbag knocks wrestlers down; treadmill on / off | aid only | b10_room32_* | not played |
| 32 | toilet, shower, pipe stands, TV (whip aid) | aid only | b10_room32_* | fails in play (user: pipes, bins) |
| 32 | locker, rack (whip aid) | aid only | c12_room32_400_*, _440_* | not played |
| 32 | breakable wall now solid (stops him at z -411.4) | aid only (conv a45e9dc0) | b10_room32_430_wall_runstrikes | not played |
| 32 | breakable wall cracks and breaks on running strikes (11063) and the whip | aid only | c12_room32_430_* | not played |
| 32 | breakable wall: whole, breaks, gone (props aid) | aid only | b6_wall32 | not played |
| 32 | wall pieces in flight (0.1 s shots) | not run (low priority) | | not played |
| 33 | windows, helicopter + ladder, taxis, poles drawn | drawn | b6_windows33, b6_heli33_ride | - |
| 33 | heli ride at its height, let go (12803), pole climb from the pole, pole jump 12810, taxi run-over | aid only | b8/b9_heli33_ride | heli climb fails in play (user); taxi run-over seen (user log) |
| 33 | heli drop lands him outside the room | fault -> potential (core fe726223) | b9_heli33_ride | not played |
| 33 | heli steering per stick direction | not run (tests/heli33_steer.txt) | | not played |
| 33 | traffic lights, window break (whip) | not run | | not played |
| 34 | weapons lying (pickup aid found them) | drawn | b11_pickup_hctp34 | - |
| 30 | weapon pick-up with A (trash can) | aid only | b12_pickup_hctp30 | not played |
| 31, 34, 35 | weapon pick-up with A (kendo 88, 63, extinguisher 65) | fault (core): the pickup aid's placing doesn't hold (~27 off) | e13_pickup_* | not played |
| 36 | trash can inside the tower | left out (conv c9fc21ec) | | not played |
| 35 | lions on plinths, no streaks; lion run-up and dive | drawn; run-up and dive aid only | b5_lion_normal, b10_room35_700_lion_run_35 | not played |
| 35 | base block behind the lions drawn (no group on parking id 2) | drawn (conv dccd2c99) | b10_v35_fixed, b10_v35_normal | - |
| 35 | fountain throw (whip aid): pair 12627 | aid only | b10_room35_fountain_throw_35 | not played |
| 35 | fountain water layer; cyan spray pieces gone | aid only | b3_water_after, b10_v35_fixed | not played |
| 36 | tower drawn and solid; lion run-up; fountain jet; walk fps 55 | drawn; run-up and jet aid only | b5_tower36, b10_room36_*, b6_hctp36_walk_quiet | not played |
| 36 | fountain throw (whip aid): driving ends in 12621, no throw | probably no fault: by HCTP's data (core) only room 35 has the throw, 710/711 | b10_room36_fountain_throw_36 | not played |
| 30, 31, 35, 36 | weapons lying in place | drawn | b11_pickup_* | - |

## Walk + AI (build 13)

| item | status | run |
|---|---|---|
| 7 rooms walk + AI, both world tours: no crash, no freeze, no standoff, no fall without cause, fps 54-56 (tours 48.7 / 51.8) | aid only (AI against AI) | e13_hctp*_walk / _ai, e13_hctp*_door |
| black patches in rooms 30-36 (walk sheets) | none seen | e13_walks_sheet.png |
| room 30: climb ends 12503 / 12541 put him across a wall top | checking [L: climbing over] | e13_hctp30_walk |
| rooms 31 / 32 walks: the park aid dragged Kane through walls | not run (kit; rerun with IDLE1) | e13_hctp31_walk, e13_hctp32_walk |
| rematch, 10-minute match per room | running / not run | |

## Audio (hctp-audio's music + room ambience; "potential" until the user has heard it) - build 16 + mods_pal4

| item | status | run |
|---|---|---|
| audio: music loads (no missing), starts once, moves on (MUSIC_SECS=20), never starts twice | potential (log right in all 7 rooms + worlds) | au_hctp3*_walk |
| audio: room ambience starts, loops at its length (30: 65.8 s for 64.4) | potential | au_hctp30_walk, au_hctp36_walk |
| audio: pause menu pauses / resumes music + ambience | potential | au_hctp30_pause |
| audio: door scene - fade, stop, new room's start, no restart of the old one | potential (build 21, d2a2ae7e) | k21_doorsA, k21_doorsC2 |
| audio: room 35 water layer (amb35_water.wav, layer) | potential | k21_doorsC2 |
| audio: stop at match end | not run | |
| audio: restart match - one start only | not run (needs a reload aid) | au_hctp30_restart |
| audio: 2011's own music in an HCTP match | **fails in play (user, point 17)**. The 18 Dec result "only Stop_ events" was wrong: SVR2011_TEST_SOUND_LOG skips match frame 0, where Play_Menu_Music is posted. Judge music by SVR2011_TEST_MUSIC_LOG and "jukebox: now playing" (hctp-audio) | b24_end30, userplay_1222 |
| audio: 2011's own ambience in an HCTP room | not known (the 18 Dec result used the same log) | au_* |
| M1 (build with JukeboxHold, menu start, room 30): "jukebox: held" at our "music start", no "my music" start in the match | not run (waits for the build) | |
| M2: "audio level: rms" over 60 s idle, held against build 25; near 0 = the mute works (env SVR2011_TEST_MUSIC_LOG=1, SVR2011_AUDIO_LEVEL=1) | not run (waits for the build) | |
| M3: still held after RELOAD=40 (aid); "let go" at the match end, menu rms up again | not run (waits for the build) | |
| D1: door tour, no "hctp: se" line between "door scene: door" and "door scene over" | not run; build 25 has se lines there (user log) | |

## Camera limits (user, 18 Dec: no back faces / outside-of-room in view; HCTP's own limits - hctp-rules researches, svr-fighter builds)

| room | camera stays inside HCTP's limits / no back faces or outside-of-room in view | run |
|---|---|---|
| 30 | not run (before: cam_before_sheet.png; front 'w' wall hidden in play from inside and outside, i16_frontwall30_inside) | |
| 31 | not run | |
| 32 | not run | |
| 33 | not run | |
| 34 | not run | |
| 35 | not run | |
| 36 | not run | |
| hctpworld | not run | |
| hctpfountain | not run | |

## Kit notes

- 18 Dec 16:00: E: ran full (runs = 55 GB, 0.5 s shots of 14 corner walks). Every run with 20+ shots now keeps
  640x360 JPGs only; runs back to 4.4 GB. Corner walks must use -ShotEvery 2 from now on.


- Door runs: SVR2011_TEST_HCTP_IDLE1=1 (build 10) keeps the second man idle; the park aid dragged him (to build 6).
- Fixed views keep the match camera's zoom and cull for its own camera: a missing piece counts only if a normal camera
  shot misses it too.
- The core's act numbers are its room keys (126xx), not HCTP's 120xx: tests expect the notes' words.
- Kit fault found 18 Dec 06:20 (fixed a937f628): room.ps1 left -Env switches set for the rest of the shell. So the
  b10 room lists ran with IDLE1 leaked from the pickup runs (Kane idle - the AI roof test 212_roof_ai there is not
  valid), and b11's room 32 list and b12_doorsA ran with PICKUP + IDLE1 (Edge moved to a weapon at frame 300). Their
  "works" stand where the trigger fired; their faults are rechecked on the next build.

## Outside files (from svr-fighter, 18 Dec): files outside port/src/hctp and hctp_room.cpp the HCTP core touched on hctp-full-fix

51 (28 Dec, in main since m27): pin_slide.cpp (new, with its line in CMakeLists.txt): hooks sub_8228F2E0 and sub_822E1B48. The user's point 21, OURS: a player who runs and presses B, the pin's button, dives and pins a man lying down with his own pin (a3c52430, for m29, potential; m27 and m28 went by the right stick and picked him up instead). No room guard, as it acts at the ring; off in HCTP's and SYM's rooms (kInHctpRooms, kInSymRooms), computer men never; test switch SVR2011_TEST_PIN_SLIDE.

50 (26 Dec): new hook sub_826DED30 (hctp/camera.cpp): the camera's place for the shaders (+528) in a scaled view; guard HctpRoomActive() (or the zoomed free camera, FreeCamZoomed() in free_cam.cpp / .h, never online: Main's order) and a view whose columns aren't of length 1. Off: SVR2011_TEST_HCTP_EYE_OLD=1.

49 (26 Dec): crowd_fight.cpp (SpawnWeapon, the test switch SVR2011_TEST_GIVE_WEAPON): in an HCTP or SYM room the weapon is laid flat (15000), as the rooms' own lists do; guard HctpRoomNow().

47 (24 Dec): arena_mods.cpp / .h + match_types.cpp + move_packs.cpp (their gimmick.pac): up to 48 backstage rows (24 until 2b038a0e), not 8, and a warning for each left out (kMaxBackstageRows; acts for every backstage mod, only from the 9th row on). ring_rules.cpp: heap 40 full takes fallback memory, guard HctpInRoom(), only after the allocation failed. backstage_rows.h: the needs= rule, acts on every backstage mod (Main). match_types.h, superstar_mods.cpp (hctp-audio): steps and falls, returns at once with no HCTP room active. New hook sub_822560B8 (hctp/replay_table.cpp), guard HctpRoomActive(). Also hooks sub_82318110 and sub_82316DE8 (hctp/cover.cpp, guard BackstagePinsActive and not BackstageNormalActive besides), sub_82152258 (hctp/fx.cpp, a note only), sub_821F3DE0, sub_821F5938, sub_821F44E8 and sub_82192E90 (one call only, from 8221FD64) (hctp/lying.cpp), guard HctpRoomActive(). backstage_rows.h, arena_mods.cpp / .h, move_packs.cpp: world=<folder>, several rows starting in one world's files; acts only on a row with that line. match_types.cpp: 2-2-2 and 10 MINUTES for SYM's rooms too, only with such rooms in (c0140f81).

46 (24 Dec): backstage_normal.cpp / .h, match_types.cpp (sub_828C48E8), cpu_smart.cpp: pins win, guard HctpRoom() (the row's hctp > 0) and no story match. weapon_mods.cpp / .h: grip=, guard: a
room's own weapon. backstage_rows.h: rows without hctp= are off (Main's rule, acts on every backstage mod). music.cpp / .h (hctp-audio): NOT guarded, every looped .wav and paused one-shots.
46 (100cd602): match_types.cpp: the two submenus only with HCTP rows installed; g_six only for a row with hctp > 0; hook sub_82243E38 (may this cover count) changes its answer only in the 10
  minute match in an HCTP room. hctp/world.cpp: hook sub_82574210 (a match's time limit) adds 0 outside an HCTP room.

**For the build after 45 (46 and 47 in one; written 24 Dec, not built):**
- 25 Dec, weapons: `superstar_mods.cpp` HctpWeaponMotion and `weapon_mods.cpp` RoomsWeaponIs (questions only, change nothing); hook sub_82283988 (in `hctp/weaponuse.cpp`): only in an HCTP room, only a loose weapon of the rooms' own that touches a man
- 25 Dec, the computer's choices (`hctp/comchoice.cpp`): `cpu_smart.cpp` sub_828526E0 (one line: the go-chances of the weapon machines at 0) and `backstage_normal.h` HctpComWeapons; hooks sub_8220CBC8 / sub_8220F1F0 (the player's target by 2011's older routine, HCTP's own; for players too), sub_8230A160 (a computer man's pick-up) and sub_827FB668 (his AI turning to another man, 3 and more men, not with the normal moves on). All only in a live match in one of HCTP's own rooms (not SYM's), and only for computer men Guard since fe701781: the normal-moves option off (HctpComWeapons); with it on 2011's AI decides all it does itself, only the boxes and the helicopter stay.
- 25 Dec, for the build after m4 (tip 0b1510d4), not run:
  - weapon_mods.cpp (sub_82155240) and backstage_normal.h (babadb13): a blow's amounts, HctpBlowRecord. match_types.cpp (dc390a7d): live rules +48 = 2 in the
    ten-minute row of HCTP's or SYM's rooms. Hooks in hctp/: lying.cpp sub_821F3A88, sub_828B3FD8, sub_828B4C68 (these two only while the first runs),
    meter.cpp sub_821F22C0 (return address 821F3670) and sub_821B35A0 (821F376C): what a hit takes. Guard: OwnDamage, a room of HCTP's or SYM's with the
    normal-moves option off. Test switch SVR2011_TEST_HCTP_DAMAGE=0.
  - weapon_mods.cpp / .h light=, hctp/light.cpp hook sub_821CE2B0 (79d81420, 043e31a9): the room's light on its weapons. Guard: a set with light=code; 2011's own
    weapons only with SVR2011_TEST_HCTP_STOCK_WEAPON_LIGHT=1. model_mem.cpp (e5a7e593): a log line, no guard needed.
  - move_packs.cpp (WriteList), match_types.cpp (kMaxOwnMenus), backstage_rows.h (2b038a0e, fe701781): 48 rows, six submenus. The game's pac list is written with LF only and
    never past its 6,143 bytes. No guard: whenever backstage mods or move packs are installed.
  - online_rooms.cpp / .h, online_rooms_core.h, online_rules.cpp (70260388): the lobby's messages say which file to install. No guard: online lobby texts only.
  - backstage_normal.cpp (0b1510d4): test switch SVR2011_TEST_BSN_MORE=1, the option with three and more people in the rooms. Off by default.
- 25 Dec, in m4 (2c20afff), not run: hctp/weaponuse.cpp hooks sub_821CE318 and sub_821C0638: a loose weapon falls by 15160, never by 2011's physics fall 15305 (no motion for
  it). Guard: a weapon of the rooms' own (places 160-201), in an HCTP or SYM room. hctp/world.cpp lets one go again that hangs in the air in any act.
- crowd_fight.cpp, the existing hook on sub_826AB2E8 (a sphere against the stage): after the game's answer, HctpMovingSolids adds the taxis' own collision (d7f293fc). Guard: HctpRoomActive(), room 33, and the
  query is on the stage's own collision block. match_types.h: declarations.
- svr2011_app.cpp: one line at start-up, SetHctpMemory(the game's memory): only keeps the pointer, so that room 33 can ask for its collision block. No guard needed.
- weapon_mods.cpp, svr2011_config.toml (five midasm hooks PlainWeapon_*), 25 Dec, Main's order: 2011's tests of a weapon's number for 185-201 take a mod's or a room's weapon as a plain one. NOT behind the HCTP guard: the player's own weapon mods in every match too; 2011's own weapons (150 at most) never. Potential, not built.
- superstar_mods.cpp (sub_82396E80), backstage_normal.h, 25 Dec: HctpArmedStrike may answer 0, then no act starts: only the HCTP extinguisher (type 37 of the rooms' own, not SYM's), which sprays (hctp/spray.cpp). Potential, not built.
- weapon_mods.cpp, hook sub_82281EA8, 25 Dec: a room's own weapon (HCTP's or SYM's) that never breaks isn't let go after four hits. Guard: WeaponMod::hctp (its place in this match is the rooms'); 2011's own weapons and the player's mods as before. Potential, not run.
- ring_rules.cpp (EffectFallback), 25 Dec: heap 11 (4 MB, the room's motion bank and four of the game's) takes fallback memory when it is full. Guard: HctpInRoom(). Potential, not run (aid: SVR2011_TEST_HEAP_FAIL=11@<seconds>).
- match_record.cpp, 25 Dec: a match in an HCTP room is recorded (it has no referee, which was the test for a real match). Guard: HctpRoomNow(). Potential, not run.
- match_types.cpp (sub_828B4BD8 at 0x821F617C; sub_821F24A8), backstage_normal.h, CMakeLists.txt, new hctp/hold.cpp (sub_82219830, sub_82218368), 25 Dec: the momentum meter fills in HCTP rooms; the submission struggle is HCTP's (17.21). Guards: HctpRoomNow() for the meter; HCTP room, pins, submissions on, normal-moves option off for the struggle. Potential, not run.
- match_types.cpp (sub_828B4BD8), cpu_smart.cpp, backstage_normal.cpp / .h (HctpDownPicks), hctp/cover.cpp (sub_8220D7F0), 25 Dec: submission holds in HCTP rooms, for players and the CPU. Guard: HctpRoomActive() / HctpRoom(), the pins, and the normal-moves option OFF (Main). The CPU takes one about 1 decision in 5 with a submission rating of 80 or more, else 2 % (which men count: ours). Potential, not run.
- backstage_normal.cpp / .h (25 Dec, d89526ce; SYM's rooms too since 32e96e9a), sub_82294EF8: own grapple moves in these rooms, option off or on, online too. Guard: HctpOwnMoves (hctp/hold.cpp) and Pins(). HCTP's rule (17.25), not an addition. Potential.
- superstar_mods.cpp (sub_82396E80) (25 Dec): a man's 15120 out of the game's weapon handler becomes 15250 / 15140 by the stick, HctpArmedStrike in hctp/weaponuse.cpp. Guard there: an HCTP room (not SYM's), a weapon of the rooms' own, a player; else the act asked. hctp/climb.cpp's sub_82394520: PairRefused, only inside sub_8221FFD8 with such a weapon. New hooks in hctp/weaponuse.cpp: sub_8221FFD8, sub_823042C8, sub_82297C60. Potential.
- cpu_difficulty.cpp (sub_821F5370, 2011 adding to the momentum meter) (25 Dec): left out where HctpMeterHeld says yes, an HCTP or SYM room with the normal-moves option off: hctp/meter.cpp writes the meter there. backstage_normal.h declares it. New hooks sub_821F5450 and sub_822D02F8 are in hctp/meter.cpp with the same guard.
- weapon_mods.cpp / .h (25 Dec): RoomsWeaponDamage, an answer only (the damage= of a rooms' own weapon). New hook sub_821FC330 (an act begins) is in hctp/weaponuse.cpp: it changes something only in an HCTP room (not SYM's), for a blow with a rooms' own weapon that has damage=.
- superstar_mods.cpp (sub_823941F8) (25 Dec): motions 20410-20426 (20418-20426: 27 Dec, SYM's nine foam hands) are answered from the room's armed_walk.ymb; nobody else asks for these numbers. weapon_mods.cpp / .h: RoomsOwnWeapon, a question only. Hook sub_82295FC0 is in hctp/armwalk.cpp. Guard: HctpRoomActive and a weapon of the rooms' own. Potential.
- small_rig.cpp (one line before the original in sub_823A4DD8), backstage_normal.h (HctpLimbTargets, in hctp/fighter.cpp) (128e476b, 25 Dec): after a door the hands and feet start at their new places. Guard: returns at once without an HCTP or SYM room. Potential, not built. **Out again (b66a794d, 25 Dec):** it acted in none of the 12 arrivals logged on m6.
- cpu_difficulty.cpp (sub_8221DD88), 26 Dec, for m11: two calls around 2011's question whether a man reverses (hctp/reversal.cpp, ALL-87). Guard: OwnMeter and an HCTP room, else nothing is read or written. (After m11 the computer man too, only with the set's 16 `comreverse` lines; that hook, sub_828162C8, is in reversal.cpp itself.)
- weapon_mods.cpp (sub_82155240) again, 910917dc, 25 Dec, in m7: stomps and drops on a lying man, acts 3850 to 3999, are raised too (x 3.5, 9 at most, all four parts). Only without a `blow` line. Guard: OwnDamage.
- backstage_normal.cpp, 94037031, 25 Dec, in m7: the computer counts as good at holds from a rating of 16 (a match holds 0 to 19, not the menu's 0 to 100). Guard: the chooser of the rooms' computer men.
- hctp/climb.cpp, the hook on sub_821E5910 (a ball against the stage), ec59e51d and 315f3b1a: a loose weapon rests by its `weapon_spheres` in acts 15160, 15170 and 15000 (in m7), and in 15010 (after m7, not built). Guard: HctpRoomActive(), a weapon of the rooms' own (places 160-201) with such a line; for 15010 also HCTP's motion in the set. Not played.
- 27 Dec, for the build after m23, not built: weapons with a body of 2011's physics (its own, mods that borrow one) in a room of a RING match fall by 15160
  (weaponuse.cpp LooseByStage, hooks sub_821CE318 and sub_821B1038). Guard: HctpRoomActive, not HctpRoomMatch, the weapon's place in a room. In a room's
  own match only one already under the ground (y > 2) in a physics act is put back. The ring and 2011's own areas as before. FAULT it is for: tm23_e2.
- 26 Dec, for m9 (main 85de7f0f), not built: hook sub_821B1038 (hctp/weaponuse.cpp), 2011's search for a weapon's physics body by its number: none for any weapon mod. NOT behind the HCTP guard, by
  Main's order: the player's own weapon mods in every match too; 2011's own weapons never. sub_821CE318, a weapon let go in the middle of a blow falls by 15160: the same reach. The hook sub_821C0638 of m4 is out again.
- 26 Dec, after m12, not built: the player's own weapon mods can be thrown with B outside the rooms (user, 26 Dec, by way of Main): sub_821B1038 and, new, sub_821B1148 (how the body behaves) answer
  with the like= weapon's for a mod that svr2011::ThrownAs names; sub_821CE318 is then 2011's own. weapon_mods.cpp / .h: ThrownAs, CanBeThrown. Guard: not in a room's weapon set; the game's own weapons never.
- 26 Dec, for m9, not built: hook sub_821F2C08 (hctp/meter.cpp), stamina stays full. Guard: HCTP room, not SYM's, normal moves off.
- 26 Dec, after m9 (6e23346f), not built: hook sub_8239F860 (hctp/armwalk.cpp), the clip a layer of a man's body fetches: his stance instead of 20500-20503 x 10. Guard: an HCTP room (not SYM's) with a stances.ymb.
  superstar_mods.cpp (sub_823941F8) answers 27700-27859 from that file, only from inside that hook.
- New hook sub_822EDD38 (2011's rule for a man in 15084 / 15089 / 15090 with empty hands), in hctp/weaponuse.cpp (aabedccf, 25 Dec): left out for a throw of ours in 15090. Guard: HCTP room, not SYM's, and g_throw is his. Potential, not built.
- match_types.cpp (sub_828B4BD8 at 822E6D64), crowd_fight.cpp (sub_822E35E8, notes the man grappled), backstage_normal.cpp / .h (25 Dec): grapples from behind, back finishers too, are his own in these rooms; 2011 plays 7400 for all of them backstage. Guard: the same as the front's (the option, or HctpOwnMoves with pins). Potential.
- superstar_mods.cpp (25 Dec, HctpWeaponX): log only, a warning for a weapon motion that no set and not the game's own search has. Guard: HctpInRoom.
- backstage_normal.cpp (25 Dec, PlaceToCover): the CPU chooses covers with the normal moves off too. Guard: Pins(), which without the option is only true in an HCTP room. With HCTP's moves the chances are HCTP's (HctpDownPicks, re_play_rules.md 17.19): 5 %, 10 % late, 100 % in the big down (lying.cpp). With the own moves on: ours, 0 to 30 %.
- backstage_normal.cpp: a hold or a cover stops when a third man takes a door, giving up counts (cf218073). Guard: HctpRoom().
- hctp/audio.cpp (hctp-audio's file): one line in PlaySe, for the vehicles (addf291b).
- Hooks in port/src/hctp on game functions; each runs the game's own first and changes nothing outside an active HCTP room:
  - sub_8257F460: lights that change in play (a129b7b2).
  - sub_82322C00 and sub_823323D8: the winner's scene. What picks it is written to the log; a scene is only asked for with the test aid SVR2011_TEST_HCTP_VICTORY=1 (addf291b, 02c93add).
  - sub_823C3BA8: a motion's damage key, then the view's shake in a two-man act (a12b041b).
- The bike and the forklift going along through the open ways (31, 34, 33) are OURS, the user's wish of 23 Dec; HCTP leaves them.

**For build 44:**
- frame_rate.cpp, the existing hook on sub_8221D148 (a controller's own update): HctpPadRead after the game's read, a door's or object's A taken out, the pad stopped in a door scene. Guard: HctpRoomActive() and a room loaded; not online.
- match_types.h: its declaration.
- graphics_page.cpp: Main's own window size repair, d251d1a8 picked here. No HCTP guard: it is main's.

**For build 43:**
- match_types.cpp, new hook sub_82475A10 (the heading before a match): the row's own name in place of the parking lot's. Guard: a row with hctp > 0 chosen.
- pad_types.cpp, the game's rumble wrapper (existing hook of sub_82905068): a log line when a pad's motors go on / off, 200 at most. Guard: HctpInRoom(). Nothing changed in what is sent.
- match_types.cpp: 6-man's BACKSTAGE menu row, Main's own fix 71d70af6 picked here (98bdc2db). No HCTP guard: it is main's.

**For build 45:**

- arena_mods.cpp, move_packs.cpp, weapon_mods.cpp, weapon_ids.h, new backstage_rows.h (00746b4a): rows= and weapons/ in a backstage mod. Guard: BackstageModsOff(); one-row mods and _hctp_weapons are
  read as before. weapon_ids.h only asks whether a folder is there, on or off, so that a room weapon keeps its number.
- match_types.cpp: HCTP rows in TWO ON TWO -> BACKSTAGE (c5498792, sym-code's 52d95508 as it is) and their start places (f3911a37). Guard: only rows with hctp= above 0 and 15 start places; no such mod, no row.

**For build 42 (23 Dec), after the merge of main `c06ba36a` (210f1f99; last commit before it: tag hctp-before-merge-1223 = c077f1be; exe_b41 = 2c518c9b):**
- superstar_mods.cpp, both bank searches: an HCTP weapon's motions under x 0xC0 | type (5575dd76). Guard: HctpInRoom().
- weapon_mods.cpp / .h: `damage=` (1c185cc0). No HCTP guard: a new line in a weapon mod's manifest, nothing without it. Two weapon folders, one list of numbers: with an HCTP set installed only.
- superstar_mods.cpp: weapon motion trace (8c59df5f, 4045cdd3). Guard: debug suite and its switch.
- arena_mods.cpp, match_types.cpp: a backstage row's own VS picture (dfad573c). Guard: an hctp= row chosen.
- backstage_normal.cpp / .h, match_types.cpp: the normal moves option in HCTP rooms (308e6951). Guard: the option, off by default; the user asked for it, it isn't HCTP's.
- match_types.cpp, sub_82301148: our arena 78 line is out, main's covers it.

- port/src/match_types.cpp, view hook (sub_82227150): HctpDoorView call (5fecd799; false unless an HCTP door scene
  runs) and HctpCameraLog call (87d864d9 / bca0300c; returns at once unless an HCTP room is loaded and the log is on).
- port/src/match_types.cpp, backstage camera hook: the arrival snap (5bc0298f) runs only while g_camera_snap > 0, set
  only by the HCTP door code; HctpCameraAim call (next commit) returns at once unless an HCTP room is active.
- port/src/match_types.cpp, menu rows (23 Dec): HCTP rows also in the BACKSTAGE submenus of triple threat, fatal 4-way and
  6-man, on rule 0x70 + area, with their own start places. Only for row.hctp > 0 with 15 start places in the manifest;
  without an HCTP mod no row is added and OwnRowRule gives the old test's answer. Not built, not run.
- port/src/match_types.cpp, menu rows (47, 24 Dec): the mods' rows are no longer in the BACKSTAGE lists themselves but in a submenu for
  each family (HCTP, SYM, or manifest menu=), 14 a page, in all five lists; a list has 14 rows and never scrolls (t45_list1). Up to
  24 rows (HCTP 9, SYM 15). No backstage mod with a row = the lists as before, node ids too
- port/src/match_types.cpp, start places (47): places 5 and 6 of a six man match get their mark as wrestlers, only where
  row.hctp > 0; the table is put back after, as before
- port/src/match_types.cpp, ApplyRowWeapons: a row's weapons lie in motion 15000 instead of 15010 only where row.hctp > 0
  (build 34); every other backstage mod keeps 15010.
- port/src/match_types.h: declarations of those calls only (5fecd799, 87d864d9, next commit); HctpDropsSound
  (dbdd3dce, build 27).
- port/src/superstar_mods.cpp, sound event hook (sub_82BEC030): HctpDropsSound call (dbdd3dce, build 27, not tested
  yet) drops the game's Play_Backstage_Ambient_* events; false with no HCTP room active, the hook then runs as before.
- port/src/jukebox.cpp / jukebox.h: JukeboxHold (82987f4e, build 26), called only by hctp/audio.cpp: 2011's match music
  muted while HCTP's plays.
- port/src/free_cam.cpp: e4730a82 hides the HUD / overlays during a door shot; reads HctpDoorSceneActive(), false
  outside an HCTP door scene.
- port/src/weapon_mods.cpp / .h (e04050a2, build 29, not tested yet): also scan Mods/Backstage/_hctp_weapons; nothing
  changes without that folder. port/src/weapons_page.cpp: leaves those weapons out of the WEAPONS page.
- Inside port/src/hctp but hooking game functions (they run in every match, so the guard matters):
  - stuck.cpp, sub_824B3A88 and sub_8218F550 (84e085d7, build 29, not tested yet): the start of a grapple, for a man stuck
    to a room object; outside an HCTP room the game's own runs as it is.
  - follow.cpp, sub_8221D480 (04310884, build 26): changes the pad word only in an HCTP room and only for a CPU being
    steered; else the game's word goes on as it is.
  - light.cpp, sub_82194BF0 and sub_82376138 (887236dc, build 27, not tested yet): the wrestlers' light. The game's own
    function runs first; ours is written over it only in an active HCTP room with a 'light' line; else its result stays.
- **Build 47, for every backstage mod's row, not only HCTP's (nothing without one installed):** port/src/backstage_rows.h, arena_mods.cpp / .h:
  - 0648fbb0: layout= higher than 1 leaves the mod out; a row whose world or arena.pac is missing is left out and named in the log.
  - 79fce978: a row with a gimmick= code that is taken, not 4 characters or without its gimmick.pac is left out; rows without that line as before.
  - a40d871e (match_types.cpp too): no such row in a match session's lobby or match; stock rows aren't touched. Test aid SVR2011_TEST_BACKSTAGE_ROW allows it.
- **Build 48 (253a49ac to 418562bf; built, not run):**
  - frame_rate.cpp (253a49ac): a slow frame's further updates call the room too, only with HctpInRoom().
  - match_types.cpp / .h (1cc60f94, c265be1c): ForgetMatchCameraSnap, called only at an HCTP room's load; HctpOnlineWord, declared, not called yet.
  - mod_travel, arena_mods, mod_transfer, online_mods, online_rules (be605579), online_files.cpp (d8aa5ab1): a backstage mod is never sent to another
    player; the note under PORT RULES only with a usable one. online_rooms.cpp / .h (467d1e6c): rooms online only when agreed, false for now.
  - weapon_mods.cpp / .h, weapon_places.h (19c475a3): the 42 places are the room's in its rooms, else the player's, set at every match load. New hooks
    sub_8227ED88 and sub_8227C660: nothing without a room's own weapons folder.
  - **ring_rules.cpp (418562bf): heap 40 is 8 MB instead of 4 in EVERY match, not only in the rooms** (Main's yes, 24 Dec).
  - camera.cpp hooks sub_82398678 (de0d43ee): the stick's way, only in an HCTP room.
- Not core's: script_input.cpp (9b57ff5d, the EXTRA_PAD test aid, env-gated); no_mods.h and rtwm_streak.cpp (merges
  from main).

## The user's fourth list (user_feedback_1223.md) on build 37 (23 Dec)

From the user's own play (05:55-06:07, no critical errors) and 8 hidden matches of mine with mods_b36, 0 critical
errors. All of mine are AID ONLY (SVR2011_TEST_HCTP_IDLE1; the COM still walked and struck at times). 60 fps, in-between
frames off (the user's setting too); with them on: not run. Sheets: runs/keep/user/b37_ride_*, b37_box_sheet,
b37_pole_sheet, b37_show_sheet, b37_fount_sheet.

- **2, the whole screen flickers: reproduced; it is the camera, not the light.** 640 unbroken frames per vehicle.
  - A [L]: the match frame number sometimes goes up by 2 (no update line for the one between). The picture then shows
    another view for one frame: bike 1765 and 1898, forklift 1612 and 1921 - 4 of 4. No full jolt in the cart run or in
    640 frames of walking, which had no such gap. [G] HctpCamera did not run on that frame. The user's frames over 18 ms
    bunch up while riding (11, 7, 14 per 5 s on the bike; mostly 0-3 elsewhere): [G] the likely trigger.
  - B [L]: the camera's aim is the men's mean body point, not eased. Hit by the bike (act 3372) the COM's body point
    flips 9-14 units; the picture jumps one update later (1794, 1799, 1802; correlation 0.79 on the bike, about 0 on the
    forklift and cart).
- **2, the man jitters [L].** A change of the riding act snaps his pose: up to 6 units in one update, median 0.1. Bike in
  t37_bsit (played): 28 changes in 450 updates, 21 of 22 jumps within 4 updates of a change. Forklift: about half its
  jumps are not at a change (open). Cart: steady pushing is smooth. Man against vehicle: not measured (not in the log).
- **4, box position: the fault is confirmed.** The box sits back over the front wheels, in the lift's body and against the
  driver; the forks stick out empty before it.
- **4, new boxes: they come.** Tipped off 06:32:59, new 06:33:05; tipped 06:34:25, new 06:34:33. The user tipped one and got
  none; whether they drove its box place into the zone (x 218-238, z -371..-311) is not in their log.
- **7, pole: confirmed.** On top X does nothing (240 updates). Y starts 12810 at the foot: his head goes from 82.7 up to
  about 18 up within some 25 updates, and the jump plays down there. Twice of twice.
- **5, shower: no falling water seen** in 9 pictures over about 4 s with the COM in it (12686). A small blue splash at the
  start, and a second one over by the toilet. Draw commands with a null object are skipped from the moment the act starts
  until it ends (55,000), as at the steam and in rooms 35 / 36. [G] the missing water is among them.
- **1, fountain:** water in the basin and small splashes in the bowl; no jet or falling water in the pictures, but part of
  the fountain was out of view. 1.7 million skipped commands in 28 s.
- **1, loud fountain [L].** Ambience 1.85 plus a water layer 1.24 in rooms 35 / 36; place sounds 0.20-0.25, music 0.88.
- **6.** The user confirms the limb jitter is fixed.
- Also seen: the COM stood inside the shopping cart while it was pushed.
- Played in the user's match without aids: into the crate, toilet, a locker, the shower; truck climb by the player and the COM.

## Passive-opponent tests: what the HCTP rooms need (for the Testing chat), 23 Dec

Measured on builds 34-38 unless marked. Positions are world x, z (floor y -0.2; upper floor of room 30 y -30.3), good to about 2.
- **Opponent:** stands still, never strikes, reverses, whips or pins, but takes every move and gets up by himself. We use `SVR2011_TEST_HCTP_IDLE1=1` (debug exe). Results are "AID", never "played".
- **Whip:** grapple at 8-10 apart (right stick up), then hold the left stick the way he must go and press B. He goes in one of 8 directions only. "Way" below is world (x, z); the stick must be turned by the camera.
- **What to wait on:** the log notes and the `u` rows of the update log (`act=`, `pose=`, `pos=`; note lines are in brackets below). Before a whip: both on their feet (idle), his `pose` not down or getting up. After it: `pose=whiprun`, then the act named below within about 90 updates (60 = 1 s).
- **Check the object's state before every throw:** the note "whip: fighter 1 meets <name> ... object state N". 0 = untouched; 2 on 206, 209, 319, 340 = already down, so a miss proves nothing (cost us 8 throws).
- A step whose state never comes is NOT RUN, not a fail. Fail = he met the object in state 0 and nothing took him.

**1. Lockers a and b** - row "TRAINING ROOM (HCTP)", mod hctp32, room 32
- Where: a = 400_0 at (100.3, -447), b = 400_1 at (112.8, -447). Both behind the breakable wall 430_9 (x 93-168, front z about -409), TV 435_10 before it at (103, -413).
- Step 1, open the way: him at about (100, -395), way (0, -1), again until the wall note has gone from state 0 over 1 to 3 (two hits). The TV may take him first; then repeat.
- Step 2: whip him on through the gap. Seen working: b from (81, -392) way (+1, -1); a from (102, -406) way (0, -1).
- Wait: act 12671 ("shut in a locker", "is shut in 400_1") -> held at tick 92 -> act 12672 ("comes out of a locker") about 190 updates after 12671 -> pose idle.
- Pass: 12671 then 12672 once at each locker, he ends on his feet before it at about z -428. A second throw at the same locker must NOT take him (its door is off: HCTP's own).

**2. Into the crate** - row "BACK ENTRANCE (HCTP)", mod hctp30, room 30, ground floor
- Where: 207_8 at (249, -452), open side x 242, z -463 to -441.
- Him at about (210, -461) to (214, -452), thrower beside him, way (+1, 0) exactly. A diagonal whip gives act 12504 instead (climbs its side): right in itself, but not this test.
- Wait: act 12632 ("thrown into the crate") -> held at tick 168 -> act 12514 ("climbs out of the crate") about 420 updates after 12632 -> about 300 updates later on his feet at about (225, -450).
- Pass: that order, crate and lid drawn the whole time, no limb stretch. Optional second use: the crate takes the next man about 900 updates later.

**3. Pipes 209** - row "HCTP BACKSTAGE", mod hctpworld (doors lead on), room 30, upper floor
- Where: 209_11 at (158, -544.5), y -30.3. BOTH men must be up there: a man on the ground runs below it ("above or below it").
- Getting up: player by the ladder at (225, -488); or door 204 at (255, -538) down to room 31 and back by door 205: stand at (205, -419) in room 31, press Y, wait for room=30. A passive opponent does not climb by himself: he came up with us through the doors, or place him.
- Seen working: him from (172, -535) way (-1, -1) and from (138, -528) way (+1, -1). Keep off the railings 206 (z -503 to -513) and the barrels 218 (135, -516).
- Wait: "209_11 knocked over" with act 12515 ("knocked a prop over") -> "209_11 hidden" about 1.5 s later.
- Pass: both notes on the first throw in state 0, lead pipe left on the floor. Pictures 0.3-1.5 s after the fall show the fade; up to build 38 it turns white (potential fix in 39).

**4. Trailer (the big truck)** - row "PARKING LOT (HCTP)", mod hctp31, room 31
- Where: 317_6, the trailer's side at about x 49, z -467 to -338. The men stand on its +x side.
- 4a, throw: him at (89, -448), way (-1, 0) (seen working: sticks 44 updates later). Wait: act 12217 or 12210 ("stuck: fighter 1 sticks to 317_6") -> "stunned, act 12210 (1)".
- Then grapple him where he sticks, from close by, before the note "recovers from an object" (about 160 updates after he sticks): walk after him at once.
- Pass: act 12678 on both men ("is thrown into the trailer"), standing together at the trailer; about 302 updates later the thrower is free and the other man lies there. Fail: it plays with the thrower far away (the user's old report). Left alone: he recovers and stands again about 300 updates after sticking, also a pass for that half.
- Seen: the sticking and the recovery (AID); 12678 only in the user's own games on builds 27 and 31, never in a test.
- 4b, climb (no opponent needed): player from about (80, -395), run (LB) at the truck's side; seen starting at (56, -416). Wait: act 12823 -> about 170 updates -> idle on the roof, y -34.6. Pass: he ends on the roof. Not where a car or barrel is in the way.

## Build 40 (exe 71489dce80a2, mods_b38), 23 Dec: ALL AID, not offered; the camera is worse than 37

One hidden match on 40 and one on 37 with the same script (room 31, AID, 640 unbroken frames each), 0 critical.
- The dip (39's bob) is gone: no picture drop that slides back in 640 frames.
- NEW, a nudge sideways: at u 1537, 1669, 1932, 1957, 2066 the picture moves 4-7 of 640 pixels and slides on for up to 5 frames.
  37's quiet walk (first 180 frames) has no such slide. Pass mark (no larger than 37's quiet walk) not met.
- In the log: 96 lines with a raw aim hop over 3 in 14,931 updates, 92 with nobody jumping, nearly all about 5.0 and level.
  After the hop the aim is the men's middle, before it is 5 beside it: one man's kept offset is about 10 out [G: `kept` in camera.cpp].
- A few single steps of 32-53 pixels sideways in 37's run (u 1505-1627) are not looked into; repeated patterns can fool the measuring.
- NOT RUN on 40: a throw inside the frames (the opponent was too far off), every ride, and all other rows (Main: stop if it bobs).

Rest of the rows, run after the camera row (one match each, 0 critical; the first cart run was stopped by its clock and is replaced by t40_cartin2):

| row | run | result against 37 / 39 |
|---|---|---|
| truck edge, room 31 | t40_truck | half fixed: always gets down now, but 660 -> 667 after one update ("0.0 down: no damage") in walk, run and whipped COM; 1 right (COM in act 3950: 660, 676 after 33.3, 27 of 120 per part). Bad when he was exactly on the floor (y -34.50) the update before 660, good when already dropping (-34.42) |
| edge, room 30 | t40_fall30 | same split as 39: walk off wrong (y -30.30), run off right (-30.19; 30.1 down, 676, 27 per part) |
| pole, climb down | t40_pole | NOT fixed, 39's numbers: body y +52.2 at the 1700 -> 20500 change, on the floor 10 updates later |
| pole, X | t40_pole | right: from the top, 676, 27 per part, 2 of 2 (one of them the forced jump after the wait) |
| bike: grab and throw | t40_grab | 1 catch in 2 reaches. FAULT: at the end of the throw (u 3203) act 12689 -> 20500 and he is put 115 away, on foot at (142.2,-428.3), the bike loose at (72.6,-336.5); on 39 3 of 3 throws ended in 12940 on the bike. Cause (core): the ride counted 76 updates while the match made 82 (slow frames update twice), so this is luck with slow frames, not new in 40; potential fix committed for 41. The thrown man snaps back 17 at the same update. Car contact: not run (no car near) |
| bike: ride | t40_ffbike | rider steady as on 39 (0 bone jumps; 37 had 26), camera steps even, 0 drops |
| COM into the cart | t40_cartin2 | NEW, works: 3 of 3 with him in front of the cart (stick down 12966, up 12967 twice), 4 per part, rides on in 12971, falls out; 5 shoves with him beside, behind or attacking missed |
| shower, valve steam, exhaust | t40_show, t40_steam, t40_exhaust | shown now, timing right, but all drawn with the wood splinter picture (brown); green glow gone |
| fountain | t40_fount2 | jets steady, no puffing in 10 pictures at two places, but made of hard-edged square pieces (both effect rows: converter fault in mods_b38, no copy had its texture; next set mods_b40) |

"a render command's object was gone" (object 00000000), last logged count: fountain 565000 / 526000, forklift 179000, valve steam 57000, shower 42000; none in truck, room 30 fall, pole, bike and cart runs.
Not run: car reaction to a throw, a ride without the aid, the see-through on railings, pipes, sandbag, lions, cardboard.
Sheets: `runs/keep/user/b40_{walk_nudge,truck_sheet,ride_bike,cartin_sheet,shower_sheet,steam_sheet,exhaust_sheet,fount_sheet}.png`.

## Build 39 (exe 380f1d2fcbd0, code 4f8aad7b, mods_b36), 23 Dec: NOT for the user, three things are worse than 37

Thirteen hidden test matches, 0 critical. All with the AID (a COM meant to stand still) but the arena, so nothing here is "works as played".
Pictures: `E:\SvR2011 Work\hctp\runs\keep\user\b39_*`.

| Row | Result against 37 | What was measured |
| --- | --- | --- |
| Rider's jitter (bike, forklift, cart) | better | bone jumps over 1.5: bike 26 -> 0, forklift 23 -> 0, cart 0 |
| Camera while riding | one-frame jolts gone, but WORSE by a new bob | the aim jumps up 5.6 for one update (hips read at his feet), picture drops 10-22 of 400 pixels; 13 / 18 / 28 times in about 2,300 updates, walking too. Potential fix b6652316 |
| Truck, room 31 | WORSE | over the edge: 660, one update later 667 on the roof, no damage; about 12 times before he got down. Same on room 30's roof walking (1 of 2) |
| Falls, room 33 | better | ledge walk, ledge run, roof walk: 660, 676, hurt, 3 of 3. Room 30 running: right |
| Damage of a hard fall | open | takes all health: 120 -> about -2 on every part. Is 31 HCTP's health or 2011's record value? |
| Pole, X | better | jumps from the top, 676; by himself after about 640 updates; 2 of 2 |
| Pole, Y | better, with a new fault | climbs down, but at the foot he is 52-60 under the floor for 10 updates and the camera dives (u 1373-1382) |
| Forklift crate | better | clear of the lift, tips off, new one twice (lift at 208 -369, on the floor grating by the green doors) |
| Bike grab | better | 3 of 6 presses (36: 2 of 8, 37: 1 of 14). Dragged past a car he is inside it; thrown at it, no reaction |
| White fade | better (fixed on drums and fence) | floor through a black drum 95 beside 150 (38: 170 beside 140); falls go out evenly, no flash |
| Ordinary arena | same | 4 pictures each by eye, median 16.7 ms |

NOT RUN: whipped off the truck, railings, pipes, sandbag, lions, cardboard, two drums in a row with a man behind, thrown from the
bike into the fence or the drums, a ride with no aid, in-between frames on. Still there from 37: green glow at the forklift's back,
no water in shower and fountain (mods_b38).

## Build 38 (exe cbc86479c453, code 05df40d3, mods_b36), 23 Dec: white fade NOT fixed

Its one change (the light on faded objects) does not help. 7 HCTP matches and 2 arena matches: no crash, limb check 0 stretches in the 7.
Sheets in `runs/keep/user/`: b38_fence_fade, b38_drums_seen, b38_drums_fall, b38_pipes, b38_arena_38_37 (`_sheet.png`).
Seconds are read when the picture is asked for; the picture itself can be up to about 0.3 s later.

| test | run | how | result |
|---|---|---|---|
| fence 319 fading | t38_fence | AID | FAULT: grey to 0.82 s after the fall, white at 0.95 s, then thinner, gone by 1.88 s. Same as build 36 |
| drums 340 see-through | t38_fade | AID | FAULT: they brighten the floor behind them by about 28 to 30 on both sides (148 -> 176, 135 -> 164); a black drum (53 when solid) should darken it. Solid again when the man steps out |
| pipes 209 fading | t38_rail | AID | fall at the first throw, lead pipe left. FAULT: white as they fade |
| railings 206 (both) | t38_rail | AID | fall and vanish after 1.2 s; the fade itself was out of the picture |
| "hctp: faded object" lines | the 7 HCTP matches | - | none |
| the rest of the picture during a fade | t38_fade, t38_fence | AID | men, cars, bike, ground, solid objects keep their light. Steam or water during a fade: not seen |
| ordinary arena, 38 beside 37 | t38_arena, t37_arena | scripted | same look, the same 924 error lines on both |
| lockers | t38_lockP | played | not run: the COM beat the player first (the TV 435 took the COM once); back to the menus as it should |
| into the crate (12632) | t38_crateP, t38_crateP2 | played | not run: no straight throw before the player lost, twice |

Cause, by core: the faded object is added to what is behind it instead of blended (28b142c5, for build 39, potential). The drum figures fit that.

## Build 37 (exe 5eaec76622f8, code f11e6700, mods_b36), 23 Dec

8 matches: no crash, limb check 0 stretches. Health: one figure per hit (the four values go down together; they only drift apart near 0 and below).
Every hit has its "damage:" note once, health goes down once, in the same or the next update, from the man hit; the other man loses nothing. Ordinary blows afterwards take health from the right man (t37_throw, t37_cart, t37_bsit2).

| hit | run | how | note (head / body / arms / legs) | health |
|---|---|---|---|---|
| thrown off the bike | t37_throw | AID | 6 / 14 / 0 / 0 | 120 -> 112, 1 of 1 |
| cart shoved | t37_cart | AID | 4 / 4 / 4 / 4 | 120 -> 119, 1 of 1 |
| cart sent off | t37_cart | AID | 4 / 4 / 4 / 4 | 118 -> 117, 1 of 1 |
| cart rammed | t37_ram | AID | 4 / 4 / 4 / 4 | 1 each, 3 of 3 |
| COM's blow at the man on the bike | t37_bsit2 | played | 2 / 3 / 1 / 1 | 113 -> 111, 1 of 1 |
| COM's blow at the forklift driver | t37_bsit | played | 2 / 4 / 1 / 1 | 95 -> 93, 1 of 1 |
| COM's blow at the cart holder | t37_csit; t37_cart | played; AID | 2 / 4 / 1 / 1; 3 / 2 / 1 / 1 | 0 -> -3; 120 -> 119 |
| into the crate (12632, 12514) | t37_crate | AID | - | works: 2 whipped in, 2 more ran in, each held and climbed out |
| lockers a and b (12671, 12672) | t37_lock | AID | - | both work once each, then no more (their doors are off: HCTP's own) |

Pipes 209 (t37_pipes, AID): fell at the first throw, gone after 1.5 s, lead pipe left; the 8 throws after that met pipes already down (the test order's fault, not the game's).
Not seen on 37: the look of the pipes' fade, into the crate and lockers in a played match, grapples on the roof of room 30, a crate throw in the same match as a ride hit. Known fault: objects turn white as they fade (potential fix in 38).

## Build 36 (exe 3aecfb95c885, code e7897b8a, mods_b36), 22 Dec

"Played" here and below = started from the menu, no aids, the COM on its easiest setting (DIFFICULTY EASY, CPU tab turned down).
Sheets in `runs/keep/user/`: b36_throw, b36_ram, b36_toilet, b36_crate (`_sheet.png`). No crash and 0 limb stretches in the first 23 matches; t36_half31b: no crash.
The damage faults have one cause in the core (fixed in build 37).

| test | run | how | result |
|---|---|---|---|
| throw off the bike | t36_throw | AID | 2 throws, he flies off and lands clear. FAULT: the note "takes 6 / 14 of him" is written, his health stays 120 |
| bike, look | t36_throw | AID | whole, wheels in place, he sits right |
| cart: ram | t36_ram | AID | 12516 on him in 3 of 7, also right at the start of the run-in. His health stays 120 |
| toilet | t36_toilet | played | one pass (12676, 12677), out on his feet, no loop, door there in all 14 pictures; no health lost in it |
| crate, side | t36_crate, t36_crate2 | played | 12504, 4 of 4 (all diagonal), 3 health each. Into the crate (12632): not seen, no straight throw came about in t36_crate3 and 4 |
| COM climbs, Times Square | t36_climb33, t36_upper2 | played | follows up the ledge 2 of 2; both walls to the top 1 of 1, beside the player after 11.8 s |
| lockers | t36_lockr, lockr2, lockr3, lk1-lk4 | played | not run: no throw. They are behind the breakable wall 430; the player lost or never got there |
| lid upstairs, room 30 | t36_lidb | AID | lies flat on the floor, picked up and held (b36_lid_sheet) |
| railings 206, room 30 | t36_rails2 | AID | both knocked over and hidden about 1.2 s later, once with 12515 on him, once by his running strike. No picture of it. Pipes 209: not run |
| fence 319, drums 340, room 31 | t36_half31b | AID | the fence does fade out (2.1 s after the hit). FAULT: it jumps from grey to bright white as the fade starts, then thins out (b36_fence_fade_closeup, b36_halffade_sheet). Drums gone after 1.25 s, they had rolled out of the picture |
| limbs | t36_limbs30, t36_roof30 | played | 3 grapples near the crate and the railing, falls over the roof edge: 0 stretches. Grapples on the roof: not run |

## Build 35 (exe 42920a883b18, code f2a0c33d, mods_b35 / mods_b36), 22 Dec

Use it with mods_b36: with mods_b35 the bike's front wheel leaves the fork. Start script `tmp/user_play35.ps1`, hidden start check passed (main menu, no crash, save unchanged). Limb check: 0 stretches, no crash in the matches below.
Sheets: b35_rides_hits, b35_bike_lid, b35_cart_ram, b35_ram3, b35_ram4, b36m_wheel, b36m_drag, b36m_halffade (`_sheet.png`), b35_wheel_closeups, b36m_wheel_closeups.

| test | run | how | result |
|---|---|---|---|
| COM drives the forklift | t35_fork, t35_bsit3 | played | works: 8 of 8 points, 618 units, gets off. Getting stuck: not seen |
| COM hits the forklift driver from 21 behind | t35_bsit2 | played | works 1 of 1. From the side: not run |
| COM rides the bike | t35_fork | played | rides 8 of 8 and gets off; caught and threw the standing player once. A lying man near its line: not run |
| COM hits the bike rider | t35_bsit3 | played | off the bike, by the game's own act 360 |
| bike: front wheel, mods_b36 | t36_wheel, t36_bike | AID | stays in the fork and turns with the bars; drag and throw fine. One hand short of the grip for a moment |
| cart: shove, send off | t35_ram4 | AID | 12516 on him, he stands clear of the cart |
| cart: ram | t35_ram5 | AID | hits a man for the first time, 1 of 2 |
| can upstairs, room 30 | t35 | AID | picked up. Lid: not run |

## Build 34 (exe d727b3ba5cb8, code 799faed8, mods_b34), 22 Dec

Correction: the health losses below at a rider, a driver or the cart holder (51 -> 49, 109 -> 105, 23 -> 21) are no proof of the right amount; on builds 34 to 36 those blows did not carry HCTP's damage.

No crash. Sheets in `runs/keep/user/`: b34_crate, b34_hits_rides, b34_bike, b34_cart_truck_weapons, b34_fade_locker, b34_ram_ext, b34_carthit (`_sheet.png`). "Potential fix for 35" = in build 35, not run yet.

| test | run | how | result |
|---|---|---|---|
| crate, held | t34_crate | AID | works: drawn and shut in both holds and after |
| COM hits the bike rider | t34_bsit | played | works: 12516 plays, bike loose, hp 51 -> 49 |
| COM hits the cart holder | t34_csit3, t34_csit4 | played | works 2 of 2: 12516 plays, cart loose, hp 109 -> 105; once cut by his next blow (fine) |
| COM rides the bike | t34_rides | played | two laps, gets off, catches and throws the player twice. FAULT: keeps reaching at a lying man (potential fix for 35) |
| COM drives the forklift | t34_rides | played | FAULT: 4.8 in 2950 updates (potential fix for 35) |
| COM against the forklift driver | t34_bsit | played | knocks him off; 12970 in three parts, ends lying on the floor, hp 23 -> 21 (upside down at its start is HCTP's own). FAULT: from 21 behind he strikes air (potential fix for 35) |
| bike: front wheel | t34_bike | AID | sits in the fork, turns with it. Wheels do not roll, no lean (35). Parked bike not solid (potential fix for 35) |
| cart: shove, send off | t34_cart, t34_ram | AID | 12516 on him each time, the sent cart stops at him. FAULT: his legs or all of him inside the cart (potential fix for 35) |
| cart: ram | t34_ram | AID | 12960 plays with LB held, 3 times; no hit on a man: twice at the edge x 249, once missed |
| truck, room 31 | t34_truck | played | works 2 of 2 by running, hands at x 48.7-48.9 (edge 48.9), COM follows. Stick held: not run |
| weapons lying | t34_weap, t34_weap35, t34_ram | AID | cans rooms 30, 35 lie on their side, are picked up, swung, put down; extinguisher room 34 the same (lying not judged). Lid upstairs room 30 looks about 1 above the floor (HCTP's table; potential fix in mods_b35) |
| fallen objects | t34_fade31, t34_lock | AID | drums 340 gone after 1.25 s, fence 319 after 2.1 s (HCTP's times); the fading itself not seen. TV 435 stays |
| locker b | t34_lock | AID | held, out; by log only |

Limb check: 0 stretches in the matches above. Not run: lid and weapon 9 pick-up, chair, railings 206 and pipes 209 fading, bike drag and throw with the new wheel, forklift box at the top of the lift, crate hold, toilet and locker played.

## Build 33 (exe 2d0cb15d5fe3, code 530ede12, mods_b33), 22 Dec

Start-up runs t33w, t33a-d (rooms 30-36, fountain): no crash. Limb check: 0 stretches in the 17 matches below.
Sheets in `runs/keep/user/`: b33_truck_crateside, b33_rides, b33_held, b33_seethrough, b33_bikethrow, b33_cartshove (`_sheet.png`).

| test | run | how | result |
|---|---|---|---|
| truck, room 31 | t33_truck | played | works 3 of 3 (2 runs, 1 stick held), top y -34.5 after 170 updates, COM follows; hands 2.7 or more short of the edge |
| crate, diagonal whip | t33_crate | played | 12504, 2 of 2 |
| crate, held | t33_crate2 | AID | in 12632, body stays, out at 419, second use after 1267; FAULT: crate not drawn from the hold to the climb-out. Grapple within 1.5 s: pressed too late, not settled |
| toilet | t33_toilet2 | AID | one pass, held, out; nothing through the door. Played (t33_toilet): not run, player lost |
| locker a | t33_lock2 | AID | held, out; nothing through the door. Locker b not run. Played (t33_lockr): not run, player lost |
| COM against the forklift driver | t33_sit | played | hits him, 12691, 2 of 2; boards again |
| COM against the cart holder | t33_csit | played | FAULT: hit act 12516 replaced by 12951 in the same update (potential fix for 34, ca14bba2; the bike has the same) |
| COM against the bike rider | t33_sit | - | not run (player lost); waits for 34 |
| bike: on, go, brake, back, off, again | t33_ride | AID | works; FAULT: no front wheel |
| bike: reach, drag, throw | t33_ride2 | AID | 1 catch in 3 reaches, 12687, 12688, 12689; throw does no damage (known) |
| cart: take, push, run | t33_cart | AID | works |
| cart: shove, send off | t33_cart2 | AID | 12516 on him, 1 of 1 each, when he is straight ahead; the cart passes through his body. Near a wall the man ends standing in the cart (t33_cart; potential fix for 34) |
| cart: ram | t33_cart2 | AID | 12960 plays; not run against a man (my aim) |
| see-through objects | t33_see30/31/32/35 | AID | all fade and come back; lions show inner faces, tower leaves faint slabs, 202 switches at its box edge (HCTP's own) |
| fallen objects | t33_see30/31 | AID | boxes 202 stay; drums 340 hidden after 1 s (HCTP's own, fade in 34) |

Not run: grapple at the parked forklift (feet after a push-out), forklift box at the top of the lift. No climb nobody wanted was noticed.

## Build 32 (exe 8ec0ec1fd6cd, code 1e02bdee, mods_b32), 22 Dec

- Start-up run s32 (COM standing still, AID): rooms 30, 31, 34, 33 through doors 204, 206, 209, one climb to -60 in room 33; no crash.
- Point 1 (limbs), the wall route in room 30, played, menu-started, normal COM:

| run | standing/walking updates at the walls | stretches | body off his place, max | foot under the floor, max |
|---|---|---|---|---|
| l31a, build 31 | 2768 | 35 | 12.5 | 5.0 |
| l32b, build 32, SVR2011_TEST_HCTP_LIMBS=1 (physics on) | 1419 | 20 | 11.5 | 4.2 |
| l32a, build 32 as it is | 1500 | 0 | 0.0 | none |

  Elbows, hands and head in l32a stay at normal distances from the body. Left over in l32a: one pair move, act 8030 (pairdriven), man 0, u 4290-4302 at (238,-423), hip at floor height, a foot 6.8 under it.
  Not covered: roof edge, rooms 31 and 33 at the walls (all three matches ended first), pair acts and throws beyond that, and NO pictures of l32a (pictures are taken only at a fault). One match. Sheets: `runs/keep/user/b31_limbs_l31a_sheet.png`, `b32_l32b_sheet.png`.

- Point 1, second match on build 32 (l32c, AID: COM standing still between his acts; menu-started, rooms 30, 31, 34, 33 through the doors): 0 stretches in 13611 standing/walking updates at the walls (room 30: 4919, room 31: 2241, room 33: 6451), body off his place 0.0, no foot under the floor. 100 timed pictures of both men near the walls, all looked at: limbs natural in every one; six in `runs/keep/user/b32_limbs_good_sheet.png`. Moves played: 13 whips (8030), 25 clinches (12225), strikes. NO lift or slam, no throw into an object. Roof edge not covered. No crash.
  Left over, foot 6-8 under the floor for 3-7 updates, man 1: u 18576-18582 (room 31) and u 22519-22525 (room 34), each 2 updates after "free place ... in a wall" (core's push-out fault, potential fix in build 33, as l32a u 4290); u 18445-18447 and u 18514-18516 (room 31, act 3283) have no such note: per core the parked forklift pushed him out (x 174.02 is its edge), the same fault; potential fix 6f512893, build 33, not run.

## Build 31: the user's own match (22 Dec, 15:16-15:23), read from the log

Log: `runs\keep\user\userplay31_game.log` (scratch). Two matches from the menu, no aids, no crash, closed from the pause menu. The user's words are in `user_feedback_1222c.md`; this is only what the log adds.

- Point 1 (limbs): REPRODUCED on build 31, played, normal COM, menu-started, no aids (s31_1): room 30, player at the railing (214,-416), act 20500 (just standing), u 4759-4971, body up to 9.5 from his place, a foot 2.1 under the floor; picture at u 4829 shows him folded onto his knees (`runs/keep/user/b31_limbs_s31_1_u4829.png`). The COM had it at (236,-419), u 9315-9358, foot 5.1 under the floor. Cause per core: 2011's limb physics caught on thin walls; fix 00233167, build 32, not run. (An earlier version of this note said knees and feet stay steady: wrong, only one-update jumps had been looked at.)
- Point 1, the wall route on build 31 (l31a, played, menu-started, normal COM, no aids; the base for build 32): 35 stretches in 12871 updates, both men, all in room 30 (railing z -416..-431, cage side z -478..-496); body up to 12.5 from his place, a foot up to 4.3 under the floor. Pictures at 25 stretches; in several the player sits or lies folded on the floor while in act 20500 (`runs/keep/user/b31_limbs_l31a_sheet.png`). Roof edge and room 31 NOT RUN: the player lost the match first. Check: blend 0, not in the first 20 updates after an act change.
- Point 5 (leaning): only the crate (207_8) and the trailer (317_6) use the stuck act 12217 -> 12210, once each, and both were grapplable (0.6 s and 1.4 s after the stun began). Every other object he was driven into plays 12515.
- Point 6 (room 33): the COM reached the lower ladder at (137,-480) twice and never started climb 12669; both times "the climb ... didn't come off - not again for 300 updates". The player climbed it from the same spot twice. My two build 30 matches had the COM up it 2/2, so it is not reliable.
- Point 7 (toilet): one throw. Act 12676 ran 506 updates (8.4 s) until our 12677 let him out.
- Played by the user without a crash: doors 202, 203, 204 (twice), 206, 209; switches 208_9, 208_10; valves 210_12, 215_15; shower 420_4; locker 400_0; electric box 12679; crate and trailer grapples; falls in rooms 30 and 33.

Smoke run s31i_1 (COM standing still, AID): can at (92,-453) picked up, swung, dropped; mid grey, ribs visible. Door 204 with both men. A beside the motorbike does nothing.

## Prepared for the build after 41 (23 Dec; nothing here has been run)

**Order on build 42 (core, 23 Dec; HEAD 44d902ba asked for, mods_b43):** 41's plain list with the walk without the aid, against 37; the camera, what changed since 40, one ride, one short match with the normal opponent; then the new: throw distance and landing (G), pole foot (E), taxis (D), 3 / 4 / 6 men (B), weapons hidden in doors (A), VS picture (J), normal moves off and on (I), music after the match (H), "match over word" (K), strike by a wall (L), sound log (M).

- A, weapon through a door (fe597739), played: `E:\SvR2011 Work\hctp\tmp\next_src\weapondoor.py`. Can lid at (258,-30,-525) beside door 204, room 30 -> 31 and back, a picture every 0.35 s of the exit act; reads the notes "not drawn", "drawn again", "is gone", the weapon in his hand before and after, and a swing in the next room.
- B, 3 / 4 / 6 men (2af18a9e): `played_start.ps1 -Menu "TRIPLE THREAT" | "FATAL-4-WAY" | "6-MAN" | "TWO ON TWO"` (new; waits for "match: rule 7", the default is the old one on one route). `next_src\people.py`: who stands where, the nearest pair, anybody at the cage panels.
  1. mods_b40 (2 places): each submenu without the HCTP row, "not offered for N people" three times. 2. 15 places (set not made yet): three, four, six. 3. First 6-man: memory, load times, every failed or "not made" line. 4. In one session: stock 2 on 2, 3, 4, 6-man in the row's area, an HCTP match, the same four again; weapons, start places and room compared. 5. No HCTP mod: the rows as before.
  Open: leaving a match for the menus by pad in the same session (needed for 4) is not in the kit yet.
- C, the TV and the cardboard box with HCTP's own motions (weapons chat): mods_b42, build after 41 only, after mods_b41 alone has been pictured. `next_src\handweapon.py`, AID, `SVR2011_TEST_WEAPON_MOTION_TRACE=1`; TV in room 32 (`SVR2011_TEST_HCTP_WHIP=435_10` knocks it down), box in room 30. Lying, held, walk, run; X from 10 and 7 away, running X, X over a lying man, B; per strike both men's acts, his health before / after, the trace lines, pictures.
  Look for "weapon motions of type 15 from the room's set"; no "steel chair's instead" for grip 15. HCTP's hits in 60 Hz updates: 15120 14-24 of 50, 15110 18-62 of 92, 15150 30-38 of 76. Damage 2.0 / 1.0 are guesses. Open: A to drop, and the door trip (test A's script).
  Memory (Main, via the weapons chat), in C's first TV run: `SVR2011_TEST_BANK_COPY=1` (is the room's GMGB bank among the banks copied into heap 42, the sum against 36 MB) and `SVR2011_TEST_HEAP_LOG=1`; then the worst case: hctpworld, long move sets, 2, 4 and 6 men; the same on mods_b41 as the control. `tmp\memcmp.py <run> <run>` compares two logs. mods_b42 never on build 41.
- D, mods_b43 (= mods_b42 + Times Square's four cars), only for a build with 0153b849, never 41 or older. It replaces mods_b42 in A-C; mods_b42 only to tell the cars' faults from the weapons'. Memory check with b41 as the control first (world + about 0.5 MB over b42, hctp33 + about 0.9 MB).
  Room 33: lane z -465 only the black limousine; -422 and -378 change between red, white, limousine and estate; never two cars in one place, none left at the lane's start.
  Taxi explosion (HCTP's own, never tested): a man goes down on a car's roof; one tyre on the road after it, two at most in all.
  Core's details: played, `next_src\taxi.py` (up a pole by the lanes, X on top, until a taxi blows up; the helicopter is the other way). Log "taxi: ... blows up ..., by fighter N", then "taxi: the blast ... has fighter M ...: 12015" (660 above y -3) for the other man within about 65, the limousine 131; none for the man who set it off. The wreck flickers about 2 s, fades, a tyre stays, a taxi drives again later. 515 and 525 always the limousine; about twice as fast as on 41; they stop for a man or a taxi ahead; nobody walks through one.
  Unpacked objects: hctpworld 4143 -> 4663 KB, lone hctp33 2142 -> 3014 KB, limit unknown; if it doesn't fit, tell hctp-effects (the records could share models).
- E, pole's foot and bike seat (core's second potential fix, `tmp\polefoot.py <run>`): body y between -10 and 0 for the 12 updates after 12670; no jump at updates 8-10 after it; the bike seat steady at each act start (same code). Send core the log lines "root blend: taken at once, elapsed A of B, height C -> D, transition ..." with the result, also when it passes: "transition N of M" confirms the cause, "none" means something else. Rows: pole, ffbike, grab.
- F, getting off the bike: no view step at the first update of 12947 (`zeros.py`, `hops.py`).
- G, bike throw as far as in HCTP (re_play_rules.md 10.2b; `tmp\b41_far.sh`, `thrown.py`), bike moving, open ground, his LOGGED PLACE from t=45 of 12689 to where 443 begins (core's corrected marks): forward 19.3 + 32 x the bike's speed, 18 aside; at speed 0.65 44 straight, at 0.43 38, 3 either way; A held or let go the same; on the road after 12 updates (log "ride: the thrown man is on the road, N updates after he was let go": N = 12), stopped after about 34; his body's jump at 443 under 1 with the bike moving, a mark of its own (2.6 on 39, cause unknown); slides along a wall, never into or past it; no jump when 443 starts; a car or drum answers him only from tick 82. Log "ride: the thrown man's place went N by the throw, the bike's speed was V": N about 32 x V. 41 is the "before".
- H, the music at the match's end (hctp-audio, 1dfa2f6b, not in 41; re_audio.md 13): `tmp\next_src\audio_end.ps1 -Exe -Set`, then `audiocheck.py`. 1 a match in room 30 to a pin and on to the menus: no "music pause" after the pin; at the wipe "the match is over: music and amb fade 0.5 s", "music stop (match over)", "amb stop 30 (match over)", "jukebox: let go", later "game music unmuted". 2 pause and resume: one "music pause", one "music resume" (the match's load adds a pair of its own). 3 restart, then a pin: one "music start" after the restart, the ending as in 1. 4 QUIT MATCH from the pause menu: no "music resume" on the way out (route unproven).
- K, core's log line "match over word now XXXXXXXX" (game log and update log, each time it changes): in a played match that ends, 00000000 at the start or no line, one line with another value at the pin or K.O.; one pause from the menu in the same match must write none. Send core the lines. Runs of H cover it (`audiocheck.py` prints it), plus one played match.
- L, the view at a strike beside a wall (core's potential fix in sweep.cpp, build 42). A blow at a man on the ground beside a wall (act 3940, room 31, z -457 as in t41_play41), then `flips.py`: "sweep: fighter .. crossed a wall" lines may appear, up to one an update; his body stays about 21 from his place through them, no update with body = pos; no "cam view" hop over 3 from it; he ends the act in front of the wall. Once: a running strike into a wall (as in the user's build 27 game): the wall holds him.
- M, sound log checks (hctp-audio; 1375c691 and a25722dd are first linked in build 42; with mods_b43 only 1, 2 and the floor numbers can be judged there, weapon sounds and new floor samples need the next converted set: until then "unseen"). Log only: nobody has HEARD any of it, a person must. 1 Room 36's music start line names a gain of about 3.3 dB, rooms 30-35 none. 2 "hctp: se 138.0 .. everywhere" (sandbag), also 154 (shop glass), 109 (taxi), 33.5 (room 31 car hit); the volume must not drop with d; without "everywhere" is right when the sound is an act's key. 3 Floor acts' sounds 1, 2, 3, 33 read "se 33.1" on a plain floor, not 33.0; room 30's upper floor .2; the fountain's rim or basin .6; no se 11 to 16 anywhere. 4 The "hctp: audio:" line at load ends "13 weapon(s)"; a pipe hit "se 80.0" once a hit, a drop "se 78.0" once a fall. 5 Old build, SVR2011_TEST_SOUND_LOG=1, a hit with an HCTP weapon: no Play_weapon_ line expected.
  The weapon part from build 42 on (hctp-audio, 23 Dec; main's 4e07546c gives mod weapons the sounds of their like= weapon), SVR2011_TEST_SOUND_LOG=1 in all: (a) 42 with mods_b43 (no `wepse` lines): "[svr2011] weapon mods: hctp_... sounds as weapon <n>", and a hit gives a "sound event: weapon_..." line. (b) from build 43, mods_b44 (has `wepse`): "hctp: se <n>.0 room ..." for the hit and for the first landing, and NO "sound event: weapon_..." for that weapon in the room. (c) mods_b44: one thrown weapon that lands, one that hits a man in flight, one that breaks if any does: does any other sound event come at the same moment as our "hctp: se" line (a double sound)? Send hctp-audio the lines around it.
- SET FOR BUILD 43: mods_b44, all nine items (hctp-effects, 23 Dec); build 42 keeps mods_b43. Offline only. First looks, its README_SET.txt: the gates and what stands behind them, door cameras, Times Square's lights, the water, room 30's lamps, effects, step and weapon sounds. Collision, floor materials, motion tracks, weapons, music as in mods_b43. On a build before 43 the open ways 206-210 fade at new times. In play nothing new may be in view in rooms 30-35: a wall or street piece hanging in the picture goes to hctp-effects with the room.
- mods_b45 (hctp-effects, 23 Dec): build 43 only, and only after mods_b44 was looked at there; not on an older build. Look at: room 31, the shadows under the car, forklift and motorbike, the bike's brake light, exhaust smoke and tyre marks (do they stay where they were made?); the drum cans hit: they fly apart and land ON the floor; room 32 the sandbag's shadow; room 33 the helicopter's rotor; room 30 the lamp of valve 208 and the crate cart's shadow.
  KNOWN in mods_b43 and mods_b44: some of room 31's drum cans may sink into the floor (converter fault, fixed in mods_b45 only). On builds 42 and 43 with those sets it is not a new finding.
- BUTTONS CHANGE FROM BUILD 43 (core; drafted, not built): doors and room objects use A, not Y. 41 and 42 keep Y. Doors: A standing or walking, not running. Switches, valves, cage walls, ladder down, the cage top's edge: A with the stick pushed at the object or over the edge. Bike and cart: A with the stick let go. Forklift, treadmill, pole, helicopter: A (with the stick let go a weapon lying there is picked up instead). Cage: twelve presses of A (was eleven). Still Y: off the bike, forklift, cart and treadmill, down a pole. A (was X) jumps off a pole or lets go of the helicopter; X (was Y) jumps off a lion. "press:" lines can also say "stick not let go" or "picks a weapon up". All scripts of the kit that press Y must take the build's buttons before 43's first test; the rest of 43 is in core-builds-43-on.md (shared notes).

After the merge (first build of it; both patches still under review, core 23 Dec; run after the lists above):
- I, normal moves in HCTP rooms (the user asked for it), setting `backstage_normal` = true (default false). PLAYED, hctpworld, start in room 30 and through a door. Log "backstage: the match has rule 1B, pinfall 2, K.O. 0 - normal moves and pins on (HCTP room)"; a plain grapple plays the wrestler's own move, not 12225, in room 30 and after the door ("the own move plays, not the room's throw"); a pin wins, wearing down gives no K.O.; HCTP's own acts still first (a man stuck to an object, a whip into an object, the bike's drag and throw if 31 is reached); a pair move close to a wall and one on a height: nobody in a wall or in the air; the CPU covers a badly hurt man who is down. Then one short match with it OFF: 12225 and the K.O. win as on 41.
  More for I (Main, 23 Dec). ON, 1 on 1: a cover by the player and one by the CPU; health at zero does not end the match, also after a fall off the truck; a carried weapon still works; a move beside a ledge and one beside a wall; a signature or finisher. ON, 2 on 2: while two men are in a move or a cover, a third at a door gets no prompt and Y does nothing; once they are apart the door works again. ON, one HCTP triple threat: still the room's own rules (12225, a K.O. wins), the log must NOT say "normal moves and pins - rule 7x". ON, one stock 2011 room: as in Main's own test. Frame time in hctpworld, ON against OFF, same room, people and view (the cover test walks all the room's triangles, once per person every 10 updates).
  The order of matches (Main), ON, log line "the match has rule .., pinfall .., K.O. ..": the first HCTP 3-man, 4-man and 6-man match has no such line or says pinfall 0, K.O. 1; a 3-man straight after a 1 on 1 the same; a 1 on 1 straight after a 3-man says pinfall 2, K.O. 0, "normal moves and pins on (HCTP room)". It shows whether a match picks up the rules of the one before, so these go in ONE game session, out to the menus between them.
- J, the VS page: mods_b43 has vs/bstage_BG07.dds in all nine rows (72831716; other builds ignore it). First run: the page for hctpworld AND hctpfountain. Compare with runs\keep\user\vs_backgrounds_sheet.png: hctpworld shows room 30, hctpfountain room 35. One game, one screenshot of the page each, in this order: an HCTP row (its room behind the names, log "picture bstage_BG07 swapped as it was unpacked"), a normal match in a stock arena, a custom arena with own vs pictures if installed, a stock backstage room (2011's parking lot again). Online after an HCTP match: NOT RUN unless a LAN pair is due anyway.

## Build 47 (exe 9da4bc2e6d42, source a40d871e, mods_b47d; 46 and 47 in one): built 24 Dec 21:46, NOT PLAYED yet

**Added later on 24 Dec (all of it potential):**
- hctp-audio: steps and falls in HCTP's sounds (ALL-56, ALL-57), the motorbike engine's pitch (31-29).
- Build 45 crashed with the set mods_b47 as a match loaded: the game's effect heap (40, 4 MB) had no room for the 167 effects (149 before). In our rooms they now take fallback memory. Until this build has run, build 45 is tested with mods_b45.
- A row counts only when its own manifest has type=backstage, row=, hctp= above 0 and needs= 2.3.0 or later. Sets before mods_b47 no longer show in this build.
- A match's first room starts its always-on effects at once (by sym-effects); the replay recorder may not write past its table (by sym-code, read in the code only).


Everything here is potential until a played match shows it. Test rows: core-builds-43-on.md, "Rows for the build after 45".

- **Rules:** 2-2-2 and the 10 minute match with the mark that turns over the holder; the clock stands at doors; time limits; a door is free while others are in a hold; the first pin or submission ends 2, 3, 4 and 6 people's matches.
- **Every room:** new at each visit; the pad rumbles for the man who hits an object or a car (pattern 34); the view shakes at a two-man move's impact (ALL-24); a whipped man runs 120 to 160 updates by how hurt he is (ALL-13);
  a man held up by a plain wall stops at the second update, not the ninth (ALL-12); HCTP's own framing and fixed cameras (30, 31, 32, 35); a badly hurt man climbs.
- **Room 30:** the crate cart breaks up a pin and does not hit the men in it (30-08); the jump down goes by the stick, from the walkway too (30-27).
- **Room 31:** throw off the trailer's roof (31-13); the forklift's rounded sides push men softly (31-20); generator sparks glow and bounce, and its hit dims the light.
- **Room 32:** the sandbag's own pendulums, the wall behind it, its shadow; the machines raise the SmackDown meter.
- **Room 33:** taxis can be stood on, ridden and climbed, brake for weapons and men, blow up under a man hurt on the roof (33-03, 33-04); the helicopter by HCTP's rules (33-11, 33-12), with lamp, dust and marks; headlights.
- **Room 36:** spray and rings about a man who wades.
- **Ours, not HCTP's:** the bike and the forklift through the open ways between 31, 34 and 33.
- **Not done, with the reason:**
  - 30-23, a whipped man and a weapon (15740 / 15750): HCTP plays it only at a wall of kind 0xFD that belongs to an object of class 11, a table set up (CaseDash 0x1ef590). No backstage room has one, and the locker door, class 11 too, is only
    ever carried or lying. The one 0xFD wall backstage is the stage's own above the crate in room 30: there the climb (262, 2), which is in.
  - The stop at a wall itself plays 8 updates (2011's motion), HCTP's 10.
  - Lying time (ALL-73, re_play_rules.md 17.15): now HCTP's (hctp/lying.cpp, 24 Dec, potential): what a hit adds, at most 800, and 30 off for a press with luck 2 in 256. Log "lying: fighter .. a hit adds ..".
    Also in: 100 more for a finishing hit (by luck, ChkFinish 0x1f4760; log "a finishing hit: 100 more"), 1 in 256 for a press in the big down (variant 1 of acts 0 and 1, BigGlo; until 24 Dec read the wrong way round, found by SYM), and 2011's own 240 more after a finisher's hit is out.
    The weapon rule (at least 55) never applies in HCTP's rooms (hctp-rules). Also the time doubled by luck after another man's hit (ChkKo 0x1f4a10; log "doubled by luck"), and the hitter's own time ended; his own fall does none of it. A computer man presses as HCTP's does (Recovery 0x271230: the first 10 / 20 / 25 / 30 of each 50 updates by difficulty). The doubled power is kept for a cover.
    ALL-74 (hctp/cover.cpp): a cover decided as in HCTP (17.18) and 2011's kick-out bar not shown, with NORMAL MOVES AND PINS off; on, 2011's own stays. Log: "cover: fighter N by M: T left, worn W ..", "presses at tick", "is out at tick .. : why".
    Open there: online not checked; the other man letting go with a button and by height; a move's own cover is told by the pair having held (+96) since its hit [L that 2011 keeps it].

## Shared build exe_m7 (SHA-256 8a127b01, main 4777ed92, mods_b50b): FIT TO PLAY by the short list, 25 Dec 23:59

Speed, resting heights, sandbag, crushed car and toilet door are not judged; match length and balance neither. A win by player 1 has not been seen. exe_m6 is deleted.

| what | run | aid | result |
|---|---|---|---|
| start, menus with Universe, one HCTP room, one SYM room | m7_where, m7_start30, m7_symstart, m7_symend (core) | - | PASS, 0 critical |
| match quit from the pause menu in the door scene, three men | tm7_doorquit | aid | PASS: pause opens on update 79 of the scene, QUIT MATCH, main menu; a second HCTP match in the session: both drawn, the pad moves player 1, quit again; 0 critical |
| door scene with three men, both ways | tm6_door3, tm6_door3_3 (exe_m6) | aid | PASS: over after 198 updates, 792 solid + 396 other draws left out, 0 weapons; man 1's lid hidden and drawn again. NOT RUN: a weapon in ANOTHER man's hand (nobody picked it up; SVR2011_TEST_HCTP_FETCH=2 from m7) |
| a whole match, room 30, Triple H (script) against CM Punk | tm7_blow6 | no aid | PASS: real end by a pin of CM Punk, 4:21, 0 critical |
| bike: throw at speed, held turns | tm7_bike6 | easy | PASS: the throw at speed and 8 of 8 held turns; the distance not measured again |
| thrown extinguisher and spray from the side | tm7_sidehit | aid | PASS where run (throw from four places, spray from three); spray from -90 NOT RUN. Still "kind 1": HCTP's own reactions need the set after b50b |
| a save whose DLC is missing | tm7_N1, tm7_N2, tm7_M1 (user data of their own) | - | PASS: the game's box, a copy with the same md5 beside it once only, the notice in the log; the notice itself NOT SEEN (frame shots don't hold the overlay) |
| unlock_everything off / on | tm7_U1, tm7_U2 | - | PASS: catalog.dlc 472 bytes with 600 kept beside it / 600 with its first md5 |
| water in Outside Arena B (hctp36) | tm6_waterA_2 (exe_m6) | aid | PASS: see-through basins, white jets, light mist, 0 "object was gone"; rings round the legs NOT SEEN |
| long frames with the log's own thread | tm7_spdD, tm7_spdD_2, both on D: | aid | OPEN: 0 of 173 five-second readings over 300 ms, longest 277 (m6 the old way: 11 of 84, longest 790), though D: stalled 10 times for 232 to 547 ms; two of them still show as 270 and 277. The old way on m7 has not been run (the starter clears SVR2011_LOG_DIRECT) |


### m7, night of 26 Dec: log writing, closing, speed

| row | run | how | result |
|---|---|---|---|
| closing by EXIT in the menu / by the window / a test crash, log thread on | tm7_cmenu, tm7_cwindow, tm7_ccrash | aid | PASS: the log is whole to its last line all three times, crash report and minidump written |
| freezes, log written the OLD way (SVR2011_LOG_DIRECT=1), log on D: | tm7_spdD_4 | aid | 71 readings of 5 s: 6 over 150 ms, 5 over 300, 2 over 500, longest 790 |
| freezes, NEW way, right after it | tm7_spdD_5 | aid | 72 readings: 4 over 150 ms, 3 over 300, 1 over 500, longest 683. Better, NOT cured: every long frame of both runs lies beside a stall of D: (0.4 s or more); the match recording is the next suspect [L] |
| spells of 30 to 50 fps for 10 to 25 s (tm7_spdD, _2) | tm7_spdD_4, _5 | aid | not seen on a quiet PC: lowest 5 s 48.5 and 52.6, both beside a stall of D: |

Speed numbers taken before 26 Dec 02:02 carry two loads of this kit (tasklist in played.py's alive(), 7d3890e6; the load recorder) and games that ran on all 16 cores: the game's own start took
its core limit back (branch affinity-fix, abe2b9bd, not built). They compare with each other only.
Resting heights: extinguisher 0.72 and can 0.29 are what the rule gives with b50b (core); the can again with b51 (0.66, flat).

## Shared build exe_m6 (SHA-256 e1272d27, main 12f08eb7, mods_b50; blow lines with mods_b50b): FIT TO PLAY by the short list, 25 Dec 18:42

The short yes-or-no list only; match length and balance are not judged. 0 critical in all runs. "aid" = the quiet opponent; "easy" = the opponent moves freely, no reversals, little damage.

| What | Run | With | Result |
|---|---|---|---|
| camera after a man is knocked off the forklift from the bike | tm6_bike6, tm6_bike6c | easy | PASS, 2 of 2: 1016 and 1372 fits, 0 wrong, 9,300 and 24,000 updates after it. tm6_bike6b had no knock-off and doesn't count |
| a man hit by a throw, or sprayed, from the side | tm6_sidehit, tm6_spray6 | aid | PASS: 390 to 306, 391 to 307, 370 to 304 / 305, 300 to 301 / 302; moved 0 to 2.2 (m5 118). Small: a snap of 2.3 when a second shot hits one update after the first; fix is in the next build |
| the others in a door scene | tm6_door6_3 | aid | PASS both ways, 205 to 204 and back: only the leaver is drawn, no shadow, no hammer; all back at once after it. Two men only; three not run |
| legs after a door | tm6_door6_3 | aid | PASS by the log ("let go, his own 1.00" once each way, no KEPT) |
| sledgehammer through the door and back | tm6_door6_3 | aid | PASS, swings in both rooms |
| thrown off the moving bike, how far | tm6_bike6 | easy | PASS: 43.9 twice, HCTP's rule 44.0 |
| hands on the bike in a held turn | tm6_bike6 | easy | PASS for Cena: inner hand on the grip, outer about 1.4 off (HCTP 1.3). Undertaker, Big Show, the smallest man not run |
| damage of blows (mods_b50b) | tm6b_blow6 | no aid | PASS for strikes: 271 lines read, 0 refused; 19 of 19 took one part only, in keeping with their line times the ability factor |
| a whole match, room 30, Triple H (script) against CM Punk | tm6b_blow6 | no aid | PASS: ran to its real end, 5:25, pinned after 18,528 updates; two covers before it got out at the three. The script played player 1; a win by player 1 not seen |
| lid, hubcaps, extinguisher at rest | tm6_door6_3, tm6_sidehit | aid | FAIL, in m5 too: they hang about 2.17 (lid, hubcap) and 5.8 (extinguisher) over the floor. Fix written for the next build, not run. The can on its side is HCTP's own look |
| speed | tm6_spdD, tm6_spdG_2 (25 Dec 21:46 to 22:05) | aid (quiet opponent) | CAUSE OF THE LONG FRAMES, very likely: the game's log on a hard disk. The same 7-minute match twice, room 30, no pictures. Log on D: (hard disk, nearly full): 14 of 84 five-second readings with a frame over 150 ms, 11 over 300, longest 790, mean 58.9 fps, lowest 50.0; 11 of those 14 fell together with a stalled write on D:. Log on an SSD: 1 of 83 over 150 ms (174), none over 300, mean 59.9, lowest 58.0, although D: stalled for 698 and 2312 ms during that match. One pair only, and other programs used more of the PC during the first match. The log is written by the thread that logs, the game's own thread among them. SYM's state files are a second, separate cause in SYM's runs |

## Shared build exe_m5 (SHA-256 f1dcd8d3, main bdef11c3, mods_b50): NOT FIT TO PLAY, 25 Dec 16:35; 42 stays the one to play

Main's decision on these results: the user stays on build 42. Reason: the camera (first row). Nothing in the runs crashed, 0 critical in all of them, 58 to 60 fps with one stretch of 51.
"aid" = the quiet opponent; "easy" = the opponent moves freely, no reversals, little damage.

| What | Run | With | Result |
|---|---|---|---|
| camera after a man is knocked off the forklift from the bike | tm5_bikelane (16:03, 16:21), tm5_bikep | easy | **FAIL, new against 42:** about 5 times too far away until the ride ends or the match does (depth 738 at most, usual 120 to 220). Cause: 287aff3b keeps a one-off drop of 8.6 as his pace. Fix written, not run |
| legs after a door | tm5_arrive31 | aid | FAIL, as in 42: they hang for 10 updates. The fix 128e476b doesn't act; new one 481a40f0, not run |
| a man hit by a throw, or sprayed, from the side | tm5_throx, tm5_throbox | aid | FAIL, 42 has no throws: acts 390 / 391 fling him about 118. In m4 too, so m4's PASS for the spray is taken back for them. Fix e23d6c28, not run |
| the others in a door scene | tm5_sledge31 | aid | FAIL: the other man is drawn right before the camera. By the code in every build since 43. Fix written, not run |
| extinguisher thrown, standing and running | tm5_throx | aid | PASS: off after 26 / 24 updates, 60 / 82 in all |
| cardboard box thrown, standing and running | tm5_throbox | aid | PASS: 4 of 4, off after 30 / 24, 56 / 68 in all; three hits, damage taken |
| TV held, carried, thrown | tm5_tvc | aid | PASS for one throw at nobody. Not run: a hit, running, putting it down |
| sledgehammer from 31 to 30 and back | tm5_sledge31 | aid | PASS: not seen in the door scene, in his hand after it, swings in both rooms |
| thrown off the moving bike, how far | tm5_bikelane (16:21) | easy | PASS: 42.8 and 42.0 nearly free, HCTP's rule 44.0; both cut short by a hit |
| hands and feet on the bike | tm5_bikep, tm5_bikelane | easy | open: right when riding straight; in a turn one hand off the grip in two pictures, maybe the moment of changing over |
| COM gets on the forklift by himself | tm5_bikelane | easy | seen, HCTP's rule |
| whip at the truck, thrower 5 to 8 from its side | tm5_wh_b_trailer | aid | he climbs the truck, 4 of 4: HCTP's way from that far |
| whip into the truck, thrower's back right at it (12078) | tm5_trucke, four tries | aid | NOT SHOWN: the men never stood there together; left for a test with placed men (Main) |
| stock Locker Room with the HCTP rooms installed, option for normal moves off | tm5_loadstock | - | PASS: played to its end, no HCTP floor sounds, 56.8 to 60 fps |
| saving after an HCTP match (room 30) | tm6m_univA, tm6m_univB (exe_m5), tm6_dlc (exe_m6) | - | PASS on m5, 25 Dec 21:10: with a marked save that loaded ('save loaded'), both changed titles and the renamed team are in the file after playing, saving and overwriting, whether UNIVERSE was opened first or not. The earlier loss (tm5_savehctp, tm6_univA_2) was not the room: that save names DLC packages 2 and 3, which were not installed, so the game refused it and went on as a new game; with them installed exe_m6 loads it. Both matches were ended after 30 s by the kit's switch; a full match before saving is not played |

## Shared build exe_m4 (SHA-256 443bca42, main 2c20afff, mods_b50): tested in part, 25 Dec; no verdict of its own, m5 took its place

exe_m3 came between (one match in the stock backstage with one recording folder of 8672 frames: PASS, 20261225-111633_tm3_offstock) and is deleted, as is exe_m1.
Everything here was seen on m4 only. "Aid" = quiet opponent (SVR2011_TEST_HCTP_IDLE1) or another test switch. 0 critical in every run.

Compared with build 42 (its own logs): the legs after a door are the SAME (feet 7 to 11 above the floor, down after 9 to 11 updates: t42_weapq, t42_fol2ez beside tm4_arrive31).
Build 42 has no throwing of the rooms' weapons (32fb7863 is newer). So none of the faults below is worse than 42.

* **PASS, played, no aid (with mods_b49): a match lost to the COM's pin** (20261225-112737_tm4_winez): cover after 1:41, back to the menu, one recording folder of 6097 frames, 60 pictures a second. A can fell twice and came to rest.
* **PASS, played: a ring match** (20261225-114845_tm4_offring): 174 s, pin, one recording folder, 60 pictures a second.
* **PASS, played, not to its end: six men** (20261225-134100_tm4_six47b), from the 6-MAN menu, room 30: all six in the open part, nearest pair 14.4, about 60 pictures a second.
* **PASS, aid: loads and runs** (20261225-112504_tm4_load47).
* **PASS, aid: the forklift's box** (20261225-140348_tm4_fork31, the user's point): in front of the forks, cutting into nothing, parked, driven, lifted and after a door (lift 195.2 -381.2, box 206.0 -381.2 each time).
  It lifts, tips off, the box breaks. NOT REACHED: the reload zone.
* **PASS, aid: weapons dropped** (tm4_fallw, two runs; 13:31 and 13:45): lid, sledgehammer, extinguisher, hubcap go 15160, 15170, 15000 and lie still. No "hung" line. Lid and sledgehammer stay in the hand for 14 swings.
* **PASS, aid: the box flies** (20261225-135818_tm4_boxc): thrown with B, off after 30 updates, about 27 far. No man hit by a thrown weapon yet.
* **PASS, aid: the extinguisher's spray**: 2 of 14 presses reached him, he reacts and loses nothing (re_play_rules.md 16.2).
* **PASS, aid: the camera at the street's edge, room 34**: eye at z -87 (first run) and -82.5 (second), both men in sight.
* **FAIL, aid: the thrown extinguisher falls beside the man.** Core: its motion ends by itself at 26, the speed is never set. Potential fix, not built.
* **FAIL, aid: after a throw the man is back in his stance at once** (15090 to 1700 after 30 updates with the box, 27 with the extinguisher; HCTP 56 with the box). Core: 2011's sub_822EDD38. Potential fix, not built.
* **FAIL, aid: legs after a door**, see above. Potential fix (128e476b), not built.
* **FAIL: the lid, the can's end and the hammer's handle are too dark.** A trial set of hctp-effects repairs it (mods_b50m_on); not in mods_b50.
* NOT POSSIBLE WITH mods_b50: throwing the other kinds. The set has HCTP's motions for the TV, the box and the extinguisher only.
* NOT RUN YET: TV, bike, sledgehammer in room 31, a stock backstage match, a save loaded after a restart, trash can, thrown hit, a six-man match to its end, two players over the network.
* Shadows (aid, room 34 by itself): "solid" and "floor" give the same soft shadow at 60 pictures a second. Not in mods_b50.

## Shared build exe_m2 (SHA-256 01ecf659db35, main cd7cb577, mods_b49): under test since 25 Dec 09:06, NO verdict yet; 42 stays the one to play
Room 30 unless named. 0 critical lines in every run so far. "Aid" = quiet opponent.
* **PASS, aid: loads and runs** (20261225-090656_tm2_load47): 60 pictures a second, nothing left out, the same start-up error lines as exe_m1.
* **PASS, played: a match ends by a cover** (20261225-093914_tm2_winez, Easy): CM Punk (COM) pins Triple H after about 90 s, count 1-2-3, WINS banner, music stops, main menu.
  Not seen: a win by player 1, the after-match menu in an HCTP room, REMATCH.
* **FAULT, played: the COM hardly covers a worn man, so a match may not end** (20261225-101646_tm2_winezb): player 1 at about -100 health from 164 s on. The COM's log says "covers at 100 %" three times
  (match frames 11869, 13318, 15283), no pin follows; both men are in act 1103 around all three. One counted pin only (3775, out of act 5123), kick-out at 2. A fault (core, from the log): he chooses before the man lies, by the ordinary 5 or 10 %,
  and mostly pulls him up. Potential fix 2c5e69c9 (hctp-cover-wait), offered for m3, else m4.
  Ended by the test lead after about 6 minutes, so match end and REMATCH are NOT RUN there. The script fights badly and taps buttons while its man lies; that may be part of it.
* **PASS, aid: own moves in the room, open floor, from the front and behind** (20261225-094353_tm2_ownm holds only, 20261225-100322_tm2_ownm3): 5024 and 5319 from the front, 7364 from behind,
  each twice; he lies after each. 12225 / 7400 not once. NOT RUN: a lying man, signature and finisher, beside a wall or a car, on a height, others near.
* **PASS, aid: START in a door scene, 2 of 2** (20261225-101330_tm2_pdoor, 31 to 30 at +31, 30 to 31 at +115): the pause menu shows, the clock stands, the scene goes on afterwards (exe_m1 showed no menu).
  NOT RUN: START in the black itself, quitting from that menu.
* **FAULT, small, aid: for about 10 updates after the arrival in room 30 both men hang stretched in the air**, feet still off towards the old room. Potential fix bce8417b, comes with m3.
* **PASS, played: a stock backstage match with the HCTP rooms off** (20261225-095049_tm2_offstock, LOCKER ROOM A): K.O., banner, menu with REMATCH and EXIT. NOT RUN: 12225 / 7400 with the option off.
* **FAIL: match recordings.** A backstage match's folder stays "running", and the menu's background match gets a folder after an HCTP match. Potential fix in m3 (bfc259f7, 6b7dacc9).
* **Weapon hits and throws are not judged on this build:** 2011 treats the numbers our 14 weapons have in its own way (fixed in m3, 77831746, potential).
* **Next on it:** six men with memory, a win by player 1, the shadow comparison, the ring with the option off, forklift; then LAN.

## Merge build m1 (exe 3817cdebe4e1, source 90587d02, mods_b47d): NOT FIT TO PLAY (no match got to its end; START in a door scene looks like a hang); 42 stays the one to play

* Loads, 2 of 2 (tm1_load47, tm1_load169, 25 Dec 01:45 and 01:49, aid): 0 critical, heap 40 has 8192 KB, start at the bell from frame 1, weapon grips loaded.
* Camera: lens 17.0 degrees; men 29.7 apart stand 57 % of the picture's height, in a 16:10 and a 16:9 window (48: 78 %), both men and life bars whole. At that distance
  HCTP shows 33.1 units of height, m1 33.2 (core, from HCTP's numbers). Not compared with a PS2 picture yet.
* Known fault: the COM never chooses a cover with HCTP's own moves (potential fix in the source, not in m1).
* Known gap: a held weapon can't be thrown (15090 / 15100 aren't written; core: weapons build, after the next one). Played on 45, chair, room 30, eleven inputs, aid:
  none throws. The same build brings the flight, catching a throw, the reversed weapon strike and the armed walk and run.
* Known fault of the data (mods_b43, b47d): held weapons wear out, the pipe left the hand after the 4th hit (45, two runs, aid) and could not be picked up again.
  HCTP's never break. The converter's fix (aead6c22) stops the breaking, not the fall at hit 4 (see the TV below).
* Rooms seen in short fights for pictures (25 Dec 02:48-04:06, quiet opponent = aid, mostly free camera): all seven rows load from the menu, 0 critical in 9 runs.
  Bike ridden, forklift driven (31), door 31 -> 30 walked. Not a judgement of the rooms: nothing was checked but the pictures.
* FAULT, core: camera after the door 31 -> 30 starts about 15 too low (it takes the men's middle at y -9.3, they stand at -30); both men are above the picture at
  update 859, one still at 879 (tm1_photo37, updates 849-919). One run; other doors not looked at.
* TV, room 32, aid (tm1_tvc, 04:07): picked up, held, strikes 15120 / 15150 and pair hit 15121 with their own motion. FAULT: it left the hand after the 4th hit
  (drop at update 3609, as the second pair hit ended) although its manifest says break_hits=0. Cause read by hctp-weapons (sub_82281EA8, re_weapons.md 4.1m): 2011 takes a weapon that never breaks out of the hand at hit 4. The key is right; staying in the hand needs code (weapons build).
* FAULT, known, weapons build: standing, walking and running with the TV he isn't asked for HCTP's hold (15020 x 0), so the TV floats off his hands and through his thighs.
  Build 42 with mods_b43 has the same (t42_tvc, 04:46, pictures), so m1 / b49 is no step back there.
* Match, room 30, no aid, EASY (tm1_winez, 04:17-04:35): 18 minutes, 0 critical, NOT RUN TO ITS END, nobody won. Player 1 covered four times: the COM was out at tick 50,
  153 (at the two), 154 and 184 (at the three). The results screen and the way back are still not seen on any build newer than 42.
* Heap 11 (animation banks, 4096 KB): 2691 KB at the most with two men in room 32 (same run).
* START in a door scene (tm1_pdoor, 07:34, pad, quiet opponent = aid), 2 of 2 doors: FAULT as read by core: the game stands, no menu, START again goes on, he arrives and
  stands free. At +32 and at +116, both before the fade (+136, black +197). Fix 783cbb70 is in the next build, not run.
* Match to a pin, room 30, quiet opponent = aid (tm1_wina, 07:08 / 07:22 / 07:38, 16 minutes the longest): NOT RUN TO ITS END, closed by me each time. The last run: 8 covers, "last hit's power 0" in all, so never MARKED.
  Why: with NORMAL MOVES off 2011's backstage rule swaps nearly every hold for 12225 or 7400; and a cover after a chair blow has no power (HCTP: 16).
  Both have potential fixes in the next build (d89526ce, be16bb80; d621fe90). A finisher in an HCTP room: NOT SEEN.
* Six men, room 30, others awake, no aid that changes the fight (tm1_six47b, 07:57): about 2 minutes, 7896 updates, 0 critical, all six in the room; the pause menu shows and closes.
  Heap 11: 2691 KB is the menu's block, freed before the match; in the match 1255 KB (hctp-weapons, from this log).
  FAULT, core: a trash can hangs in the air beside the cage wall to the end. Fighter 0 lost it at 1035 as pair move 7556 took him. Potential fix 2237e7fe, not run.
* FAULT, small, hctp-weapons: the trash can lid (191) hovers over the floor untouched (tm1_pdoor shot_900007). Cause: 2011's resting motion of the chair; goes with HCTP's own set for its type. 42 has the same data.
* Crate, room 30, COM awake, no aid (tm1_wp_crate, 08:02): the COM ran in twice, lid shut, open, climbs out, free again. Being put there from up to 20 away on the first update of a run is HCTP's own
  (re_play_rules.md 17.26). The THROW into it: NOT RUN (one whip in 400 s, it missed).
* Bike, room 31, aid (tm1_photo31, tm1_photo38): the Undertaker's hands are above the bars; Cena's near the grips, not on them. OPEN, core: size for the Undertaker, not known for Cena. Forklift: NOT RUN in photo38 (script).
* A weapon carried through a door (tm1_wdoor3, 04:42 and 08:33, no aid): NOT RUN, twice. The lid lies beside the door; the COM took it from him once, once he was through before he had it.
* Without HCTP rooms in the match, HCTP mods installed (no aid), 1 of 1 each: 2011's own LOCKER ROOM A (tm1_stock, 08:36) and a ring match (tm1_ring, 08:45), both loaded, fought and ended; 0 critical, 60 fps (median),
  no "hctp: room" line, no HCTP floor sounds in the stock room. In the ring both stood in the opening lock-up until 08:49 because my script had stopped pressing: 2011's own way with a player in it (match_types.cpp, kLockUp), no fault.
  Ring: Orton won, after-match menu seen (one picture). Stock: the end sound at 08:40:12 after about 2 minutes, then the replay; how it was won and the screen after it: NOT SEEN (no picture). Neither was compared with an exe without HCTP.
* TV again (tm1_tvc, 08:25, aid): picked up 2 of 2, swung 4 times with its own motion (3 hits), stayed in his hands, put down with A 2 of 2.
* Box, room 30 (tm1_boxc, 08:29, aid): the stack 202 falls after one whip, the box is picked up 2 of 2, swung 4 times (two pair hits 15121, one 15150, one miss), put down with A 2 of 2, 0 critical.
  FAULT, weapons build: in the pair hit neither hand is on the box, and it hangs off him standing and walking, as the TV does. Throwing it (B) and a strike on a lying man: open / NOT RUN.
* "heap 16: allocation of 11036672 bytes FAILED" at the title is old (45, 47, 48 too), the same size is granted at once.

## Next build: from local main, HCTP and SYM in one exe (25 Dec, NOT built)

- The build folder is `E:\SvR2011 Work\hctp-merge`, detached at local main; set `mods_b49`.
- Potential fix: the pause menu during a door scene. Since the rooms stand still in a pause, the scene stood too, and its hidden 2D and its black kept the menu unseen: it looked like a hang (read in the code, not seen; exe_m1 should have it). SYM's `MatchPaused` now counts for HCTP's rooms too. To see: START in the exit act and under the black, aid `SVR2011_TEST_SYM_PAUSE=<u>[,<u>..]`; the menu shows, the scene goes on afterwards.
- Potential, not played: a man running with a weapon at a car's side or the box in the parking lot (31), front FE, goes up with it, act 15180, as in HCTP and SYM; every other front, and walking, refuses as before. The sets already have the motion with the weapon's track (mods_b53: types 2, 3, 5, 15, 16, 33, 37; SYM mods_12: 2, 3, 33, 37, 63).
- Potential fix: the shopping cart is pushed with the walk forwards.
- SYM's changes in the HCTP files read (529d82a9): all behind `Room::game`; HCTP's rooms and stock matches as before by reading, not run.

## Build 48 (exe b4ae6dd2b52c, source 83b13340, mods_b47d): built 25 Dec 00:26, LOADS, 16 minutes PLAYED, cameras too near, replaced by the merge build; 42 stays the one to play

* hctp-baseline, 25 Dec 00:45: loads, 1 of 1 (t48_load47, aid, 10 s of standing): 0 critical, nothing left out, heap 40 has 8192 KB, peak 3.71 MB, 0 refused, "the match goes on from frame 1".
* Camera there, men 29.5 apart: nearer than 47, player 1 at the very left edge, his life bar cut off. FAULT, core: lens taken as 23 degrees, 2011's is 17, so all cameras are too near. Potential fix 4204321b, not in 48.
* Match, room 30, 1 on 1 against the COM, no aid (t48_winw, 25 Dec 01:26): 16 minutes without a fault, 0 critical, heap 40 peak 3.71 MB. NOT RUN TO ITS END (nobody had won when my 15 minute limit closed it):
  results screen and way back NOT RUN. FAULT, found by core in this log: the COM never chooses a cover with HCTP's own moves (47 the same: its pinfall came from a move ending in a cover).
  Potential fix in the source, not in exe_m1. No more rows on 48: the merge build (exe_m1, 3817cdebe4e1, source 90587d02) takes its place.

* New against 47: the camera's distance (28947750); the rooms move once per update of the match and start afresh at the bell; the stick's way doesn't
  follow the camera; the 42 weapon places set at every match load; 8 MB for effects in EVERY match (4 before). The rest prepares the rooms for online
  play; they are still offline only.
* All of it is potential. To see: standing men head to foot with room round them; traffic standing still in the pause menu and before the bell (one
  Times Square start: frozen for how long?); ring match with 42 weapon mods, then a room, then the ring; rematch and RESTART in a room; a ring match and
  a stock brawl beside 47 (memory).

## Build 47 (exe 9da4bc2e6d42, mods_b47d): NOT FIT TO PLAY YET - one full match played, doors, other rooms, six men and whips not seen; 42 stays the one to play

* Loads with mods_b47d, 1 of 1 (24 Dec 21:52, t47_load47, aid): 0 critical, heap 40 refuses nothing, nothing left out, second menu level BACKSTAGE -> HCTP -> room works.
* First match without an aid (t47_winw, 24 Dec 22:54, room 30, opponent COM): about 75 s in the room, 0 critical, no heap 40 block after the load, peak 3.71 MB. NOT RUN TO ITS END:
  the script took the menu's own "match end" line (22:54:53, before our match) for ours and stopped fighting after 14 s. fullplay.py fixed, the row runs again.
* FULL MATCH, room 30, 1 on 1 against the COM, no aid (t47_winw, 24 Dec 23:20): PASS, 1 of 1. 13 min 54 s to a pinfall by the COM, 0 critical, heap 40 peak 3.71 MB and no block after
  the load, music and room sound stop at the end. NOT SEEN: results screen, way back to the menus.
  60 fps nearly all through (180 five-second lines, mean 59.7, 6 under 58, lowest 47.6). HCTP's lying times and covers work in it (three kick-outs, then the count).
* FAULT in 47: the match camera stands too near to standing men (about 60 instead of 92 to 122 in HCTP's measure). It counted with the menus' picture, 640 x 256;
  HCTP's match has 512 x 512 lines. Potential fix after 47 (fitcam.cpp), not built. The railing in front of the last pin is HCTP's own (model 18, drawn in play).
* UNSEEN: core's repair for a full heap 40 (cf0e7904). mods_b47d has 134 effect files, as many as already fitted on 45, so this run never needed it. Own row
  (heapfail, SVR2011_TEST_HEAP_FAIL=40@50, aid only). On 47 the line "heap 40 most in use so far" is wrong (counts one of two functions); real peak 3.71 of 4 MB.

## Build 45 (exe b201c067bbeb, source 00746b4a, now with mods_b47c): NOT FIT TO PLAY YET - the trailer whip and the room walks have not been seen, the fountain whip is open; 42 stays the one to play

Results of 24 Dec, evening ([C] unless said; played = menu row, pad, active COM, no aid):

| Row | Set | Form | Result |
|---|---|---|---|
| loads, 1 on 1 | b47b, b47c | aid | OK, 0 critical. mods_b47 (first one) crashed: heap 40 full |
| six men, HCTP Backstage | b47b | played | loads, heap 40 at most 3.71 of 4 MB (upper bound), as with two men. FAULT: men 5 and 6 start at 2011's ring places and walk in (old, 42 too; potential fix fe0d718d in 47) |
| ONE ON ONE BACKSTAGE list, nine rows installed | b47b | menu | FAULT: 14 rows at most, no scrolling; HCTP Fountain Square and HCTP Backstage missing (8 rows read, 14 shown; second level 239aada5 in 47, not run) |
| button panels (30-07) | b45, b47b | aid + played | FAULT: solid white squares |
| button panels (30-07), ground floor | b47c | aid | OK: soft green light, up and down, no square. The one on the walkway not seen yet |
| weapon in hand through door 204 | b47b | played | PASS by the log: hidden in the scene, in hand in 31 for 140 updates, dropped in a grapple. Not seen: a picture of it in hand in 31, a blow with it there |
| weapons lying near a man at the door | b47b | played | FAULT: any weapon within 14 of a wrestler comes along into the next room (45's own rule; 47 goes by who holds it, not run) |
| dropped lid after a door and back | b47b | aid | lies at its right place and height. Picking it up again: NOT RUN (pressed 8 to 11 away) |
| a man thrown off the bike, room 31 | b47c | played | PASS on open ground: 43.9 and 43.8 far, HCTP about 44. A third one stopped at a wall (17.8, [L]). Open: thrown off a standing bike among the barrels he stands upright first (12515, "body jump" 15.9 by his place; by his head 0.4 to 0.5, so none to be seen); "A let go" not seen |
| whip into the crate, room 30 | b47c | played | PASS: goes all the way in (12513), thrower 264 updates (HCTP 266), climbs out after 419 (HCTP 420). The shut lid not seen |
| whip into the trailer, room 31 | b47c | played + aid | NOT RUN, four tries, never a whip there |
| whip into the fountain, room 35 | b47c | aid | two whips, both times he runs up it (12621) and stands on the upper bowl: that IS HCTP (re_play_rules.md 11.4b, core). The throw into the water (12027) NOT RUN: he stood too far away |


Built 24 Dec 16:25. 27 rows wait for the test slot. The rows with no backstage mod run later, on the build that is merged.

* **Room set mods_b47 crashes this build while HCTP Backstage loads, 2 of 2** (17:37 and 17:47; heap 40, the particle effects, is full: 3168
  bytes refused at lr 8269BC0C, then a write to 0 in sub_828F28E0). With mods_b45 the same row ran, 1 of 1. So 45 is judged with
  mods_b45; mods_b47 waits for the next build (fallback memory, cf0e7904, a potential fix). Don't start mods_b47 on 45 or older.
* symh, room 30, aid only, mods_b45, 0 critical: the wall is climbed at a run (12503), a lid put down is picked up again; through door 204
  and back the lid is gone (HCTP's rule, the room's own new one comes with the next build); the fall off the walkway 660 -> 676, 31 a part.

**The audit's rows marked "done" that nobody had run or seen**, from the logs of builds 42 to 44 (tmp/unseen.py). The log shows that a thing
STARTS, not how it looks. Most of these runs had a test aid:

* Started in the log: ALL-25 pad rumble (1,509 lines on 43, 1,096 on 44; nobody has felt it), 30-03 steam 34, 31-07 car smoke (row 58),
  31-26 bike: reaching for a man (the throw's length: open), 32-11 wall dust (row 60, once), 33-05 a taxi blows up, 33-07 the tyre
  weapon was loaded (a tyre left on the road: open), 36-02 act 12628 (seen in room 35's run; in room 36 itself: open).
* In no log so far: 30-25 out of the broken roof, 31-03 and 31-04 cars crushed, 33-15 and 33-16 shop windows, 35-02 lion dust,
  35-03 fountain rim, ALL-11 whipped climb at other walls.
* Need a picture: 30-39, 33-22, 33-30, 33-31, 34-17, 35-05, 35-06, 35-16, 36-15.

## Build 44 and 44l (exe_b44 3981bbc294e4, source 3f7153c3; exe_b44l facdd429e78e, source c93befbe = 44 plus the men's light from above), mods_b43, 24 Dec, tests running

**FIT TO PLAY: NOT DECIDED YET.** 42 stays the one to play. 44's list runs on exe_b44l.

- The men's light, the user's pick (typed 24 Dec): "right looks better, match hctp", room 30, right = exe_b44l (light from above), left = exe_b44 (from below). Room 34 before that: "They both look the same". So c93befbe STAYS. Same-place pictures runs/keep/user/light_back_entrance.png, light_outside_arena.png (t4l_o30 / lp30 / o34 / lp34, aid only, 0 critical in all four).
- One light from above (t4l_ldir30, aid only, exe_b44l, 0 critical): PASS, tops of heads and shoulders bright, fronts and undersides dark; on 43 it was the other way round. Picture runs/keep/user/b44l_lightdir.jpg.
- One plain match in the Back Entrance, no aid, exe_b44l (t4l_plain): PASS, 0 critical, 0 steps over 4 in 4306 updates, 0 flips (walksteps.py, flips.py).
- A weapon through a door (t44_weapdoorez, played): NOT RUN twice, the script lost its match before it had a weapon. Next with the quiet opponent (aid).
- A weapon through a door (t44_weapq, AID ONLY, exe_b44l): PASS, 2 of 2. The lid goes 30 -> 31 -> 30 in his hands, hidden during the door scene, drawn again on arrival, a strike with it works in room 31 (15120). The fault of 43 (dropped at the press of A) did not come. Played form still open (t44_weapdoorez).
- The pole (t44_pole, AID ONLY, exe_b44l, 0 critical): up with A 4 of 4; down with Y: the foot PASS, hips -7.2 to -9.2, no step over 2 (43: 59 under the floor), so c75ccaf5 works here; jump with A and the jump by himself (after 646 updates) as on 43, 31 a part each time (120 -> 89, 82 -> 51).
- **FAULT, new with 44: the dive with X from the pole (3521).** In its first update the whole body stands 58 too high (head -82.7 -> -140.7, feet -66.8 -> -124.9; u 3708), then comes down 8 to 9 an update and is right again about 8 updates later. Place +272 stays -66.0. Looks like the pole foot's root blend. Else as wanted: "dive: ... out of reach: a miss", lands, lies, 7 health a part.
- Whip at the crate with his back to it (t44_wh_crate, aid): NOT RUN, my script grabbed while the placing aid still held the man. Seen beside it: one 45-degree whip led to 12504 (crate, side) and not 12034, as wanted; player 1 pushed on toward the crate's open front and was shut in (12632, no health lost, out by 12514), HCTP's own.
- Climb at a run, 44l, room 30, AID ONLY (t44_climb, 11:42, 0 critical): PASS. Walking into the ladder's wall 2 of 2 stays down, running at it 1 of 1 climbs (12503, up at y -30.3).
- Fall off the walkway's edge at a run, 44l, AID ONLY (t44_symh_44l): act 660, then 676 after 30.5 down, 31 off each part. PASS.
- A weapon left in a room: FAULT on 42 and 44l alike (AID ONLY, t44_symh_44l twice, t44_symh_b42, t44_symh_s7; 4 of 4). The lid put down upstairs in 30 can be picked up again as long as no door is used (3 of 3). After door 204 and back it is not in the picture and A at its place picks nothing up for 40 s; both men were more than 14 away when he left. HCTP's own rule (core: re_doors.md 1.2, audit ALL-32): at a door all weapons are deleted and at every visit the room has its own at their first places. So the lid being gone from where he put it is right; what is missing is a new lid at its first place (258, -30, -525): comes with 46. 45 gets log notes ("parked: ...") to see what the game does with a left weapon.
- The back-to-it whip at the crate (t44_wh_crate, 12:57): NOT RUN, the test's fault: the placing aid holds the men 40 frames, then the game puts them back at their old places (192, -439), so he was never at the crate. The two whips from there sent the COM running into it (12632, no health lost), as HCTP. New script: he walks there and lures the COM (whipwalk44.py).
- For SYM main: exe_s7 (695e6e529cf69fe6) in HCTP BACKSTAGE with mods_b43 next to exe_b42, same script, AID ONLY: PASS. Climb 12503, fall 660 -> 676 (31 a part), doors 204 / 205 the same on both, 0 critical, 1454 errors on both.

## Build 43 (exe 99102a4fb1b3, source da036264, mods_b43 first), 23 Dec, tests running

**FIT TO PLAY: NOT DECIDED YET** (24 Dec 00:20: eight runs so far, nothing worse than 42).

- Forklift walk (t43_fork, AID ONLY, the same script as t42_fork): PASS. 0 steps over 4 in 11152 updates, both men (42: 44 in 9634), never inside the box, 9 of 9 ways; 0 critical. The tenth way (run from the south) NOT RUN: my navigator pushed him diagonally into the forklift's corner and he was held there at (175.2, -393.1) for 1300 updates, until it steered elsewhere (42 let him slip through at such places; core: held there is right, and he walked away once it steered elsewhere). Camera not judged here: with the aid the aim hops 4.6-4.7 on both builds.

- Plain walk, Parking Lot (t43_room31, PLAYED, normal opponent): PASS, not worse than 42. 0 steps over 4 in 2688 updates walking or standing, 0 critical, the only single flip in a bike throw. Camera: raw hops over 3 on 8 of 1247 view lines (t42_walk42 5 of 784).
- KNOWN FAULT on 42 AND 43, small (core: each act of ours starts with his body point at his feet for one view; the quiet opponent's 0,0,0 too; potential fix in 44, no more runs on 43): the aim jumps up 4.4-4.8 and back down 6.0 when a man starts a climb (20500 -> 12501, u 3221 and 3449; the end of the climb 4.2-4.8; t42_exhaust u 442: 6.2). In the first of the two views he stands as "eased men 0:0.0,0.0,0.0", in the next as "0.0,-10.7,-2.6".

- Plain walk, Outside the Arena (t43_room34, PLAYED, normal opponent): PASS. 0 steps over 4 in 2147 updates walking or standing, 0 critical, 1 camera hop over 3. 42 with the same script (t42_room34): 2 in 6600, but its COM hardly fought, so the two are not alike. No step of a body over 6 in either (`tmp/bodysteps.py`).

- Plain walks, Training Room (t43_room32) and Times Square (t43_room33), PLAYED, normal opponent: PASS for the steps. 0 steps over 4 in 653 and 2920 updates walking or standing (few in 32: he was in the COM's hands most of the time), no body step over 6, no flips, 0 critical. Camera: no hop over 3 in either after the first view (the log writes a view only while somebody rides or when the aim hops over 3 - camera.cpp; each has just the first one).

- Plain walks, Fountain Square (t43_room35) and Back Entrance (t43_room30), PLAYED, normal opponent: PASS. 0 steps over 4 in 5469 and 1166 updates walking or standing, no flips, 0 critical. Camera: none over 3 in 30; 35 has five of 4.3-4.7, four of them the known climb hop (act 12628, the fountain's rim), one (u 2181) as the COM comes out of a grapple (220 -> 1700, his body moves 9.5 in one update; both are 2011's own acts).

- Plain walk, the dry fountain room (t43_room36, PLAYED, normal opponent): PASS. 0 steps over 4 in 1917 updates walking or standing, no flips, 0 critical, 3 camera hops over 3 after the first view. With it all seven rooms are walked on 43.
- Whip into the crate with the back to it (t43_wh_crate, aid): NOT RUN. In all three whips he stood too far off when the rule looks (x 233.3, 229.9, 232.7; it wants 236.9 or more), so the man ran in alone (12632), as the rule says for that distance. The 45-degree whip did not start the pair act (he stood at 237.1). Open: a player gets to 3.5 from the crate (the rule: within 5), but the whip's start moves the thrower 6.3 or more (all rooms' whips): the rule may hardly ever be met in play. New script places both men (whipinto.py), trailer and fountain too. For the fountain nobody has stood nearer than 26.7 to the centre in any run (the rule: 24.5).

- Back-to-it whips: KNOWN not to work in play on 43 (core: 2011's grab lunges the thrower 5.5-8 forward, HCTP's 1.5; potential fix 6b64a02d in 44, not built). The other way, facing the crate with the opponent between and the stick toward it (t43b_wh_crate, aid, both men placed): the thrower turned round and ended at x 235.1 and 231.8 at best, 236.9 is needed: the pair act 12034 did not start, the man ran in alone (12632). The 45-degree whip rightly started nothing. The scene itself NOT SEEN on 43. t43_wh_fount: NOT RUN, every grab missed (my aid held the opponent fast). Trailer and fountain the other way (t43b_wh_trailer, t43b_wh_fount): NOT RUN. One whip at the trailer, thrower at x 55.7 and 60.6 (48.9..55 is needed): nothing started. At the fountain the opponent left his spot before every grab. No more of these on 43 (agreed with core); the three scenes are NOT SEEN on 43. Also: a hang SYM saw in a "backstage" match (motion 12225) came from the test start forcing arena 78 on a ring rule; without it the match ran.

- Bike (t43_far43, PLAYED, normal opponent; the COM rode and threw player 1; the match ended by itself, player 1 lost; 0 critical):
  - CORRECTED 24 Dec: the "flicker" of the thrown man is NOT a fault. The log's body= switches between his hips and his place in an act we place; his head and feet move at most 2.6 on those updates (checked in all three runs, 42 and 43). So flips.py and bodysteps.py say nothing in such acts: judge by head / lfoot / rfoot.
  - Small and real, 42 and 43: on the first update of each throw (12688 -> 12689) his feet go 17-21 and his head 5 at once (core: for 47).
  - Camera at pull, drag and throw: PASS. No aim step over 1.02 with "carried" (556 views here, 485 in t43_room31); 42 up to 2.64, raw hops of 5-6.
  - Camera at getting on / off (":jump"): PASS. At most 0.66 and 0.99 a view, all of it the bike's own way or the aim easing out after it (core read the values).
  - FAULT, on 42 too: a man hit while he sits on the bike jumps from the seat to his place, 6.4 in one update (t43_far43 u 8597, head 7.1; core: 6 of 6 knock-offs in both builds' logs). Potential fix in 44.
  - NOT RUN: player 1 throwing at speed, thrown into a car (12515). No "rumble pad" line in a match with hits, grapples and a throw.
- The user's launch script for build 42 (tmp/user_play42.ps1, hidden check): PASS, main menu reached, 0 critical, save unchanged.

- Weapon through a door (t43_weapdoorez, PLAYED, EASY): FAULT, as on 42 for the player. He loses it, now in the update in which A opens the gate (u 8292), before the exit act; on 42 it fell on arrival. The repair (b410936d) was not reached. Climbing the edge with a weapon also ends with empty hands (12503, u 7488-7596). Core found the cause: on 43 no A press is ever kept from the game, so the A at a door or an object also puts a weapon down or picks one up. KNOWN FAULT of 43, potential fixes 502499bb, d4db22d9 in 44; no more runs for it on 43. In 44 a player with a weapon climbs no wall (HCTP's armed run climbs cars only).
- Bike on EASY (t43_farez43, PLAYED, player 1 rode, six pulls and throws, 0 critical):
  - Thrown into a car (12515): PASS, seen twice (runs/keep/user/b43_car_throw.jpg: hood and door fly off, smoke). No jump at the change (head 0.8 / 0.7; 42: 16.3); one update later head 9.9 / 5.5.
  - FAULT, small: the man caught by the rider's hand jumps to the bike in one update, head 15-25 and feet up to 36, most when he was in a running strike (core: the hand measured to his place, not his body; potential fix in 44, some jump will stay). One camera step of 4.82 with it, else none over 1.5 in 11592 views.
  - Throws at speed: PASS (thrown.py; the script's own "NOT RUN" was wrong, it also asked for a place). At the full dragging speed, 0.65 as on 42, twice on open ground: 43.9 and 43.9 (HCTP's rule 44.0, as on 42; measured from the release, limit 0.5). Two more, 0.65 at the release after a slower drag: 43.8 and 43.9, PASS too (HCTP counts the speed at the release, core: BikeRelease 0x229fa0). The other two ended in a car. Not run apart: A let go during the throw.

- Ladder down in Times Square with A and the stick toward it (t43_ladder33b, aid only): PASS, as on 42: 12670 to the floor, body y -7.2 to -9.0 over the 20 updates after it, no step over 2, 0 critical. The pole's own foot (42's fault) follows as its own row.

- Taxis in Times Square (t43_taxi, PLAYED, normal opponent, no aid, 0 critical): PASS. Player 1 climbed a pole, jumped with A onto taxi 529_11, it blew up (u 3006), the blast took the opponent (12015, act 12615) and set off taxi 523_5 (u 3020). Player 1 fell 68 and lost 31 off each part. Heads and feet of both men: no step over 6 in one update, the largest at the landing. One explosion by a man, no pictures. NOT RUN: walking into a driving taxi.
- The same match went to its end: the opponent won at update 10071 (match over word 2), music and room sound faded out over 0.5 s (log only, nobody has heard it).

- Pole in Times Square (t43_pole, aid only, 0 critical): up with A, the jump with A (31 off each part) and the jump by himself after 642 updates: PASS. Down with Y: FAULT, as on 42: at the foot he is 59 under the floor for one update and rises for ten (u 1145-1155; head and feet say the same). The potential fix 39225846 is in the build and does not help. To core.
- Shopping cart (t43_cartin2, aid only, 0 critical): the shove hits (4 off each part, twice), PASS. Taking the opponent in: NOT RUN, he turned away during all three shoves (more than HCTP's 67.5 degrees), then my script stalled; it is repeated.

- Skin outdoors (the user's second list, point 9), exe_b43 with mods_b44, aid only, same wrestler, turned the same way, normal match camera (t44_lit34 / t44_lit31, 0 critical; runs/keep/user/b43_light_34_31.jpg): room 34 is NOT brighter or shinier than room 31. Skin of his upper body, two pictures each: middle brightness 70 and 69 of 255 in 34, 100 and 100 in 31; brightest hundredth 116 and 101 against 139 and 140. Only a thin light edge on his back in 34. The rule that folds the second light is in the code (light.cpp), so 43 has it with any set. NOT RUN: seen from the side the strong light of 34 falls on (it comes from behind the scene, 0.70 on the disc against 0.25 in 31, so he is brighter there by HCTP's own data), after coming through a door, and with the light halved.

- Steam valve in the Back Entrance (t43_steam2, aid only, 0 critical): A with the stick toward it turns it (12511), 2 of 2; the wall climb up to it (12503) works too. Nobody stood in the steam; the view hops 4.7-4.9 as the act starts (known, potential fix in 44).

- Opponent into the shopping cart (t43_cartin2 repeated, aid only, 0 critical): PASS, 2 of 2 when he faces the pusher (12965 -> 12967 -> 12971, 4 off each part); refused twice when turned away, as in HCTP. FAULT, on 42 too: when he rides to the end and falls out, he snaps 50 back to where the ride began (u 8303; 42: t42_cartin2 u 2971). No jump when the ride ends early. Inside the heave both men are out of line for one frame (u 8065). To core.

- Which way round the lights on the men go (t43_ldir30 / t43_ldir31, aid only, one white light per room, copied set mods_lightdir): FAULT, up and down are swapped. A light travelling down lights the men from below (tops of head and shoulders black, chin and belly bright); a light from the camera's side lights the camera's side, as meant. So y is wrong, z right; x right too (t43_ldix31: the light from the opponent's side lights the side toward him). Pictures runs/keep/user/b43_lightdir_close.jpg, b43_lightdir_x.jpg. In exe_b44 too; potential fix c93befbe in exe_b44l (44 plus the turned height), whose rows are still to run. The rest of 44's list runs on exe_b44l.

## Build 42 (exe 5734236d2556, source cec412ba, mods_b43; the first with main merged in), 23 Dec, tests running

**FIT TO PLAY: YES, with the known faults below** (23 Dec, 22:44). exe_b42 with mods_b43 replaces build 37 as the one to play. No crash and 0 critical in every run; the last open check, seven matches in one session, passed. Of the seven faults two are in 37 too (forklift, 6-MAN menu), one came with something 37 does not have (pole foot), four are not known for 37.

- Seven matches in one session (t42_sess, no aid, EASY, 40 s of play each, left by QUIT MATCH, `b42_session.png`): PASS. HCTP Back Entrance, stock PARKING LOT, ring match, HCTP Fountain Square, Back Entrance, stock PARKING LOT, Back Entrance: each starts in its own place, 0 critical, HCTP music and room sound only in the HCTP matches, the game's music back after each. Memory, private MB after each: 1874, 1945, 2138, 2090, 2091, 2132, 2095. The game's own heap at the load of room 30: physical pages free 36316 (1st), 31960 (3rd HCTP match) and 31960 (4th): one step of 17 MB, then level. Not covered: full-length matches, results screens after a win, RESTART inside the session. A first try was closed by my memory watcher (under 8 GB free on the PC), not by a fault.

Final list, P = played (no aid), A = aid only (quiet opponent), S = start only, L = log only:

- PASS, P: walk on foot, ride (player and COM), throws off the moving bike (distance), speed pair against 37, normal moves off / on, COM covers player 1, triple threat, fatal 4 way, COM up the ladder and through a door, taxis, match over word, music goes on after the end.
- PASS, A: player 1's cover (B), truck, fall in room 30, pole Y / X / by itself, ladder down in room 33, shower throw, valve steam, cart shove, exhaust, a carried weapon is not seen in the door scene. PASS, S: 6-man with THREE STAGES off, picture before the match (two rooms), room 36's music. PASS, L: music end, pause, quit, restart. PASS: SYM main's two checks.
- FAIL, and is it in 37: forklift flip (P: IN 37 TOO, 23.7 in t37_bsit, t37_bsit2, t37_fffork). 6-MAN -> BACKSTAGE with THREE STAGES on (P: IN 37 TOO by its source, 8487b891 is in f11e6700, not run there). Pole foot after climbing down (A: NEW, 37 has no climb down from the pole). Jump of 16.3 when thrown off the bike into a car (P: NOT KNOWN, no such throw in 37's logs). View hops at pull and throw, and the small slide at getting on / off (P: NOT KNOWN, 37 writes no view log; the user saw jitter with bike, cart and forklift there). Carried weapon dropped on arrival (A: NOT KNOWN, nobody carried one through a door in 37's logs). Heading PARKING LOT (S: NOT KNOWN).
- NOT RUN: blow beside a wall (41's strobing), running strike into a wall, HCTP weapon hit with the sound log, 6-man to its end, weapon through a door in a played match. UNSEEN: water in the shower, taxi kind 543.

- Camera on foot WITHOUT the aid, room 31, normal opponent, against 37 (t42_walk42 / t42_walk37, 0 critical each): PASS. Player on foot in 1139 / 1047 updates. Picture steps between frames one update apart: p95 14 / 13, median 2 / 4; steps 5 or more off their neighbours 13 / 43 (37 has most of them while the COM rides). 42's own view log: one hop over 3 on foot, 3.45, at the COM's change from getting on the bike to riding. `walkview.py`, `footcmp.py`.
- Bike, no aid, the COM (t42_walk42) and the player (t42_ride42, 535 updates on it, 0 critical): BETTER than 41, a slide is left. No more dip in height. Getting on hops 5.3-6.7 then 4.1-4.2, on to riding 3.2-3.7, getting off 3.15 (41: 7.2 / 5.9 and 4.0 / 5.0); the picture goes 18-22 dots over two or three frames. Riding: steady, no hop over 3. `b42_bike_onoff.png`. Core's potential fix 287aff3b is for build 43.
- Speed: PASS in the clean part: t42_ride42 60 fps, no doubled update in the first 1500 (no pictures taken, nothing compiling). t42_walk42's 40 % doubled (37: 8 %) came with a compile and 1476 pictures beside it. `slowparts.py`.

Aid only (the quiet opponent), 18:43-19:21, 0 critical in all of them, 0-1 % doubled updates in truck, pole, cart, exhaust:

- PASS: truck (walked off, run off, the COM whipped off: 660, lands in 676, hurt; 31 off each part for player 1), room 30's fall from upstairs (walked, run: the same), pole Y = climb down without damage, X = jump, left alone he jumps by himself after 638 updates, shower (12686), steam from the valve hits the COM below, cart shove takes the COM in (3 of 6 tries; the first two and one more were beside him), exhaust act 12685.
- FAIL, as on 41, the same numbers: pole foot after climbing down (`polefoot.py`: body 52.2 at the first update after the end, then 5.5 an update down to -8.9; the first step 59.4). Core's "root blend: taken at once" lines are there from u 1131, height 52.1 -> 52.8, and don't bring him down. To core.
  Core's cause: a height scale per act (1 after 12670, -0.17 for 2011's own acts) that eases by itself. Potential fix 39225846 for build 43: look for "root blend: height scale 0.99 -> -0.17 at once" and body y -7.2 then about -9, no 52. Also watch a man coming down a ladder (12670 too).
- Bike with the aid: as on 41 (the aid moves the camera, not judged).
- Throws at speed: see below (played).

PLAYED (rows from the menu, the pad, normal opponent, no aid), 19:21-19:38, 0 critical:

- Thrown off the bike: PASS (t42_far42, core's rule forward 19.3 + 32 x speed, 18 aside, +-0.5). At 0.65 at the release, three times, the man's place goes 43.9 each time (rule 44.0; first reported as 42.7, one update short); he meets the road after 33 updates and stops after 96-97 by our count (rule 34 for the throw itself). No body jump. Not run: A let go while throwing. From a standing bike seven more, 6.7-33.5.
- FAULT, small: a man thrown off the bike into a car (12515) jumps 16.3 at the change of act (3 of 3, u5280, 6718, 7369): the reaction starts at his place, not his body. Core has a potential fix for 43 (step under 3, note "his reaction starts at his body"). The 23.3 at act 460 is the log's: no jump. [Correction 25 Dec: this jump was measured by his place (pos=). By his head it is 0.4 to 0.5 where checked, so no jump to be seen.]
- Normal moves OFF (t42_normoff): a whole match, won by K.O.; the moves are the room's.
- Normal moves ON (t42_normon, `--backstage_normal=true`): the own moves play (5 lines), a pin wins, no K.O. **A man CAN be covered:** the COM covered player 1 four times; the last one was counted 1 - 2 - 3 (90 updates each) and ended the match. Player 1 covering the COM: not run yet, he was never on his feet beside him; a run on EASY follows.
- The COM follows up the ladder in room 30 (t42_follow): PASS. Through a door: not run, player 1 lost the match first; repeated on EASY. The same for a weapon through a door (t42_weapdoor, lost at u 8543).
- Triple threat and fatal 4 way, HCTP BACKSTAGE from their own menus (t42_tt, t42_f4): PASS, 3 and 4 people in room 30, nearest pair 4.7 / 10.0 apart.
- 6-MAN: FAIL, and not HCTP's: 6-MAN -> BACKSTAGE opens THREE STAGES OF HELL's list (t42_six). Both submenus have the node id of LADDER's row since main's 8487b891 (23 Oct, in 2.1.6 and later). To Main and hctp-rules. The row itself is tested once with THREE STAGES switched off (six2). Main's fix 71d70af6 comes with build 43: BACKSTAGE stands after LUMBERJACK, before LADDER. To test there: both 6-MAN submenus open their own rows; B goes back from each, also after backing out of character select; LUMBERJACK still starts; one 6-man stock backstage match.
- Speed, the clean pair (t42_clean42 / t42_clean37: the same script, no pictures, no compiler in 26 of 26 readings each): PASS. 0 % doubled updates in both, also while the COM rides on 42. 55.6-60 fps (37: 48.3-60), the dips are loading; median draw 0.65 / 0.60 ms.
- Times Square, jump from a pole on to a taxi (t42_taxi): PASS as far as seen. 527_9 (kind 540) blows up under player 1, he lands in 676 and loses 31 off each part; 14 and 29 updates later 525_7 (542) and 523_5 (541) too; the blast throws the COM (12615), he gets up. Fire and smoke drawn (`b42_taxi.png`). Not seen: kind 543. One jump in the match, then player 1 lost it. The chain is HCTP's own (core, re_play_rules.md 11.4 points 4 and 5: distances 45, 97, 85 / 124 all fit), so PASS, faithful. Cars drive again 4-6 s after the blasts (pictures). Two tyres (weapon 169) are made at (43, -413) and (69, -454), about 137 and 141 updates after the first two blasts, none for the third: HCTP's rule (log times; outside the view in the pictures).
- Picture before the match: loaded and swapped in for both worlds (log), no shot of it yet; repeated with -VsShot.
- For SYM main, the same script on 42 and right after on exe_s1 (006bbc5091cc7087): PASS, PASS. HCTP Parking Lot with mods_b43 (t42_symh_b42 / _s1) and the game's own LOCKER ROOM A (t42_syms_b42 / _s1): 0 critical, the same 924 errors, no slow updates in the HCTP room; no log line kind that points to a fault on one side only.
- Player 1 covering the COM on EASY (t42_coverezon): NOT RUN, the COM was never down with player 1 on his feet beside him (15972 updates, lost). Next with the quiet opponent, aid only.
- Camera in the bike's pull and throw (t42_far42, view log): FAULT, milder than strobing: single hops of 6-9.8 at the pull (12687, six times), 5.4-6.0 at the start of every throw (12689), 8.2-8.3 when thrown into a car. To core. No strobing (flips.py) in the 24 other logs; a strike by a wall on purpose: not run yet.
- KNOWN FAULT on 42 (core; potential fix in 43): a man who walks into the parked forklift is pushed out every update and goes back in, then flips to its other side (t42_far42 u 15686, a step of 23.7; u 15766, 12.8). Steps over 4 in one update in act 20500, the number to beat on 43 (`tmp/walksteps.py`, 30 updates after a door left out): PLAYED room 30 0 in 9696, 31 23 in 14251 (1.61 per 1000), 33 1 in 10732, 35 0 in 135; with the aid runs, where the quiet COM is pushed about, 30 0.68, 31 2.99, 32 1.22, 33 0.67, 34 14.18, 35 2.84 per 1000. Run the forklift walk and plain walks of all rooms early on 43.
- Player 1's cover, normal moves on (t42_covon, AID ONLY: the quiet opponent, normal difficulty; first noted here as played, my mistake): PASS. B beside the lying COM starts the cover at once (234, then 1382 / 1385; three of three), the count runs 1-2-3, he kicked out twice (at 2) and the third one ended the match (match over word 00000001). X beside him is a strike (3850), no cover. The cover's act is 1382 / 1385, not 1380.
- 6-man (t42_six2, no aid, start only): PASS with THREE STAGES off: six men start in room 30 at their own places, rule 70, 0 critical. Not played to its end. With THREE STAGES on: main's menu bug, fixed on main for 43.
- What the result tests must expect from build 45 on, not from 42 or 43 (hctp-rules, re_play_rules.md 15.3 / 15.4, f9cda17c, from HCTP's code): no elimination backstage. 2, 3, 4 men and all team types: the first pin or submission ends the match for the man or his team. 6 men each for himself: always 10 minutes, whoever beats the holder becomes the holder, the holder at the end wins. K.O. only as a match option, off by default. A draw has no victory scene.
- Ladder down in Times Square (t42_ladder33b, AID ONLY): PASS. Act 12670, u 3225-3368, body y after it -7.2, then -8.8 to -9.0, no step over 2 in 20 updates. The slide at the foot (39225846) is the pole's fault only.
- Picture before the match (t42_vsw, t42_vsf): PASS, Back Entrance and Fountain Square each show their own room (`b42_vs_picture.png`). KNOWN FAULT on 42, small: the heading says PARKING LOT for both (it comes from the match type's record; core's potential fix ceb4dd88 in 43). Row for 43: Back Entrance, Fountain Square and one more each show their own name, and a stock PARKING LOT match right after still reads PARKING LOT.
- COM through a door (t42_fol2ez, PLAYED, EASY, no aid): PASS, both ways. He stands still during the door scene (moved 0.0) and is in the next room when it ends (door 204 -> 205 and back), placed there by the scene from wherever he stood (once 113 units off); he does not walk through himself. He fights on at once (strike 126 updates after arrival).
- Weapon through a door (t42_weapq, AID ONLY, `b42_weapon_door.png`): not visible in the door scene, PASS both ways. FAULT: the lid comes along but player 1 DROPS it on arrival, 2 updates after he is placed (u 4143, u 4796), no button pressed; it lies at his feet and can be picked up again (u 4491). HCTP deletes a carried weapon at a door; the user wants it to travel (hctp_audit ALL-33). To core. Played on EASY (t42_weapdoorez): not run, player 1 was fought off the ledge twice.
- Blow at a man on the ground beside a wall (t42_wall, PLAYED, room 31): NOT RUN. Blows at him on the ground happened, none beside the wall z -457; no strobing in them. One running strike with a hammer ended at z -451, inside the room; the second was not made. In the same log the forklift fault again: the COM jumps 23.7 at u 8844 and 10944, the view 11.85 with him.
- Room 36, dry Fountain Square (t42_r36, start only): music PASS, vol 1.47 and "bgm02.mp3 at 3.3 dB (theme_gain)", 0 critical.
- Quit and restart (t42_audio_quit2 / _restart2, log only): PASS. QUIT: music and room sound stop, game music back 2.5 s later. RESTART: music and room sound start again, one ambience handle, later fade 0.5 s at the match's end.
- Forklift walk (t42_fork, AID ONLY, `next_src/forkwalk.py`): the known fault, for comparison with 43. Walked and run straight in from west, east, north, south and a corner: steps over 4 in 3 of 10 ways (corner 7.3; west run 5.9; corner run 7.4 and 6.5), never inside the box. All of the run: 12 steps over 4 for player 1 in 4945 updates, 32 for the COM in 4689 (4.57 per 1000 together).
- Weapon hits: the game's own Play_weapon_TrashCan_strike plays with mods_b43 (no HCTP weapon sounds in this set): as expected (hctp-audio). Music starts at vol 0.88 in rooms 30, 31, 33, 35 and there is no dB line: right too. Room 36 (vol 1.47, 3.3 dB) follows.
- Match over word: 0D while loading, 0 at the start, 00000002 at the K.O. (off), 00000001 at the 3 of the pin (on). None in the pause menu.
- Music at the match's end (log only, nobody heard it; test start in room 30, COM against COM, t42_audio_end, 0 critical): PASS. K.O. at 20:51:01; the music goes on behind the end's menu; at the way out 11.7 s later "the match is over: music and amb fade 0.5 s", "music stop", "amb stop 30", "jukebox: let go", then "game music unmuted". The two played matches agree: no stop in the 8-12 s after their ends. Pause and resume (t42_audio_pause): PASS, one of each, no "match over word" line.
- QUIT MATCH and RESTART MATCH: NOT RUN, my script answered NO at "Are you sure"; repeated with YES.

## Build 41 (exe 85640765eaa3, source 2c518c9b), 23 Dec

**FIT TO PLAY: NOT AS IT IS** (23 Dec 17:05, tests not finished). The view jumps one or two frames when a man gets on or off the bike (seen in two matches without the aid) and, rarely, at a strike beside a wall. No crash, no critical error in any run. NOT JUDGED: the camera on foot without the aid (one run with too few frames on foot, ten starts stopped or cut short: the PC was short of memory). Main and core, 23 Dec 17:12: the walk is not repeated on 41. It and the rows not run on 41 (shower and training room, cart, steam, exhaust, fountain, throws at speed, short match) go to build 42 with mods_b43, against 37.

- Camera on foot: SAME as 37 (AID, room 31, mods_b40; 37 with mods_b36; same script, 640 unbroken frames each, 0 critical). 95 % of the steps are 2 pixels or less on both. 40's slides of 4-7 pixels are practically gone.
- OLD fault, on 37 too, taken for measuring errors before: the picture jumps sideways and back within one frame (of 640 pixels: 41 8-43, six times; 37 7-17, three clear ones). Every one of them is on or next to a frame with two game updates [L]. Single steps that stay: 41 15-31, 37 up to 35. `tmp\sadstep.py <name>` measures by direct difference; `keep\user\b41_walk_jumps.png`, `b41_walk_jumps_on37.png`.
- Corrects build 40's section: "a few single steps of 32-53 pixels in 37's run ... repeated patterns can fool the measuring" - such steps are real.
- CORRECTION to the one-frame jumps above (core, from these logs): they come from the test AID, not from the camera. SVR2011_TEST_HCTP_IDLE1=1 puts wrestler 1 back on a remembered spot at each frame's start and the view is built there; the update then moves him to his real place. 41's hop at 1748/49 and the lasting steps (the aid's new spot, half of 10) are traced; the small ones at 1821-1844 inferred. "41 on foot = 37" holds, both with the aid. Nothing here speaks about the user's flicker. The camera on foot has to be judged in a match WITHOUT IDLE1 / PARK1: not run yet.
- Falls off the truck (room 31, t41_truck): PASS, AID, 4 of 4 (player walk and run, COM by himself and after a whip): 660 once (28-30 updates, sup=00 from its first update), then 676, up again; 31 off each part of 120 for the player, 20 of 100 for the COM. Room 30's upper floor (t41_fall30): PASS, AID, walk and run, 31 each. Nothing passed through. `b41_truck_sheet.png`, `b41_fall30_sheet.png`.
- Pole and bike throws: not run yet (stopped by my own memory limit, 8 GB free commit; repeated).
- Bike ride (t41_ffbike, mods_b40, AID): the view HOPS while he gets off. Logged hops over 3 on, getting on or off the bike (both men moved under 1): 39 20 (12), 40 10 (9), 41 23 (18); in 12947 alone 1 / 2 / 12. One run each. "eased men" falls to 0,0,0 and back (both men at u1860, the COM alone later). Visible, `b41_bike_steps.png`. Sent to core; the aid may cause the COM's part, so the same ride WITHOUT it is queued on 41 and 37. Rider stays on the bike, 0 critical.
- On foot, no aid, normal opponent: 37 done (t41_play37, 640 frames: steps p95 6, max 16); 41 NOT RUN yet (4 tries stopped for memory), so nothing to compare.
- Pole: NOT RUN (4 more tries stopped for memory).
  Core's reading of the ride: u1859-1861 is a REAL fault of 41 (on the first update of 12947 the man is read at his feet, and the camera's fade-out starts from that); the COM's zeros later are the AID (put back at floor height 0.0 while the floor gives -0.2). Potential fix for the build after 41, not built. The ride without the aid on 41 should show the step at 12947 and NO COM zeros (`zeros.py`); if the zeros are there too, tell core.
- Pole (t41_pole, AID, room 33): Y climbs down from the top, X jumps from the top (31 off each part), left alone he jumps after 639 updates: PASS. FAIL at the foot: after 12670 his body goes to y +52 and needs 9 updates to come up, the same numbers as on 40 and 39. Sent to core. `b41_pole_sheet.png`.
- Bike throw (t41_grab, AID): 1 throw, the rider stays on the bike, the thrown man's act runs to its end (153): PASS as far as it goes; no update was missing, so slow frames are not proven. Standing throws go 26.4 (39) and 22.5 (41, by the crates) from t=45 to where he stops (`thrown.py`). At speed: `b41_far.sh`, no aid, queued (user: a thrown man does not go as far as in HCTP; no pass or fail mark for 41).
- On foot, no aid: t41_play41 NOT JUDGED (held by the COM, 86 updates on foot). Repeated with 1900 frames, only the frames on foot count (`footstep.py`).
- Bike WITHOUT the aid (t41_ride41, normal opponent, 0 critical; the COM beat the player to the bike, rode it, dragged and threw the player and got off). FAIL, confirms core: the view steps when a man gets off, u2130 / 2131 hops 4.0 and 5.0, aim y -11.7, -11.1, -14.4 (raw -11.5), a 10 dot step in the picture; and when he gets on, u1001 / 1002 hops 7.3 and 6.0 (the other man was lying). The COM's zeros in 20500: none in 1054 view lines, so those were the aid. While he rode: no hop over 3 but one of 3.3 at the change from getting on to riding (u1080).
  Bike throw by the COM, played: the player goes 12689 -> 12217, stuck to an object 1 away (standing bike, by the trailer), the rider back to 12940 after 81 updates and still on the bike: PASS. No missing update in it, so slow frames stay unproven. `b41_noaid_bike.png`.
  The player's own ride without the aid: NOT RUN (he never reached the bike).
- NEW on 41, no aid (t41_play41, 0 critical): the view strobes when a strike lands on a lying man beside a wall. u1969-1982, COM act 3940, place 0.1-1 past the wall z -457, hips 21 away from it: aim back and forth by 11, picture steps 21-27 / 16 dots on 8 of 12 frames (`b41_blow_view.png`). Likely cause: Sweeps() puts him back with PlaceBody, body on place, and the next update has the body out again [the link to the view from the log, not from a build]; the code is of 17-22 Dec, so not new in 41. 10 of 151 older logs hold one such flip, this is the only series (`flips.py`). To core.
  Same run: the bike's view step again (on: 7.2 / 5.9, off: 4.0 / 5.0); the COM's standing throw on open ground 23.0, body jump at 443 3.6. The walk: NOT JUDGED, 142 of 1900 frames on foot; repeated from the match's start (`b41_walk.sh`).

## Own run into objects (core, 24 Dec; code against re_play_rules.md 2.2 and re_hctp_rules.md 1.1)

The user on the SYM build: "Player 1 simply running into objects triggers there hurt thing when it should not only really for whipping".
Ours, read in the code; no run made for it. The update logs kept from about build 33 on have 70 own runs; the only new acts within 5 updates after one
are three getting on the bike and two weapon pick-ups. Few of those runs met an object, so this proves little.

* **HCTP and ours: a plain run does something**
  - hurt: the crate cart while it rolls (30; striking and whipped men too), a taxi passing at speed (33, walking men too), an open steam jet (30, anybody),
    the swinging sandbag (32), the forklift's dropped crate (31)
  - no hurt: into the crate's front (30, 12032: he goes in and is shut in), up a climb wall (cars, crate, cage, ladders, the truck, box platform, the 33 walls),
    the fountain's rim (35, 12021), the water (36, 12028), the lions (35), pushing the sandbag (32)
* **HCTP and ours: whipped, a strike or a running strike, never a plain run:** railings, pipes, drums (30), cars, fence, generator, drum can, equipment box (31).
  The striker himself is not hurt, but for the drums and the generator.
* **Whipped or a running strike only:** cardboard (30), the wall (32).
* **Whipped or falling off a height only:** lockers, toilet, showers, TV, shelves, pipe stands (32), shop windows (33).
  Ours also took a man let go of by a grapple there (on the floor, 2011's falls flag): repaired for 44, 10ff93a8, potential.
* **Whipped by a man with his back to it:** crate, trailer, fountain (the pair acts).
* **Left:** a walking man or a held stick climbs walls too on 42 and 43 (ours); 44 takes that out.
