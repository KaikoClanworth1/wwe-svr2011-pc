# User play-test, 22 Dec 2026 (build 25, mods_pal4, started from the menu rows by hand)

The user played "HCTP Backstage" with their own pad against a COM opponent and wrote this list. It outranks every
"works" in status.md: those results came from scripted runs with test aids (placing, whip, pickup, idle), not from
play. Log of the session: `E:\SvR2011 Work\hctp\runs\keep\user\userplay_1222_game.log`.

The user's words, numbered as given:

1. collision is still off
2. I can jump through the floor if the ai is below me at any point.
3. ai does not know how to follow me up ladders etc.
4. can't interact with objects (it should be press Y to get into the forklift or interact with the pipes etc)
5. when going from the parking lot to the outside it plays the door opening sound
6. physics on the characters are completely broken in places: limbs bending wrong, character merging into the
   ground, breaking animations etc.
7. the parking lot electric throw worked PERFECTLY and looked great.
8. shaders are wrong for the map (could we try and translate the HCTP ones over to give it that HCTP look?)
9. door animation is there but it's still rotated wrong, and the sound is too loud and I think might be the wrong
   one, but works.
10. can't throw the npc into objects to force them to climb etc like in HCTP.
11. the cage in the main backstage still looks off: it's missing half of the sides of the cage and the top is see
    through etc.
12. can't get on the forklift.
13. can't climb the helicopter
14. ai does not follow the player
15. can jump from any height THROUGH objects instead of it being limited to the jump points of HCTP
16. can't throw the ai into the pipes or bins etc. only some items work.
17. soundtrack still plays SVR11 instead of HCTP's

Decisions taken from it (coordinator):
- Y is the one interact button for every object (forklift, valves, pipes, switches, helicopter ladder, doors), as
  the user says HCTP has it; A stays 2011's weapon pick-up.
- Every test from now on has a "played" form: match started from the menu row, a human pad against a COM, no aids.
  A result reached only with an aid is written "aid only", never "works".
- Item 7 is the reference for what "right" looks like.
