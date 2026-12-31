# User instructions, 23 Dec 2026, evening (their words, unchanged)

Fix Differences + add anything we missed from HCTP also fix the truck whipping where they need to have there back to it like the real game or however they do it in the real game.
It is fine to turn this into a .svrmod as it IS a MOD not part of a our git. so add that to the plan.

## Coordinator's reading (mine, not the user's)

1. Fix every known difference from HCTP (gravity 0.09, second landing limit, pole leap speed, generator answering strikes with his back to it, gate angle, bike throw distance, taxi rules, victory scene after the match, and any other in the notes). No questions to the user: HCTP's behaviour is the answer.
2. "Add anything we missed": a full audit of HCTP's backstage against the port - every object, interaction, pair act, weapon, effect, sound, camera rule, COM rule and scene HCTP has in stages 30-36, each marked in the port as done / differs / missing - then build what is missing.
3. Truck (room 31 trailer): the whip into it must work by HCTP's own condition (the user remembers: the man's back to the trailer). Decode the exact rule and match it. Second list, point 5, is the same item (thrown man stays on the trailer, then the grapple starts the scene).
4. The HCTP backstage is to be delivered as a .svrmod package: it is a mod, not part of the git repo. The converted data stays out of the repo as before; the package is built from the mod set. Add packaging to the plan: package layout, what the launcher/Mod Maker needs to install it (rooms, worlds, shared music folder, weapons, vs backgrounds), and backstage mods being switched off in the released game.

## Added by the user later on 23 Dec (their words, unchanged)

If it better to have the all interactions be A like in hctp then do that. doors etc.
Walking into blackness needs fixing in the real game there is SOMETHING behind those doors.

Coordinator's reading (mine): (a) the user releases their earlier "press Y" wish: interactions, doors included, may use HCTP's own button, mapped to A, with HCTP's own conditions - audit row ALL-04 becomes "as HCTP". My call: yes, do it as HCTP. (b) in the door scene the man walks into black; in HCTP something is drawn behind each door. Find what HCTP shows there (model pieces behind the door leaf, the next room, a corridor piece) and show the same.
