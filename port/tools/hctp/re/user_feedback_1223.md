# User feedback, 23 Dec 2026 (build 37 + mods_b36, the user's own play)

The user's words, unchanged:

1. Fountain Square effects are super loud and annoying the water effect is playing strangly.
2. When using anything with a custom animations, Shopping Kart, Forklist, Bike, the screen flickers like make and the player jitters in the animations.
3. Can't pick up the COM player when on the bike like in hctp and throw them into things while on the bike.
4. Forklift box is offseted wrong so it clipping in the forklift, and the boxes dont come back when you hit the box trigger like it does in hctp.
5. no water effect in the shower part (so we are missing a few effects)
6. jittering and physics seem fixed on the player.
7. Climbing the pole in time squere and hitting y to climb down just makes us jump off and the animation plays at the base of the pole, instead it should play the jumping animation at the top of the pole. and only jump if you press X like in the rest of the game
8. Shopping Kart wont let me shove COM into it like in HCTP.
9. When throwing COM into the cars in the parking lot, at somepoint they need to explode and send the thrown player flying.
10. When coming of the truck in parking lot the players always need to fall and take damg there is no save way down exactly like in hctp

## Coordinator's reading (mine, not the user's)

- 6 = the limb fault is confirmed fixed by the user (limb physics off in HCTP rooms, build 32 on).
- 2 is the top item: flicker of the whole screen + jitter of the man while on the cart, forklift or bike. Our tests never looked at the picture frame by frame while riding.
- 10 against the earlier "match the original exactly for falls": our decode said falls deal no damage. The user says the truck has no safe way down in HCTP and the fall hurts. hctp-rules must re-check the truck (room 31 trailer) in the disc data: which act plays coming off, and its damage.
- 3, 8, 9: HCTP rules to decode first (grab from the bike and throw into objects; man put into the cart; car damage count then explosion + launch).
- 7: on the pole Y = climb down (no jump); X = jump, and the jump act starts at the top of the pole.
- 4: box position on the forks; the reload trigger did not bring boxes back in the user's game (worked in one of our tests on build 32).
- 1, 5: audio level/loop of the fountain; the water picture in rooms 35/36; shower water missing in room 32.

- 9, DECIDED by the user (23 Dec, in svr-fighter's chat): no explosion for the parking lot's cars, "keep it same as HCTP own". Closed, nothing to build.
