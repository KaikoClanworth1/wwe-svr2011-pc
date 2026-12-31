# User play-test 2, 22 Dec 2026 (build 27, new mods_pal4; started 07:41 from the menu rows)

"Ok so a lot of issues still but things are better." The user's words, numbered as given, then their 13 marked
screenshots (copies: `E:\SvR2011 Work\hctp\runs\keep\user\fb2\`, numbered as the user sent them).

1. AI still struggles with basic movement around the place, for example being in the cage they don't know how to get
   out.
2. animations are off: some are rotated wrong, or don't anchor the player to the point of the animation, for example
   shaking the cage or throwing the ai into the box in the boiler room. The boiler room one is annoying because the
   player animation is fine but the ai is rotated 180 from the looks of it.
3. falling off objects doesn't work like it does in HCTP: you don't take damage or do the falling animation all the
   time.
4. still having issues with the players' limbs being disconnected.
5. in the parking lot, throwing the ai into the big truck plays the animation of him being thrown into it even if the
   player is not near them. It should be: thrown into it, the ai gets stuck on it (like the REAL backstage of SvR11),
   then the player can grapple to activate the animation.
6. ai should not be allowed to move between locations.
7. players should be paused for a few seconds while the game fades in when going to a new area, or you end up
   fighting before the screen fades in.
8. weapons need fully porting over, and things like trash cans and kendo sticks need to STOP randomly spawning when
   you throw people into things.
9. very shiny in the outdoor area; it does not do this in the rest of the places.
10. when throwing him into the lockers he always appears in the right one, even when thrown into the left one.
11. throwing into the shower: the animation works but is rotated or in the wrong position.
12. blue chair needs porting.

Screenshots (what each shows; the red marks are the user's):
- 3.png   room 30: the player stands in front of the wall switch panel in a pose (arm across the chest) that isn't
          at the panel - an act not anchored to its object.
- 4.webp  room 31: the electrical boxes behind the railing, question mark on them, an arrow to the COM, who pushes
          against the trailer by the crate stack, and an arrow to the player far away at the left: point 5.
- 5.webp  room 31: the player's lower leg is gone into the floor; the COM lies bent above the ground: points 4 / 2.
- 6.webp  room 33: the player is up on the "LIVE From Times Square" ledge, the COM crouches on the street by the
          ladder: "STUCK" - he doesn't come up: point 1.
- 7.webp  room 34: the player runs with a foot detached from the leg, and both men have a bright rim of light
          around them: points 4 and 9.
- 8.png   room 31: the player stands inside the back of the forklift's body, not on its seat.
- 9.webp  room 32: the COM in the LEFT locker's place with the posters behind him while the player faces him:
          point 10 (which locker).
- 10.webp room 32: the COM behind the shower glass, arms up, turned or placed wrong: point 11.
- 11.png  room 32: a flat blue chair lying on top of the shelf unit: point 12 (the chair's model is wrong).
- 12.png, 13.png room 30: the COM stuffed in a drum lying on its side, a trash can standing beside it: point 8
          (things spawning) / point 2.
- 14.webp room 30: the player at the ladder, the COM inside the cage, a line from the switch panel to the cage:
          point 1 (he can't get out).
- 15.webp room 30: the player in the cage-shaking pose standing clear of the cage, the COM inside: point 2 (not
          anchored).

Decisions taken from it (coordinator, from the user's words):
- The COM never starts a door or gate by itself (6). When the player goes through, everyone still arrives together.
- After a door, pads and the COM stay held until the fade-in has finished, plus a short moment (7).
- The trailer in room 31 works as 2011's own backstage objects do: a whipped man sticks to it stunned; the pair
  animation plays only when the player then grapples him there (5). Check every pair act for the same rule: the
  attacker must be there.
- Nothing spawns from a throw (8). Weapons appear only where HCTP places them, and all of HCTP's weapons are ported
  (the chair included, 12).
