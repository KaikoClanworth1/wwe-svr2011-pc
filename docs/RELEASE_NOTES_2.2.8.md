💬 **Join the Discord:** https://discord.com/invite/QhGSuDKHwk

**Download:** `SvR2011-PC-v2.2.8.zip` for PC (Windows 8.1 or newer, Linux / Steam Deck through Proton) - or `SvR2011-Android-v2.2.8.apk` on its own for Android. `SvR2011-Mods-v2.2.8.zip` holds the bundled mods. `SvR2011-Switch-v2.2.8.nsp` is for a modded Nintendo Switch - ⚠️ this build **hasn't been tested on a console yet**, so please report how it runs.

⚠️ **Only download the port from this GitHub page.** It's free. If someone sends you to Telegram or asks you to pay, it isn't us.

Fixes marked "potential" couldn't be fully proven here, so please report it if the problem is still there.

## 🆕 New
- **Pick the same superstar more than once** - John Cena vs John Cena, or one superstar in two attires (exhibition, online, Universe and Story Designer; not in Road to WrestleMania or a Universe 30-man match). If two copies win a tag team title, the old champions keep it. Option: Gameplay > same_superstar_twice (on).
- **Special Guest Referee** - PLAY has its own **SPECIAL REFEREE** section with **ONE ON ONE**, **TAG TEAM** and **TORNADO TAG**: the CPU referees as the superstar you pick, or choose **YOU REFEREE** and count the pins and count-outs with A (a pin holds until you count it). A REFEREE tag marks the referee's panel on the select screen. No story scenes in or after these matches.
- **Cutscenes from WWE '13, 2K14 and 2K15 in Story Designer** - the Mod Maker's new **Cutscenes** tab (Moves & entrances) lists 117 scenes from your own game disc; watch them there, then save them as a mod or install them. In Story Designer they're in the game's own sections with the game in front, like "[WWE13] ASSAULT WITH CHAIR 1". The three games hold the same scenes, so one disc is enough. Captions only: the voices, sounds and facial animation aren't converted.
  - If a scene's mod is missing, the story still loads and plays another scene in its place; the real one is back when you install the mod again.
  - ⚠️ Stories with these scenes can't go to Community Creations, and **2.2.7.1 and older crash on them**.
- **Preinstall (PC launcher, Mods tab)** - gets every mod that's on ready without starting the game, so the next start is faster. Cancel stops it safely, and mods that can't be prepared are listed with the reason.
- **Loading bar at the start** - shows which mods are being prepared instead of a black screen. ⚠️ The first start after updating prepares your move packs again, once, so it can take longer.
- **Online:**
  - **Your opponent's mod entrance music and movie** now play on your side when you both have the same mod with the same files (before: silence and a wrong or blank movie).
  - **Backstage brawls** for Triple Threat, Fatal 4-Way, Tag Team Tornado and Handicap Tornado - pick the area in PORT RULES.
  - **Royal Rumble size** - 10, 15, 20, 25 or 30 men in PORT RULES.
- **Edit Superstar** (PC launcher, Saves tab) - change a Created Superstar's name, short name, gender, weight class, the 7 attributes (1-100) and height. Your save is backed up first.
- **Android: Movies & music tab** - add your own entrance songs from the phone; pick them in CREATE AN ENTRANCE > MUSIC > CUSTOM MUSIC.
- **CREATE AN ENTRANCE: clearer names** - USER PLAYLIST is now **CUSTOM MUSIC** and USER MOVIES is now **CUSTOM MOVIES**, in all five languages. The music and movie lists now open on that row, in Easy and Advanced Creation; entrances you saved keep their song and movie.
- **Higher frame rates (PC, D3D12, experimental, off by default)** - in-between frames for 120 / 180 / 240 fps shown (`native_frame_interp` in svr2011.toml). The game itself still runs at 60. The VSYNC row gets **ON (VARIABLE REFRESH)**.
- **Mods page** always shows how many superstar mod slots are used.
- **Mod updates keep your in-game edits** - when a mod updates, the moves and the entrance are each kept if you edited them in game, or take the mod's new version if you didn't.
- **Story Designer: modded arenas** - pick an arena mod on a match's ARENA row and that match plays in it. Each match keeps its own. Without the mod, the normal arena it was made from plays. Your stories are backed up before the first one is set. Matches only, not scenes; changing the match type resets the arena.
- **Arena mods:** a **Far crowd** tick box in the Mod Maker for outdoor arenas.
- **Mod Maker:** warns when an entrance, victory scene or move comes from another installed mod, names that mod and its author, and can copy the entrance or victory scene into yours. Before, players who downloaded the mod got a stock entrance without any warning.
- **Problem reports** now list any game files that were changed or damaged.
- Faster drawing on PC (D3D12 / D3D11): the graphics command thread uses about half the CPU it did.

## 🛠️ Fixes
- **Character select:** the keyboard's picture no longer sits on top of a controller's. Every connected controller has its own picture; a keyboard player appears there once they take a side.
- **CREATE A MOVE-SET froze after picking a superstar** on phones and slower PCs running below 60 fps, mostly with a man picked first (potential fix).
- **CREATE AN ENTRANCE: Created Superstars' attires** - the ATTIRE row offers all of a Created Superstar's attires, each with its own entrance (before: attire 1 only). Renaming the superstar drops the entrances of attires 2-4.
- **Mod entrances mixed up** - a new mod could get an entrance number another mod asks for, so one superstar walked out like another. New installs are fixed; for mods you already have, use **Check entrance numbers** on the Mods page. It asks first: a mod it changes no longer matches other players' files online.
- **Universe: crash at the start or when a Created Superstar is removed** while a Universe title has no champion.
- **Movie Maker: some videos came out 10 seconds long** whatever Length you picked - videos whose file doesn't store its own length, like some .webm downloads. Make those movies again after updating.
  - ⚠️ Known issue on Android: the length is right now, but the picture of some .webm videos can still be choppy, changing only every few seconds.
- **Android: Movie Maker files were 10 times too big** - it now makes the same compressed movies as the PC (potential fix). Make a movie again under the same name to shrink it.
- **Superstars walking in the air** on their way to the ring in converted arenas with a flat entrance stage, like the WWE 2K17 arena (potential fix).
- **Crash loading a 6-person match** (Elimination Chamber) with big mod models, mostly on Android (potential fix).
- **Universe: Money in the Bank cash-in crash** on a night with many matches (potential fix).
- **Created Superstars' DLC moves swapped for default moves** in matches with the DLC and a move pack installed (potential fix).
- **Royal Rumble:** the same superstar could enter twice by chance (your own picks can still repeat); move packs past the game's memory limit for a Rumble's move banks (potential fix).
- **Arena mods:** two matches in a row on the same arena, with different arena mods or one with none, could show the first match's building again.
- **Online Royal Rumble:** the two players' matches could go their own ways when one of them had changed a superstar's moves in CREATE A MOVE-SET (potential fix). The CPU entrants now use the game's own move-sets online; your own pick keeps yours. The game also warns both players now if a Rumble goes out of step.
- **Commentary names missing** with ENTRANCE OFF on the VS screen (potential fix).
- **Community Creations:** with more than 220 downloaded and mod superstars, the superstar list for a downloaded move-set now keeps your newest mods (the oldest give way; the log names them). Before, the newest ones were missing (potential fix).
- **Mod Maker: a ported move could turn into another mod's move or not start** - it could get a number one of your superstar mods already uses. New ports get a free one, and the move check now names the other mod. Moves ported before may need porting again (potential fix).
- **Mod Maker:** importing a whole moveset now keeps moves that come from another installed mod's move pack, and DLC moves count as playable (potential fix).
- **Mod updates replaced your in-game moveset and entrance edits** (2.2.7 / 2.2.7.1).
- **Android: Discovery list froze** while it loaded (potential fix).
- **REPORT A PROBLEM** now shows the text you type.
- **Switch:** the Road to WrestleMania (Streak) backstage brawl gave a mod superstar the wrong controller (not tested on a console).
- The CUSTOM MUSIC notice now says where to add songs on each platform.

☕ Enjoying the port? **Support me (optional, everything stays free):** https://www.patreon.com/c/KaikoClanworth · https://ko-fi.com/kaikoclanworth · https://www.paypal.com/donate/?hosted_button_id=MS4C2WC38N3W2

💬 **Join the Discord:** https://discord.com/invite/QhGSuDKHwk
