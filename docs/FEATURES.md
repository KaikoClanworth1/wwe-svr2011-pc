# WWE SmackDown vs. Raw 2011 PC Port: features

Everything the port adds to the game, as of v2.1.3 (15 October 2026): the core features first, then what each release added.
"New in 2.0" marks what this release adds; "Experimental" marks what is
still being tested.

## Platforms

- **Windows** PC: the recompiled game, Direct3D 12 (or Vulkan: *Experimental*).
- **Steam Deck / Linux** through Proton: Deck defaults, updates without `tar.exe`.
- **Android** phones and tablets (arm64, Vulkan): the APK is released beside the PC game and is all a player needs (it installs the game from their own disc image on the phone), landscape only, 720p default render scale on phones. Runs the screen at 60 Hz on 120 Hz phones. *(60 Hz: new in 2.0.)*
- **Laptops with two GPUs** use the fast GPU, and one GPU for both renderers.

## Graphics and performance

- **Native renderer**: the game's Direct3D calls drawn on plume (Direct3D 12 or Vulkan) instead of the emulated Xenos GPU. Falls back to the emulated renderer when stuck or when its shaders are missing.
- **Resolutions** from 720p (the console's) to 4K, anti-aliasing, VSync, steady 60 fps.
- **FRAME RATE** (*30 fps: Experimental*): 30 or 60 fps (DISPLAY tab and the launcher's Settings). The game always runs its own 60 Hz timing (its world steps once per 60 Hz tick, drawing once a frame), so speed and physics stay right at 30 fps and on a slow PC. 30 applies in matches; menus always run at 60. VSync off no longer makes the game run too fast. *(New in 2.0; 9e529d3, 224faa9, 0b15618.)*
- **60 fps entrances and cutscenes** (the game's 30 fps scenes run its own 60 fps mode), optional.
- **Any screen shape**: matches and entrances fill ultrawide, 16:10, Steam Deck and foldable screens. Menus stay 16:9.
- **GRAPHICS page** in game: *My WWE → Options → Graphics*, DISPLAY and QUALITY tabs.
- **Display modes**: WINDOWED, BORDERLESS and FULL SCREEN (exclusive); **F11** switches window / full screen. *(New in 2.0.)*
- **Sharp wide shots**: the game's own soft filter (made for 720p) blurred wrestlers in wide shots at higher resolutions; off by default, with a SOFT FILTER option to bring it back. *(New in 2.0.)*
- **DEPTH OF FIELD** and **MOTION BLUR** options (QUALITY tab). *(New in 2.0.)*
- **Shader work done ahead**: compiled pipelines saved between runs (D3D12 pipeline library, Vulkan pipeline cache), the 298 known pipelines built in the menus with a progress bar ("Prepare graphics"), and shaders shipped as one pack file per API. *(New in 2.0.)*
- **Performance work**: XMP 10 ms throttle removed (39 to 60 fps), GPU waits yield the CPU, cheaper register writes, threaded command recording on phones, cheaper per-draw work in heavy entrances, texture checks back off.
- **Entrance frame drops fixed**: since v1.0.3, entrances could fall to single digits as they started (graphics copied back to the game's memory that it never reads); now only the images the game reads are copied. *(New in 2.0.)*
- **Rendering fixes**: Superstar Threads attire colours, saved outfits, Tyson Kidd's portrait, MATCH HIGHLIGHTS free space.
- **Created Superstar portraits**: FINALIZE now stores a real portrait (they were black or garbled), so menus and Community Creations previews show the superstar. *(New in 2.0.)*
- **Custom GPU drivers on Android** (*Experimental*; Mesa Turnip and Qualcomm packages through libadrenotools), with crash and start-up checks that fall back to the phone's driver. *(New in 2.0.)*
- **Frame-time logs**: median / slow-frame figures every 5 s, and on phones the thermal state and CPU clocks (for stutter reports). *(New in 2.0.)*

## Game additions

- **Superstar Looks**: *Create Modes → Superstar Looks* puts a Created Superstar's hair, beard, hat, glasses, horns, headwear, piercings and clothes on a stock superstar's attire, fitted to their head and body (saved in `Mods\StockLooks\looks.txt`). Limits: parts painted on the CAW's skin (moustaches, painted beards, masks, face paint, trunks, tights) can't move to another body; clothes go on over the superstar's own trunks, boots and pads, which can't be hidden, and bulky gear (knee braces, big trunks) can show through tight clothes when they move; loose parts (jacket tails and the like) don't sway. *(New in 2.2.7.)*
- **Custom arenas in Story Designer**: a story's matches (the *ARENA* row, SELECT ARENA's custom pages) and scenes (a row for each custom arena in the scene's place list) each play in their own custom arena; the arena it was made from plays while the mod is gone, and the custom one comes back with it. *(Matches: new in 2.2.8. Scenes: new in 2.3.0.)*
- **Road to WrestleMania VS. UNDERTAKER as a superstar mod, no Created Superstar needed**: below CREATED SUPERSTAR a MODS panel (DOWN, then A) lists the superstar mods installed; the story plays as the one picked, and nothing is added to your save. With no mod installed the panel says so. *(New in 2.3.0.)*
- **UNIVERSE SCENES** (*OPTIONS → GAME*, also *EDIT UNIVERSE → EDIT CUTSCENES*): how often a played WWE Universe match gets one of Universe's own scenes (run-ins, attacks before the bell, after the match) - GAME'S OWN, 0 never to 100 every match the pair has one for; counts for exhibition matches too while WWE Universe is on. *(New in 2.3.0.)*
- **User entrance music**: *Create An Entrance → Music → CUSTOM MUSIC* plays songs from the `Music` folder, on Windows and Android. *(Android: new in 2.0.)*
- **User entrance movies**: *Create An Entrance → Movie → CUSTOM MOVIES*, any video turned into a Bink titantron movie by the launcher's movie maker; movies fill the big screen, with the superstar's bottom strip.
- **10 HD logos** per Created Superstar instead of 2 (`Saves\.logos`).
- **Paint Tool: 10 pages of 20 logos** (200 instead of 20); grid edges change pages, the Superstar logo picker scrolls all pages. *(New in 2.0.)*
- **Divas against male superstars**: pick a diva, switch back to WWE SUPERSTARS and pick a man; the match plays normally. *(New in 2.0.)*
- **Managers playable**: the "?" tile on character select is now an **M** tile named EXTRA; it opens a list of Stephanie McMahon, Theodore Long, Hornswoggle, Paul Bearer and Tiffany (instead of the random pick), and they wrestle full matches. *(New in 2.0.)*
- **More match types** in the PLAY menus: Falls Count Anywhere (1v1, tornado tag, triple threat, fatal 4-way), 15- and 25-man Royal Rumble, 6-man Lumberjack, Backstage brawls for triple threat, fatal 4-way and 6-man (7 areas), and **FREE-ROAMING BACKSTAGE** (Road to WrestleMania's whole backstage, all rooms, with a closer backstage camera; *Experimental*) in every BACKSTAGE list. *(New in 2.0.)*
- **Replays can be switched off**: REPLAYS (DISPLAY tab) skips the instant replays after finishers and the highlights at the end of a match. Highlights that stall (seen on a Steam Deck: a won match never ended) are skipped after 8 s. *(New in 2.0.)*
- **Five languages**: English, French, German, Spanish, Italian, in the launcher and in game; **LANGUAGE** has its own entry in *My WWE → Options*. *(Own entry: new in 2.0.)*
- **Achievements page**: *My WWE → Achievements*, console-style, tracked by the port. Since it was added, B did nothing in *My WWE → Options*; fixed, existing installs are repaired at start-up. *(Fix: new in 2.0.)*
- **DLC** counts as fully licensed (Bret Hart and the rest).
- **Discord Rich Presence**: menus, entrances, matches.

### New in 2.3.0

What has been tested and what hasn't is in [the checklist](CHECKLIST_2.3.0.md).

- **Backstage rooms from Here Comes the Pain and Shut Your Mouth** (they come with the game, switched on): 7 and 14 areas with their own rules, weapons and vehicles, from room to room in one match, and from the ring up the ramp and back with BACKSTAGE ACCESS on the match card (off at first). I QUIT and SLOBBER KNOCKER: ANYWHERE in Shut Your Mouth's rooms, offline.
- **Those rooms online**: PC with PC, PC with a phone and phone with phone, up to six people. Not on Switch.
- **96 more match types** offline, few of them tested, and **King of the Ring, I Quit, Gauntlet Turmoil, Defeat the Clock** and your own three falls for Three Stages of Hell.
- **Up to 100 weapons in Extreme Rules**, **weapon mods** with their own model, picture and sounds, and **new championships** with their own belts.
- **EXHIBITION SCENES**: how often a one on one match gets a story scene before or after it, off at first.
- **Mod Maker**: Blender with one button, Room Maker, bigger arenas with a warning (up to 1,150,000 points on a PC), stage height and Flat, announce tables, announcer calls, superstars, objects, songs, movies and arenas from WWE 2K24, and an app for Android.
- **Experimental in the Mod Maker**, never tried in a match: an arena's own lights, placing the way backstage, and a weapon's own damage, weight, hit area and place in the hand.
- **Switch**: built, not tested.

## Online *(new in 2.0)*

- **Online matches, peer to peer**: Player Matches between games with no server needed on a LAN; over the internet a direct connection first (each game's public address; a **Friends** list of addresses in the launcher's Online tab), else through the server's relay, going direct as soon as it can. Both games step the match together (lockstep). Created Superstars, with their Paint Tool logos, can be used in online matches (63aabc9). Tested: two games on one PC, and PC <-> phone through sho-ti.me. ***Experimental*** *(leaderboards on the server to come).*
- **Community Creations** works again on the port's own server (https://sho-ti.me/svr), with player accounts (name and password).
- Upload and download Created Superstars (with their extra logos), Paint Tool logos (all 200 slots), highlight reels and more.
- **Superstars bring their entrance**: an uploaded Superstar carries its custom song and entrance movie (shrunk for upload); downloads put them in `Music` and `Custom Movies`. Movies on Android: not yet tested on a phone.
- The game's GameSpy traffic goes through a relay in the port; Android uses its own https bridge.
- Xbox LIVE texts and prompts removed from the menus.
- Server: `port/server/server.py`, with an admin dashboard and the match relay (`relay.py`).

## Input

- **Keyboard controls**: the PC keyboard plays as player 1 (alongside a controller). *(New in 2.0.)*
- **Type on the PC keyboard** wherever the game shows its on-screen keyboard.
- **Ctrl+C / Ctrl+V in Story Designer lists**: copy the moment, show or moment group under the cursor and paste it at the cursor (a moment on ADD is added at the end), as the game's own COPY/PASTE does, with a short notice. *(New in 2.0.5.)*
- **Ctrl+V / Ctrl+C in text fields**: paste the PC clipboard into the game's on-screen keyboard (story and superstar names...; accented letters and curly quotes typed as plain ones, kept to the field's length), or copy the field's text out. *(New in 2.0.5.)*
- **Story Designer copy and paste** (the game's own): press A on a moment for MOMENT MANAGEMENT - COPY/PASTE, COPY/PASTE MULTIPLE (several moments into another show or path), DELETE, INSERT; shows and moment groups have a copy too. Divas and male superstars can share scenes and matches (*mixed gender*). *(Mixed gender in Story Designer: new in 2.0.5.)*
- **On-screen touch controller** (Android default, any touch screen): MENU and MATCH layouts that switch automatically, an editor to rearrange it, and a **KEYBOARD** button that opens the phone's keyboard while the game's keyboard is up. Hidden as soon as a real controller is connected, with any controller backend; a touch shows it again for 15 s. *(KEYBOARD, controller hiding on every backend: new in 2.0.)*
- Controllers through SDL.

## Saves

- Every save is a **plain file** in `Saves` (headers in `Saves\.info`), easy to back up and share; old saves are moved over automatically.
- Copied saves without headers load again.

## Launcher (Windows)

- **Install** from the Xbox 360 disc image (ISO / XISO) or a game package.
- **Updates itself** from GitHub releases.
- **Settings**: renderer, resolution, VSync, input, audio, FPS counter, language, "Prepare graphics in the menus".
- **Online tab**: sign in, create an account, sign out; Server: Default or Custom; **Friends** (addresses to find for online matches). *(New in 2.0.)*
- **Saves**: backups, export, import, delete, and the **saves folder** (keep two installs' saves apart or shared; `saves_folder` in `svr2011.toml`, read by the game too). *(2.0.1.)*
- **DLC**: add packages or folders, checked before install.
- **Paint Tool**: the 10 pages of logos, import any image, export PNGs.
- **Movies**: the movie maker for custom entrance movies.
- **Android**: install over USB, or **Create APK Package** (the game and the app in one folder).

## Android app *(new in 2.0)*

- A launcher on the phone with the same tabs as the PC one: Play, Settings, Online, Saves, Paint Tool, DLC, Movies, Install, plus updates and the Graphics driver choice.
- Installs the game from a disc image or a package on the phone.

## New in 2.1.5

- **Upscaling** (GRAPHICS > UPSCALING and the launcher): FSR 1 (any GPU), FSR 2 (experimental, Direct3D 12 / Vulkan) and DLSS 4 (experimental, NVIDIA RTX on Direct3D 12). Off by default.
- **Match camera**: NORMAL / FAR / CLOSE / HIGH / LOW / RAMP (GRAPHICS > DISPLAY > MATCH CAMERA, the launcher), cycled in matches with BACK + R3, F4 or the Android CAM button.
- **Create A Superstar without limits**: no points, any number of layered parts (up to 36 a block); OPTIONS > DISPLAY > CAW LIMITS for the original rules.
- **Real bikes in entrances** (2K14 / HCTP models, headlight, the Undertaker's black bike), **SvR 2008 crowd fighting** (experimental), **the Streak as a mod** in Road to WrestleMania (experimental), **weapon mods** in OPTIONS > WEAPONS.
- **Mod Maker**: Bink 2 titantrons convert (with RAD Video Tools), a reworked Import FBX with a Materials tab, a PS2 attire picker, plain-words errors; fixed WWE '12-2K15 entrance outfits, hidden parts, SvR 2007-2009 diva fingers and WWE '12 limbs.

## New in 2.1.4

### Launcher
- A new look and a simpler **Play** page, with **Start Without Mods** (no mods load; your mods and saves are left as they are).
- One step-by-step **Setup** tab (install, setup, DLC, Android; the Mod Maker's tools as an optional step).
- **Mods** in three tabs: Installed Mods, **Discovery** (players' `.svrmod` mods through the online server) and Texture Packs.
- The launcher and the game share the same settings keys (full screen kinds, render resolution); saves exported from one install work in a fresh one.
- **SvR2011 Updater** installs updates, checks every file against the release's list, and the launcher fetches any missing files.

### Online
- The player count is the players actually online; matchmaking, a host-left notice, mods / DLC mismatch messages, a fallback online port.
- The NEWS panel on the ONLINE screen comes from the server and can change at any time.
- The server can switch matches to direct connections only or through its relay.

### Fixes
- Created Superstar save crash with Direct3D 11; Road to WrestleMania (Jericho weeks 6 / 12) crashes; WWE '13 / 2K14 ported moves freezing; pins with no kick-out; Three Stages of Hell First Blood freeze; fast replays / stuck at 30 fps; crashes in some custom arenas.
- Mixed matches: no DQ for a man hitting a diva, holds can win, the CPU fights either gender.
- Superstar mods with no usable moveset get a stock one of the same gender; mods' themes with the same name no longer swap.
- Mod Maker: the HCTP "missing: hctp2jboy" message, SvR 2008 Carlito, WWE 2K16 attires.
- Problem reports carry the game's logs, crash notes, the mods' text files and a CAW save summary.

### New
- Free camera / photo mode (F6 / F5 / F7 / F8, offline); CAW logos anywhere on the body.
- Arena lighting: dark ported arenas fixed (and repaired by the Mod Maker), ARENA BRIGHTNESS, entrance lighting in the match for arena mods; custom arenas' titantrons show their own screens in the match.
- Mod arenas fill the arena select in install order; Extreme Rules weapon choice (MY WWE > OPTIONS > WEAPONS).
- Superstar Threads for superstar mods, and the Mod Maker's Threads parts editor (paint the colour parts).
- Mod Maker: import a moveset, entrance outfits from any superstar, created entrances for mods, named entrance presets, free 3-axis move / turn in the Arena Editor, PS2 USA discs and single PS2 files.
- Performance overlay: Off / FPS / Full, in a corner (GRAPHICS > PERFORMANCE, F2).

## New in 2.1.3

### Fixes
- **Superstar mods whose CPU only reversed moves** (e.g. Jillian), with DLC Vol. 1 / 2 installed: the DLC's own move list hid the mods' moves from the CPU in matches, so a superstar whose moves were mostly new ones had nothing to attack with. The merged DLC copies now include the move list too.
- **A controller connecting late took player 1**: whoever pressed START now stays player 1 (keyboard included); a controller that connects later gets the next number. PC and Android.
- **Black screen at start** for players with a very long MY MUSIC list: the launcher cut the line when saving the settings and the file stopped working. The launcher reads any length and the game repairs a file cut this way; if the settings can't be read the game still starts.
- **Mod Maker: Arena > From my other games** failed for SvR 2007 - 2010 discs ("'Namespace' object has no attribute 'item'").
- **Launcher updates are all-or-nothing**: the update waits until the game and the Mod Maker are closed, swaps every file in only when all are ready, and checks them. If the game and the launcher are different versions (an update that didn't finish), the launcher says so and offers **Finish the update**.
- **Antivirus false alarms**: the launcher is smaller (it uses Windows' own C runtime) and the programs carry proper version, publisher and copyright information; downloads go to the game folder's Tools\.downloads.
- **Created Superstar uploads**: the game log now says why a Created Superstar is left out of the upload list (e.g. a DLC part).

## New in 2.1.2

### Fixes
- **Online: "Your mods don't match"** no longer hides sessions because of the match type switches (Mods\MatchTypes). Players switch match types on and off differently, so the switches are left out of the comparison; in an online match both games play the host's PORT RULES pick.
- **Mod Maker installs: "Could not write into ...\Mods\Superstars\... (is the game running?)"** when it wasn't: mods with a moves folder (ported superstars) failed at their first moves file. Installs now go into a folder of their own first and then swap in, so a failure leaves the installed copy as it was, and the message says what really happened (a program holding a file and which one, access denied, a path too long, a full drive).
- **Bundled mods after an update**: a superstar could stay in the list but vanish from the game (its model gone, the rest left) when a file was in use during the update. The launcher now moves the old copy aside before putting the new one in, so a failure leaves it untouched and says which program holds it. Bundled mods already broken this way repair themselves the next time the launcher starts, keeping their on / off. The Android app replaces mods the same safe way.
- **A superstar mod whose CPU only reversed moves** (Jillian, and any mod whose own moves pack was missing part of its motion files): such moves are now treated as missing, so the superstar keeps their base's move instead and fights normally; a warning lists them.
- **Asuka (ported from WWE 2K17) crashed or hung on NOW LOADING.** Two converter bugs: superstars whose hair moves could be too big for the room the game has (the blood overlays are now left out of those attires), and WWE 2K16 / 2K17 superstars with two or more attires had every attire named as the first one (the second was never offered and hung when picked). Ported superstars may need converting again: see [HAIR_RECONVERT.md](HAIR_RECONVERT.md). The mod doctor flags affected mods.
- 🧪 **Android: the left stick no longer turns into the D-pad** at random (it happened after the game's keyboard or the touch overlay's Keyboard / Online buttons had been used).
- **Mod moves now play in matches with DLC Vol. 2 / 3 installed.** The DLC carries its own full copies of the game's move animation files, so ported moves and the bundled superstars' own moves (Sabu, The Sandman ...) were missing in matches for most players. The port now builds merged copies of those DLC files (and their file tables) in Mods\PacOverlay and points the game at them; the DLC itself is only read.
- **The WWE Universe welcome screen came back at every start** when the game was closed before its first save. Accepting it is now written to the save right away. A Saves folder the game can't write to (read-only, Windows' Controlled folder access, OneDrive online-only files) is now logged plainly and shown as a warning in the launcher's Saves tab, instead of the game silently keeping nothing.
- **Royal Rumble entrants with custom music** (and any entrant whose theme is a menu song you switched off) no longer start a random song from your Music folder that never stops: the jukebox only acts in the menus.
- **PS2 superstars (HCTP, SvR 2005 - 2010)**: every texture was read 8 bytes off - green / yellow patches on some (SvR 2006 / 2007 Kane), shifted colours on others, 2007's white strip on top of the head. Fixed; converting them again is worth it. The 2006 / 2007 forehead bandage (an injury overlay) is left out like blood, and superstars with no picture in their game get one drawn from their model.
- **PS2 taunts** (HCTP, SYM, Just Bring It) are matched to 2011's taunts in the porting menus ("Taunt Austin 1" = Stone Cold's); before, every one was "not available".
- 🧪 **Android on Mali GPUs: the game closed right after starting** on some phones (the launcher was skipped, so Mali mode wasn't switched on). The launcher now always shows, and the game turns Mali mode on by itself and carries on without the graphics features Mali lacks.
- 🧪 **Android vibration on handhelds** (AYN, Retroid, Odin ...): their built-in controllers have no motor of their own, so nothing vibrated. The device vibrates instead (Settings > Controls, "Vibrate the device when the controller can't").
- **Start-up hangs are easier to track down**: when the game seems stuck, its log now notes which game thread is spinning and where.

### Mod Maker
- **Simple menus for porting**: **My game discs** (find every supported game disc or extracted folder on your PC once, by its id), **Make an arena step by step** (start from a 2011 arena, another game's arena or an empty hall; aprons and screens, crowd signs, ring and lights, loading screens), **Port an entrance**, **Port moves**, **Port taunts**, and Simple superstar's **From an older game** as a list of that game's superstars with their pictures ("Bring everything too" brings their moves and taunts, with progress and Cancel).
- **Port from one file**: a single character, arena or entrance file from any supported game, no whole disc needed (the game is recognised from the file).
- **Every arena of WWE '12 - 2K17** in a grid of pictures with their real names.
- **Full EPAC support in the pac editor**: every pac layout from SvR 2007 to WWE 2K17 (including WWE 2K16's and 2K17's), with the lists inside entries; preview textures and models, export, replace, add, remove and rename, and save in the game's own layout. It says plainly what a format can't take (WWE 2K17 entries can't be added).
- **The mod doctor in plain words, with Fix buttons** that do the work (port a superstar's missing entrance, use a lighter copy of a model that's too big ...); Simple modes' "Fix it" runs the recommended one.
- **Report a problem...** (title bar): describe it and the Mod Maker gathers its session logs, the open project and the tools check into one zip for a bug report. Every session is logged.
- **Stage lights in the 3D views**: the arena editor and the Full preview light the arena with its own stage lights, beams and glows, as the game does.
- **A simpler sidebar** (22 entries down to 12): Superstar, Arena, Moves & entrances, Media and Match types, with tabs; every port starts from the thing you make (its "From another game" tab), and My game discs is the one place your discs are set.
- **Save as a mod file (.svrmod)** at the end of every porting menu, beside Add to my game; a ported entrance installed from it still shows as "MOD: <name>" in CREATE AN ENTRANCE.
- **No disc needed**: every porting menu starts with "A folder of game files" and "One file" cards above the game discs (one entrance file, files copied off a disc, a move pack folder).
- **Simple superstar takes every part from other games**: entrance, moves, taunts, attires, music, pictures and extras each have "From another game", with that game's superstar picked for you when the look came from it.
- A new project opens clean (no "Save *" or errors before you've done anything); superstar pictures are found across games' spellings (Chavo Gerrero, Vince McMahon ...).
- Faster ports (SvR 2007 - 2009 arenas in seconds), "move i of n" progress, and first-run fixes for new players.

### WWE Universe
- **Superstar mods are part of WWE Universe**: Universe now holds up to 137 mod superstars beside its own 150, so mods are booked in matches, get rivalries and allies, and can hold titles. Their Universe data is kept in a file of its own beside the save (Saves\.universe), so the save stays readable by older versions.

### Online
- **Lobby chat up to 300 characters** a message (the keyboard's field scrolls).
- **Other players' Created Superstar pictures** show in the online lobby.

## New in 2.1.1

### Fixes
- **"The application was unable to start correctly (0xc0000142)"**: 2.1.0 put an old copy of Microsoft's Visual C++ runtime (14.29) beside the game, launcher and Mod Maker, and the programs (built with 14.51) - and overlays like Discord, Steam or RTSS - failed to start with it. The release no longer carries those files, and the launcher removes 2.1.0's copies from the game folder by itself. The launcher now starts without the runtime and, when it's missing or too old, offers Microsoft's installer (Setup tab, and before Play).
- **Mod Maker: porting from WWE '13 and later** works again: the 2.1.0 zip was missing `svrmod.exe` and vgmstream in Mod Maker Tools ("ToolMissing: svrmod.exe"), and PS2 ports were missing `ps2_media.py`. The release now refuses to build without every tool the converters use.
- **Mod Maker tools check**: the Mod Maker shows what it needs (Python, numpy, Pillow, svrmod, vgmstream, ffmpeg) and installs what's missing with one button; converters only run with a Python that has numpy and Pillow (no more "No module named 'numpy'").
- **Launcher Setup: the ffmpeg download** shows its progress (the bar sat empty for the whole 115 MB) and says so when a download stalls.

## New in 2.1.0

### Matches
- **Three Stages of Hell sets**: THREE STAGES OF HELL opens a list of sets - NORMAL / FALLS COUNT ANYWHERE / LAST MAN STANDING, NORMAL / FIRST BLOOD / FINISHERS (a fall counts only within 10 s of a finisher or signature), NORMAL / LAST MAN STANDING / SUBMISSION, HELL IN A CELL: FIRST BLOOD / LAST MAN STANDING / SUBMISSION, and in a TLC ring TABLE / LADDER / TABLE and TABLE / TLC / LADDER - the prize hangs again after it's pulled down (1v1, 2v2, triple threat, fatal-4-way; switch mod `three_stages_tables_ladders`). Count-outs no longer end the whole match.
- **Hell in a Cell: Tables & Ladders**: each cell match (1v1, 2v2, triple threat, fatal-4-way) has a version with tables, ladders and chairs inside the cell (switch mod `hiac_tables_ladders`).
- **Hell in a Cell: Start on the Roof** (each cell submenu, and PORT RULES online): everyone starts on top of the cell; the game's own ways down end the roof fight (thrown off, through the roof, climbing down), then pins count below (switch mod `hiac_roof_start`).
- **Steel Cage / Inferno: Weapons Inside**: chairs and hand weapons in the ring, no DQ (switch mods `cage_weapons`, `inferno_weapons`).
- **Gauntlet Eliminator** (HANDICAP): six superstars, two start, one more each minute (sooner if only one is left), a pin or submission eliminates, the last one standing wins; plus an EXTREME RULES version with weapons and no DQ (switch mod `gauntlet_eliminator`).
- **6-Man Weapons Everywhere** is every man for himself (it played as a tag match), DQ is really off (the pause menu showed "Press Start Button"), no count-outs, and the floor weapons no longer lie against the barrier.
- **CPU opponents run again at 30 fps** - at 30 they could only walk (their run presses were lost between the game's two updates per frame).
- **Practice Arena mod**: its crowd and floor show during the match (everything beyond the ring was black).
- **Hell in a Cell roof**: CPUs left alone on the roof climb down (the game's own climb-down) instead of staying up there.

### Online
- **Smoother online matches**: each packet repeats the last game inputs, so a lost packet no longer freezes both games (300 ms + 2% loss: from up to 40% of frames waiting to 0-1%); players stay on a path that works both ways instead of flipping between direct and relay.
- **Less input delay online**: inputs go out every frame and the game's input delay is set from the measured ping (press to action on LAN 87 -> 37 ms; a 180 ms link 253 -> 204 ms); the lobby lists every player's ping; each player uses the faster of the direct and relay paths.
- **Royal Rumble and 3+ player sessions**: players the game introduces can reach each other at once (joins above two players failed).
- **Player and Ranked kept apart**: a Ranked search no longer lands in a Player Match, or the other way round.
- **Latest version only**: an old version can't go online; the game's own message says to update (the launcher's Check for updates, or GitHub).
- **Mods must match**: a session with different gameplay mods is hidden, and the game's own message names the mods that differ.
- **Custom arenas online**: CREATE SESSION has the custom arena pages too; everyone needs the session's arena (same version) - otherwise the match waits and says who lacks which arena.
- **Superstar mods online**: a superstar mod can be picked online when everyone in the lobby has it (same version), in Player and Ranked matches; each PC's own mod numbers are translated, so everyone sees the same superstar. Picking one someone lacks shows "The user/s in the lobby do not have the mods installed you do." with who lacks what; a late joiner without it can join, but START waits until the pick changes. Superstar mods no longer hide sessions.
- **FIRST BLOOD** in Player Match (one on one and 3-man EXTREME RULES MATCHES; switch mod `online_first_blood`).
- **Divas online**: the host chooses them when creating the session, under MATCH RULES -> GENDER: SUPERSTARS or DIVAS. It starts at SUPERSTARS, so without it the lobby's list shows men only. There is no choice for both in one match; the mixed-gender option for PLAY has no effect on the online list.
- **PORT RULES** on CREATE SESSION (Player Match): the port's own match types online - Weapons Everywhere, the Three Stages sets, Hell in a Cell Tables & Ladders, Weapons Inside - chosen with LB / RB, shown in both lobbies.
- **Mystery Opponent online** (PORT RULES on a triple threat Player Match): the two players face a hidden CPU picked by the host, shown as "?" in the lobby and revealed at his entrance (he enters last).
- **Gauntlet Eliminator online** (PORT RULES on a 6-man Player Match): the players start, and the host's random CPU entrants come in at 1, 2, 3 and 4 minutes; eliminations play the same on every machine.
- **Slobber Knocker online, co-op** (PORT RULES on a 6-man Player Match): the two players as a team against the host's four CPU opponents in turn.
- **Ping indicator** (GRAPHICS → DISPLAY → ONLINE PING): bars and milliseconds while online.
- **Invites**: a pop-up when a friend invites you (with an on/off switch in the overlay), and X INVITE FRIENDS in the lobby opens an invite panel. **Accepting an invite from anywhere** takes the game into the inviter's lobby by itself (during a match or an editor it waits until you're back at a menu).
- **Online overlay**: BACK + RB opens it once per press (it could open and close at once); BACK + RB no longer reaches the game's menus; Add friend takes typing (and a letter grid on a controller); PLAYER REVIEW no longer locks the game.
- **Other players' Created Superstars' pictures** show in the online lobby, and your own no longer falls back to the silhouette when someone else picks one (each picture is sent once and kept; you need a Created Superstar of your own for others' to show).
- **Your own Created Superstar's picture** shows in the online lobby (it was the CREATE A SUPERSTAR outline); lobby chat messages can be up to 300 characters (the box scrolls as you type; long messages wrap), with a light spam limit.
- **CPU players in Player Matches**: the host presses Y on an empty slot (Y ADD CPU / REMOVE CPU) and picks the CPU's superstar with A; the match plays in sync on every machine (needs at least two human players).
- **Router port opening (UPnP / NAT-PMP)**: online, the game asks the player's router to open its own port for an hour (renewed, removed when the game closes) so more players connect directly; GRAPHICS → DISPLAY → ROUTER PORT (UPNP) turns it off.
- **UDP match relay** (live on the server): players who can't connect directly go through the server over UDP instead of https (no stall on a lost packet). The relay runs on the VPS itself (the relay edge, live 13 Oct), so relayed packets no longer make a round trip to the home server: about 30 ms less per packet.

### Menus and graphics
- **900P and 1080P** render resolutions (GRAPHICS → RENDER RESOLUTION).
- **Custom main-menu backgrounds**: add your own pictures on the launcher's Mods tab (or the Android Mods page); they join the game's 12, with on/off and the game logo on/off in OPTIONS → BACKGROUNDS. The Mod Maker's Menu backgrounds page makes shareable background packs.
- **Button pictures fixed**: PlayStation / keyboard button pictures could show other pictures (the WWE Universe logo, a font sheet, the WWEHD logo).

### Options
- **VIBRATION ON / OFF** (OPTIONS → CONTROLS).
- **Mystery Opponent**: once you pick your superstar the CPU's pick locks by itself and shows only a "?" on its panel; the opponent stays hidden on the VS screen until the entrance.

### Mod Maker
- **Simple mode** ("Make my first superstar"): ten plain steps - name and style, look (a superstar in the game, one from an older game's disc, or a 3D model), attires, music, entrance (watch the walk to the ring), moves and taunts (watch them on your model), pose and pictures (taken from the 3D view), extras, finish with "Fix it" for every problem. It's a view of the same project: switch to the full editor at any time.
- **Port from a disc**: superstars, entrances, arenas, moves, belts and weapons from your own discs, read straight from the ISO - Xbox 360 SvR 2007-2010, Legends of WrestleMania, WWE '12, '13 and 2K14-2K17, and all nine PS2 SmackDowns (Just Bring It, Shut Your Mouth, Here Comes the Pain, SmackDown! vs. Raw, SvR 2006 and the PS2 SvR 2007-2010); each item shows whether 2011 already has it.
- **Ported superstars come complete**: their own moveset (the same 2011 move where 2011 has it, the rest ported into a move pack inside the mod; PS2 games use a similar 2011 move, marked "similar" to swap, or tick "Same moves only"), taunts, ratings and abilities fitted onto 2011's, theme and titantron, and a model fitted to the game's memory budget with its bone rests set the way 2011's motions expect. WWE 2K17's unnamed renders are picked from a picture grid.
- **Full preview**: a whole entrance - all five parts - played in the practice arena with its own camera, fingers, theme and titantron, from the Superstar page or right after porting an entrance.
- **Entrance gear**: the coat / hat / shirt a superstar wears only for the entrance (one per attire) - shown in the 3D views, taken from another superstar or built from an FBX of the gear, or left out.
- **Mod doctor**: every installed mod (and any .svrmod before installing) checked the way the game and the launcher read it, in plain words with a fix each; plus the limits mods only hit together.
- **Arenas that can't be ported** are greyed on the Port page with the reason (they crash 2011 at load, or WWE '12+ backstage / studio stages that aren't arenas).
- **Moving hair**: the Mod Maker's 3D views run the game's own hair physics and body jiggle (a Physics switch); superstars ported from WWE '12-2K17 and imported 3D models keep moving hair in the game.
- **Materials panel** for every part of a model, in the full editor and Simple mode: shine, colour tint, normal map, see-through and both sides, with the texture sheet shown - each checked against the game.
- **Basic ring** switch under every 3D view; **pick a theme from the game's own songs** as well as an .mp3 (`music=`); the move / taunt picker's search and closing fixed; hair no longer stretches in the 3D views.
- **Overall rating** worked out from the seven attributes exactly as the game does.
- **FBX**: export any superstar (skeleton, weights, textures) and import a 3D model as a superstar - Unity / VRChat, Mixamo, Rigify, 3ds Max Biped, UE Mannequin and WWE 2K skeletons are mapped automatically (an editable table for the rest), big models are reduced to fit the game, and a model check lists what's wrong (polycount, weights, missing bones, pictures, size).
- **Installed mods**: every installed mod by type, with superstars playing their moveset, taunts and pose, move packs played on any superstar, and arenas in a read-only 3D view.
- **Animations** match the game (the game's own arm and leg solving, finger poses, real blood with a Blood / Damage switch, hit spheres), and match moves play by name.
- **Pac editor** for any game file archive (export / replace / add / remove, saved as a copy), **attires inside a model** (add / replace / remove), **all four superstar pictures** set separately, theme volume, hometown and announcer pickers, a select-screen pose picker, belt and weapon reskins, and warnings before a mod can crash the game.
- **Optional tools**: Bink 2 videos (WWE '13+ titantrons) convert when you install RAD Video Tools yourself; vgmstream ships for WWE '12+ themes.

### Fixes
- **Road to WrestleMania VS. UNDERTAKER** accepts downloaded Created Superstars (the game only allowed ones made on that profile).
- **First start on a hard drive**: no more "Not Responding" (and Windows closing the game) while mods are prepared - unchanged mods aren't re-read at every start (that part only worked from 06646a9: every start merged the move packs again, up to ~30 s on a hard drive).
- **Highlight reel clip save**: saving a video clip mid-match with a full memory pool is cancelled with a message instead of crashing.
- **Sabu**: his top-rope corner moves no longer lift the opponent a body-height above the turnbuckle (2011's own seated moves); the SvR 2010 converter keeps corner slots for seated moves.
- **Black screen at start in game folders with non-English letters** (e.g. `oyun yüklü`, Cyrillic): the settings file never loaded; the programs now use UTF-8 paths throughout (Windows 10 1903 and later).
- **Create-a-Superstar Help** stays open while BACK is held (it closed after a second with online on).
- **Android: the game no longer plays by itself** on phones that list fingerprint readers, power keys or touch panels as controllers; the touch controls let go when the game loses focus (folding, the notification shade, a call).
- **Report a problem** (PC and Android) keeps the useful log parts: a freeze's repeated errors no longer push out what came before.
- **Direct3D 11: ringside floor mat and barricade tops** no longer white (a shader limit the DX11 compiler dropped).
- **Custom arenas on page 2 of SELECT ARENA** stay chosen (going back into the arena select reset to page 1 and the stock arena played); LT / RT turn the pages too.
- **Universe: superstar mods can't hold a title** (a mod has no Universe place, so the title got stuck with a holder nobody could book); saves where one does get the previous holder back.
- **Superstar mod slots**: removing a mod in the launcher / Android frees its slot; the game reuses the slots of mods whose folder is gone.
- **137 superstar mods** (was 72): 65 more of the game's empty superstar ids take mods; old saves load as before, and mods already installed keep their ids. **More than 137 installed**: the launcher's Mods tab and the Android Mods page say how many fit and mark the ones left out (NOT IN GAME), instead of dropping them silently. Mods already in the game keep their place (so their saves stay right); switching one off gives its place to the next waiting mod at the next start. The game lists the left-out ones in `Mods\Superstars\left_out.txt`.
- **Mod entrances in CREATE AN ENTRANCE**: every installed mod entrance is listed as "MOD: <name>" at the end of the MOTION lists (normal mode, champion and multi-title too) and as parts in each scene's MOTION list (advanced), for any superstar or CAW. A saved entrance whose mod is removed shows "MISSING MOD" and plays the superstar's own parts instead of silently turning into Alicia Fox's entrance (which also happened to DLC entrances the lists left out).
- **Attire mods** (Mods\Attires): a new or replacement attire for any roster superstar (model, name, entrance), made on the Mod Maker's Attires page; superstar mods can carry attires 1-4 inside their own model file. Superstar mods can also have a separate full-body render (`render_full.dds`).
- **Attire mod clashes**: when two attire mods want the same attire of a superstar, the launcher (and the Android app) keeps the first installed and moves the newer to the next free attire, telling you; the game resolves it the same way if the launcher wasn't used. Superstars with entrance gear (Undertaker, CM Punk, John Cena, Shawn Michaels, John Morrison) take replaced attires only - a new attire hangs their match load.
- **Oversized mod models no longer crash the match**: a wrestler's model has a 768 KB budget in a match; a mod over it loses its blood overlays, or is left out with a log line, instead of crashing at load (converted models are fitted to it; the Mod Maker warns).
- **Ported arenas**: SvR 2007-2009 arenas no longer have a black floor and missing barricades, and WWE '12 / '13 / 2K14 arenas' floors are lit; the bundled RAW IS WAR arena is updated (1.7: its own lighting, mats and barricade drawn solid).
- **Superstar mods' select-screen pose**: a mod now strikes its base superstar's pose on the character select / VS panels (it got a random default pose), or the one set with `pose=` (a pose motion or another superstar's).
- **An entrance per attire** for superstar mods (`attire<N>_entrance=<number>` in the manifest), like Rey Mysterio's "Evil" attire in the stock game.
- **Superstar mods with moves the game can't play** keep their base superstar's moves for those (logged), instead of freezing.
- **Ground head submissions with Sabu / The Sandman installed** no longer freeze (the game's motion search missed stock moves after a mod's added motions).
- **A match with a keyboard or PlayStation player crashed at load** (from the button-picture change); fixed.
- **Pause menu button bar** (SELECT / CANCEL) shows the buttons of the player who paused - keyboard keys or PlayStation buttons, not always Xbox.
- **Superstar mods in Create an Entrance** open on the mod's own entrance (a mod in a slot that was empty in the save opened on entrance 0); a player's own pick is kept, and a changed entrance= in the mod wins over the old saved copy.
- **Practice ring tips** (GAMEPLAY TIPS, the Load Successful box) show player 1's own button pictures - keyboard, PlayStation or Xbox.
- **Keyboard and mouse button pictures** from WWE 2K15 PC (every key, plus mouse buttons), and the keyboard / PlayStation pictures on character select drawn right.
- **Texture packs**: textures loaded into reused memory (Created Superstars, the select screen's superstars) can now be dumped and replaced.
- **The mouse is only captured when the game window really has focus** (a game in the background could grab the cursor in keyboard-and-mouse mode).
- **Less CPU on weak PCs**: the GPU VSync thread sleeps until the vblank instead of spinning through it, and the timer thread waits for its next timer instead of yielding in a loop (together about 15-18% of a core freed); the log shows each thread group's CPU every 5 s (for slow-PC reports).
- **Windows N editions**: the game, launcher and Mod Maker start without Microsoft's Media Feature Pack (before, they likely didn't start at all); only .mp4 movies and your own music need it.
- **First time setup** (launcher, new Setup tab, shown once): what the game and the Mod Maker need, found / missing / optional, and one-click installs of the Mod Maker's tools (Python + numpy + Pillow, ffmpeg) into the game folder from the official sites - no admin rights. The release now carries the Visual C++ runtime files.
- **Less CPU on high-refresh screens (Direct3D 12 / 11)**: the window is only redrawn when the game has a new frame (Vulkan already did this); before, it redrew at the monitor's rate - 144 times a second on a 144 Hz screen for 60 game frames. Measured: the UI thread 43% -> 3% of a core (D3D12), frame rate unchanged. `d3d_throttle_ui_paints = false` turns it off.
- **VSync really syncs**: with VSync on, frames no longer tear on Direct3D 12, Direct3D 11 or Vulkan (it only paced the game before); the log names the present mode.
- **G-Sync / FreeSync (variable refresh)**: the screen gets exactly one frame per game frame on Direct3D 12, Direct3D 11 and Vulkan, also below 60 fps, so a VRR monitor follows the game instead of running at its maximum (RTSS showed the desktop's refresh rate); with VSync on, Direct3D 12 and Vulkan now use the VRR-friendly present modes (`vsync_vrr = false` restores the old ones).
- **Cutscene movies keep up with their sound** on slow PCs (the video fell 4-6 s behind in Road to WrestleMania); full-speed PCs are unchanged.
- **Sabu 1.5 and The Sandman 1.1**: their models no longer show red specks at a distance or a stray texture on some parts (converter bugs, now fixed for all new ports too).
- **Sabu 1.4**: his d-pad-left taunt ("Sit Down", a move 2011 cut) no longer freezes him and the match end.
- **HD entrance movies**: a superstar or media mod's movie can be an .mp4 up to 1080p, shown on the arena screens at up to 1024x1024 (the game's largest; 320x320 before), decoded on the graphics card; the launcher makes a .bik copy for PCs that can't play .mp4 (Steam Deck, Windows N).
- **Hometowns and name calls**: superstar mods can have a hometown the announcer says (`hometown=`); Created Superstars can use a stock superstar's name calls (`Mods\caw_announcer.txt`); theme volume per mod (`theme_gain=`).
- **Online CPU picker**: with the host's own slot empty, A picked for the CPU slot instead; invites into a triple threat lobby reported "couldn't join" after joining.
- **Custom titantrons kept**: editing a modded superstar's entrance no longer swaps his user movie for the first one in the list.
- **R-Truth's entrance** plays his theme and his vocal (only the vocal played: a pause the game sends right after his music starts kept the theme stopped).
- **Mod Maker: SvR 2008 backstage and WWE '13 arena conversions** work in the released Mod Maker again (two helper scripts were missing from Mod Maker Tools since 2.0.5).
- **Mod Maker Tools**: `svrmod.exe` ships beside the converters (SvR 2010 move ports failed to find it).
- **Mod moves in CREATE A MOVE-SET**: moves from move packs and superstar mods are at the end of every move list as "MOD: <name>", for any superstar or Created Superstar (in the match the move keeps its own name). A moveset whose pack is later removed plays that slot's ordinary move of its kind in the match until the pack is back, and saving one with such a tag-team finisher no longer crashes.
- **Move packs**: moves whose motions are the game's streamed kind (taunts ported from other games) now play.
- **Arena mods start faster**: the game's loading pictures are only read when a custom arena has one, off the start-up thread (2-3.5 s faster boot), and a custom loading / VS picture is shared (about 300 MB less memory).
- **Android Mali phones with newer drivers** (r30 and later, e.g. Galaxy A51) show matches at about 24 fps instead of about 10 (a wait meant for old Mali drivers only).
- **Converted arena crowds**: a crowd buffer index that could be corrupted while loading is reset instead of crashing (and logged).
- **Arenas from WWE 2K15, 2K16 and 2K17**, and every SvR 2007-2010 and WWE '12 arena played in a full pass; WWE 2K14+ crowds and oversized WWE '13 models no longer crash the load.

## New in 2.0.6

- **Camel clutch crash fixed** (and stray "teleports"): with Sabu, the Sandman or another mod that adds submissions or taunts, any superstar's camel clutch could stretch both wrestlers into spikes and crash the game - the move-pack merge shifted the game's own submission / taunt motions out of place. New motions now go after the game's own (existing merges rebuild once).
- **The Sandman bundled** (from SvR 2008): his model and official renders, theme, titantron, a 69-move set with his two 2008 finishers, and his **crowd entrance** - walking through the crowd with a beer can and the Singapore cane, as in SvR 2008 (mods can now add whole entrances: move-pack `pacentry` lines, built into an overlay copy; the game's files are never changed).
- **Direct3D 11** for PCs whose graphics card or driver can't run Direct3D 12 or Vulkan: DX11 cards (feature level 11) and older DX10 cards (feature level 10, e.g. GeForce 8-300 / Radeon HD 2000-4000 era, untested on real hardware), and Windows 8.1. The graphics API AUTO tries Direct3D 12, then Vulkan, then Direct3D 11; or pick DIRECT3D 11 in GRAPHICS → DISPLAY → GRAPHICS API or the launcher's Settings. It renders at 1x by default there (2x-4x can still be chosen). Windows 7 isn't supported.
- **72 superstar mod slots** (was 50), using more of the game's blank superstar records.
- **Superstar height** (`height=` in a mod, 0.80-1.25; the Mod Maker's Superstar page has a slider with a live preview) - for converted superstars that came out the wrong size.
- **SvR 2010 superstars' moves that leave the opponent on the mat** (e.g. Jeff Hardy's Hurricanrana 8) keep them down like the game's own moves - they got straight back up; 15 bundled superstars updated. When two packs carry the same move, the first one read now always wins, and the log names which.
- **SvR 2010 superstars' corner moves**: moves on an opponent sitting in the corner (e.g. Umaga's Running Knee) no longer lift them above the turnbuckle; 17 bundled superstars updated.
- **Three Stages of Hell after REMATCH** starts again at fall 1 (a rematch kept the last match's score and ended after one fall), and each new stage is announced in the middle of the screen ("FALL 2 - FALLS COUNT ANYWHERE").
- **The port's match HUD looks like the game's own** (a slanted black panel with a white rim and a red edge, bold italic text) and only shows while the match is running - not on the select or versus screens, in entrances, replays, pauses or end screens. A Universe run-in waiting outside no longer counts as a side in the score.
- **Mystery Opponent**: the "?" picture can't stay on screen into the match (it waited for an entrance sound that doesn't always play).
- **The M tile on the character select reads MODS** (was EXTRA).
- **SmackDown 1999 arena 1.1**: the barricade's four corners are joined again (they were squashed, leaving gaps where the stands showed through); the WWE '13 arena converter fixed.
- **Weapons Everywhere: CPUs wrestle too** - after using a weapon a CPU waits 25 s before going for another (they had kept re-arming all match).
- **Lumberjacks keep attacking** a wrestler who stays on the floor (at most one attack every 3 s; each lumberjack rests 6 s) - they stopped after two before.

## New in 2.0.5

### Matches
- **Three Stages of Hell** in every mode (ONE ON ONE, TWO ON TWO, TRIPLE THREAT, FATAL-4-WAY → EXTREME RULES; 6-MAN and HANDICAP rows): best of three falls in one match - a normal fall, then Falls Count Anywhere, then Last Man Standing (in 6-man: No Disqualification) - with the damage carried through and every side's score at the top of the screen. In team matches a fall counts for the team that scored it.
- **Championship Scramble** (FATAL-4-WAY): the game's own cut match, restored. Pick the title, five superstars take part, a new one enters every minute, whoever scores a fall becomes the interim champion, and whoever holds the title at the 5:00 bell after the last entry wins.
- **Mystery Opponent** (ONE ON ONE → NORMAL MATCH → MYSTERY OPPONENT): the CPU picks your opponent in secret. It shows as "?" on the select, VS and loading screens and is revealed when it comes out last in the entrances, which can't be skipped.
- **Elimination** in TRIPLE THREAT and FATAL-4-WAY (normal, Falls Count Anywhere, Extreme Rules): a pin or give up eliminates that wrestler, who leaves, and the match goes on until one is left.
- **Match Creator: everything allowed**: every greyed-out option is free in every match type, as far as the game engine can play it. Combinations that crashed or froze in a 240-match test stay locked: over the top rope in tag / 6-man, the inferno ring outside normal 1v1 / Triple Threat / Fatal 4-Way, cage / cell / inferno rings and new win conditions in ladder / TLC, the chamber ring, Royal Rumble, Elimination Chamber and backstage.
- **Lumberjacks attack**: a wrestler who lands on the floor is grabbed by the nearest lumberjacks (two at most) and slammed or thrown down; their interference no longer ends the match by DQ.
- **Weapons Everywhere in every mode** (also TWO ON TWO, TRIPLE THREAT, FATAL-4-WAY, 6-MAN and HANDICAP): weapons lying in and around the ring at the bell, no disqualification (6-man: chairs and hand weapons only).
- **Weapons Everywhere: the CPU uses the weapons lying around** (chairs, trash cans, guitars, ladders, tables) instead of walking past them to search under the ring; it searches under the ring only when nothing is near.
- **Match types as mods**: each match type the port adds (Falls Count Anywhere, Championship Scramble, 15 / 25-man Royal Rumble, Lumberjack, Free-Roaming Backstage, Backstage for 3 / 4 / 6, Weapons Everywhere, Slobber Knocker, Three Stages of Hell, Elimination, Mystery Opponent) is a bundled mod on the Mods tab, switched on. Untick one and its rows leave the menus at the next start, with no gaps.

### Arenas and mods
- **The Mod Maker** (launcher → Mods → Open Mod Maker): make your own **arenas** (a 3D arena editor), **backstage rooms**, **superstars**, **move packs**, **crowd signs**, **media packs** and **match type** switches as `.svrmod` files, saved as projects you can reopen. It also browses the game's files (textures, models, motions, text), plays the game's animations, exports renders and icons, swaps your Created Superstars' pictures, and converts WWE '13 arenas / superstars, SvR 2010 superstars and moves and SvR 2008 backstage areas. A manual is built in.
- **Made with** column on the Mods tab: each mod says what made it (Mod Maker, the port's tools) - or **non-Mod Maker** for mods made some other way.
- **Bigger title belts**: championship belts are 1.2x their old size (they looked small on this game's superstars), in entrances, on the shoulder or waist and in hand; `title_belt_scale` (1.0 = the original size).
- **Sabu bundled** (from SvR 2008): his model with two attires (including the turban), renders, theme, titantron and his SvR 2008 moves as a move pack, with 2011's own Sabu entrance; installed switched off like the other bundled superstars.
- **Practice Arena**: the training ring from the start of the game, as a real arena on the DOWNLOADED ARENAS page (empty seats; installed switched off like the other bundled mods).
- **Three more WWE '13 arenas bundled**: SmackDown 1999, Royal Rumble 1998 and King of the Ring 1998 (installed switched off).
- **Arena mods**: VS-screen theme pictures of any size can be swapped.
- **Texture packs and dumps** (like Dolphin's; the launcher's Texture packs tab, Android's Settings): dump the game's textures as PNGs named after the game's own texture names, and load packs of replacements (PNG or DDS, any resolution); you choose which pack wins.

### Menus and graphics
- **Graphics menus reorganised** (MY WWE → OPTIONS): **CONTROLS** has its own row above GRAPHICS, and the GRAPHICS page has three tabs - DISPLAY, GRAPHICS and **ADV. GRAPHICS**:
  - **Crowd on / off** for every device (it was Mali-only): OFF plays arenas with empty seats - faster on weak PCs and phones (from the next start; the crowd-less copies are made once in the background).
  - **Shadows on / off** for every device: OFF skips the real-time shadows (about 70 fewer draws a frame); Mali mode turns them off by itself.
  - Effect detail, depth of field, motion blur, soft filter and prepare graphics moved there.
  - **480p**: an 854 x 480 window, and 360P / 480P render resolutions (the scene drawn smaller and scaled up, for weak devices).
- **Texture quality** (GRAPHICS → GRAPHICS → TEXTURES, and both launchers' Settings): MEDIUM / LOW use the game's own half / quarter-size copies of big textures - less memory and faster loading; menus and text stay sharp. Changes apply at once.
- **BACKGROUNDS** (MY WWE → OPTIONS → BACKGROUNDS): switch each of the main menu's 12 background pictures on or off; the menu moves on to the next one that's on after every match or mode (all off: all play).
- **Your own main menu backgrounds**: add any picture (PNG, JPG, BMP, WebP) on the launcher's Mods tab (Add background picture…) or in the Android app's Mods page. It is fitted to the screen without squashing and joins the main menu's pictures after the game's 12; BACKGROUNDS turns each on or off, and X there shows or hides the game's logo on it (hidden by default: fan art has its own).
- **Fast start**: skip the logo movies at launch (straight to the Start Screen) and / or the practice ring after it (straight to the main menu). Both off by default; on the launcher's Play tab, in the Android app's settings (Game) and in GRAPHICS → DISPLAY → FAST START.
- **MY MUSIC** (MY WWE → JUKEBOX): the songs in your Music folder play in the menu shuffle with the game's own songs, or instead of them (switch songs on / off as usual). On PC and Android.
- **Shift, Ctrl or Alt alone as a control** (MY WWE → OPTIONS → CONTROLS: tap it while the page waits for a key), e.g. Shift to run; holding it doesn't block the other keys.
- **Copy and paste with the keyboard**: Ctrl+V pastes the clipboard into the game's text fields and Ctrl+C copies a field's text. In the Story Designer, Ctrl+C / Ctrl+V also copy and paste moments, shows and moment groups.
- **Story Designer: Divas and male superstars together** (with mixed-gender matches on, the default): mixed matches and scenes are allowed, and both are offered in the superstar lists.
- **Community Creations: your own stories upload** (they were refused as "created by a different player"; only downloaded stories are now).

### Launcher and Android
- **The launcher shows who made it and where it's free** (PC and Android): "Launcher - Version … - By KaikoClanworth - Download free at github.com/KaikoClanworth1/wwe-svr2011-pc", with the link one click / tap away.
- **Report a problem asks what happened** (PC and Android): what kind of problem, how often, what happened and what you were doing just before; the report carries that description and tells you to post it as a new thread in the Discord's **bug-svr11** forum.
- **Android installs the bundled mods itself**: after the disc install, after an update, or from the Mods tab's Get bundled mods (the release's SvR2011-Mods zip); new bundles come switched off except the match types, and your choices are kept. The Mods tab's switches are red when on.
- **Android 10 and 11** phones and tablets are supported (Android 12 was needed before), as are tablets on older Linux kernels, and the game folder can be in the app's own storage (an SD card used as internal storage).
- 🧪 **Mali GPUs** (older drivers): the Native renderer runs there; Mali mode plays arenas without the crowd and shadows, at half resolution with low textures, so a Mali-G52 tablet plays matches at about 23 fps (it couldn't before; the first start makes the crowd-less arena copies once, about a minute). Android builds are tuned for Cortex-A53 CPUs.
- **Touch controls** draw on top of the port's own pages (GRAPHICS, JUKEBOX, ACHIEVEMENTS...), and quick taps count.

### Fixes
- **Several controllers: whoever presses START plays with the profile** - pressing START on a second pad or the keyboard at the title screen no longer says "You are not currently signed in with a profile"; that controller becomes player 1 (saves and achievements work) and the others stay players 2-4.
- 🧪 **A freeze mid-match** (the match stops moving; seen most at 30 fps, on phones and in big matches such as Royal Rumbles): a timing race in the game's own per-character job system lost a request when the game ran extra updates to catch up. The lost request is now noticed and asked for again.
- **Universe with superstar mods**: Universe no longer books superstar mods (their ids ran past its 150-superstar table into the rivalries and match cards - the likely crash); mods stay playable everywhere else. Resetting Universe clears mod data an older save holds.
- **Fatal 4-Way / Triple Threat Elimination crash**: when a wrestler was eliminated, a CPU still aiming at them could crash the match.
- **Replays and match highlights at 30 fps** no longer freeze the picture (the wrestlers stood still while the sound went on).
- **Pin counts at 30 fps / on slow PCs and phones**: a referee's count no longer stops partway when the game runs two updates a frame.
- **Arena select pages**: all 20 banners show at once after a page turn, and opening the arena select again after a pick starts at page 1 with the right arenas (tiles showed the wrong ones).
- **SvR 2010 superstar mods hit properly**: some strikes made no impact sound or reaction (and many stock moves above them lost their hit data); every bundled SvR 2010 superstar is fixed.
- **SvR 2010 superstars under damage**: their neck, chest and shoulders no longer darken all over as they take damage (a "tank top").
- **Superstars the included mods are built from are selectable again** (Stone Cold, Matt Hardy, Mr. McMahon, William Regal and the others). Saves made by 2.0.3 / 2.0.4 are fixed as they load.
- **Create a Team** lists real superstars again (mods made it show nameless "DEFAULT" generics).
- **One Hurricane**: the bundled Hurricane mod (a second select tile without his video, intro or music) is retired, and copies installed by 2.0.4 are switched off once. The Hurricane under the M tile stays.
- **Backstage mods** no longer crash the match load when a move pack is installed.
- **Arena mods can't damage the game's own arena files any more**: a custom arena on another arena's slot could, in rare cases, write through to that slot's original file in `pacg` (e.g. bg06.pac). If an arena looks wrong, run Verify game files in the launcher to repair it.
- **Superstar Threads**: a painted attire the game builds again after a match is no longer drawn with parts of the earlier build.
- **Everything unlocked again for players who played 2.0.1 / 2.0.2 online**: a leftover Online Axxess package kept the Fan Axxess unlocks from applying; it is removed at start.
- **AMD graphics cards on Vulkan**: the Native renderer uses 32-bit float depth where AMD's driver has no 24-bit depth + stencil buffer (it couldn't start before).
- **Older Windows 10 (1809 / LTSC 2019)** starts on Vulkan when the graphics API is on its default (Direct3D 12 here needs Windows 10 2004 or newer).
- **Android with the graphics API set to anything but Vulkan** (e.g. "any" copied from a PC config) now starts on Vulkan.
- **USER MOVIES with accents in the name** (e.g. "Peña") now show in Create An Entrance; the titantron makers give a clear message when something fails.
- **No internet addresses in logs or report zips**: IP addresses are masked in the game's logs and blanked in Report a problem zips.

## New in 2.0.4

- **Bundled mods come switched off**: a fresh install (or a bundle new to this game folder) installs them unticked on the Mods tab; tick the ones you want. An update of a bundled mod keeps its on / off.
- **Your installed copies of the port's mods are kept up to date**: when an update brings a newer version of a bundled mod you already have (even one you installed by hand), it's installed over yours and stays on or off as you had it. A copy newer than the port's is left alone.
- **Everything unlocked from the start - now your choice** (launcher, Settings, Game: *Everything unlocked from the start*; on by default, as before): off, the locked superstars, arenas and items unlock as you play, as on a console without the Fan Axxess bonus. All DLC stays (its superstars, arenas, costumes, Bret Hart). Works with your existing save too; turn it back on any time. `unlock_everything` in the settings file.
- **Create A Moveset no longer crashes on SvR 2010 superstars** (Jeff Hardy and the others): their moves show in the editor's lists, and a move the editor can't find no longer crashes it.

## New in 2.0.3

- **Bring your Xbox 360 save over** (launcher, Saves tab: *Import Xbox 360 save...*): pick the 360 save folder (5451085D, from a USB drive or a save download) and its saves - Created Superstars, Paint Tool logos, replays, created content and the main save - go into a save preset of their own (3a55cc3).
- **Import someone else's Created Superstar** (launcher, Saves tab: *Import Superstar...*): pick their .cas files (from a PC save or an Xbox 360 save, as they are) and each goes into a free slot; its Paint Tool logos are added to free Paint Tool slots (logos you already have are left out). Your saves are backed up first (09f38fe).
- **Save presets** (launcher, Saves tab): whole sets of saves to switch between (a 360 save, a fresh start, ...); *New...* starts one empty or as a copy of the saves in use (3a55cc3).
- **Verify game files** (launcher, Install tab): checks every file the game disc installed against the disc's sizes and checksums, with a green tick when they're all fine. Damaged files (a bad copy or extraction - they can crash the game while it loads) are listed; **Repair** sets them aside so **Install** copies them again (Install skips files that already have the right size). `--verify <game folder>` does the same without a window.
- **Jukebox** (*My WWE → Jukebox*): turn each of the 19 menu songs (10 original entrance themes, 9 menu themes) on or off; the menus then only play songs that are on (a song turned off while it plays stops, and another starts), and with all off they're silent. **Preview** (X) plays the chosen song now. It shows the song playing now. Saved as `jukebox_off` in the settings file. Song names are the soundtrack rips' (the game has none).
- **M tile in Match Creator** opens the managers list too (it gave a random superstar) (e5bd675).
- **Finisher freezes and won matches with no ending fixed** (Android, slower devices; Steel Cage, Match Creator and others): on frames with two world updates the characters' job could start twice; now once a frame, as on the console. Tested at simulated phone speed (2f1233e).
- **Match-end logging**: each step of the ending is logged, and a step waiting over 10 s says what it waits on; the match line has the right names; FULL SPEED is in the settings line (2f1233e).
- **Won matches that never ended, fixed for real** (Steel Cage escape and others, Android): the replay helper ran only one of two jobs sent before it woke, and the ending waited forever on the other; it now runs every queued job. Tested on the Fold (c3fb4da).
- Safety net: if the ending still waits 8 s on the replay helper, it goes on without it (no highlight clips that match) (282aa39).
- A guard for a rare crash at 30 fps on PC (untested against the crash itself) (2f1233e).
- **Built-in graphics drivers for Adreno 710 / 720 / 722** (Android): two Mesa Turnip drivers that players found run the game well (vauzi's v4.1, recommended, and v4.0) come with the app. On those GPUs the launcher offers v4.1 once by itself, and **Settings, Graphics driver** has a button for each. These phones' own drivers are often too old for the Native renderer (a Redmi Pad Pro's Adreno 710 driver: Vulkan 1.1), so they ran the slower Emulated one. The launcher shows the phone's GPU there, and problem reports include it (8d2b399; `port/android/drivers/README.md`).
- 🧪 **Mali GPUs: alpha mode** (Android, untested - no Mali phone yet): a **Mali GPU (alpha)** card in Settings, and Play asks to turn it on first. It turns off the emulator's need for geometry shaders and line drawing, which Mali lacks; without that the game couldn't start at all. The Native renderer decodes DXT textures on the CPU on GPUs that can't read them (Mali). Every log now has a **GPU report** (device, features, formats) that tells what a GPU is missing (ff90d80, 8d2b399).

- **Mods**: a **Mods** tab in the launcher installs mods (.svrmod): custom **arenas** (with their own VS screen, ring and ropes), **superstar mods** (72 slots, theme and movie, shown with a MODDED badge), **crowd sign** packs and **media** packs (themes, videos). Mods live in `Mods\` (Arenas, Superstars, Signs, Media). Bundled: 22 superstars (SvR 2010 ports, Hornswoggle) and the RAW IS WAR arena (WWE '13). The Mod Maker came in 2.0.5; the SvR 2008 backstage areas aren't released yet. Docs: `port/docs/ARENA_MOD_MAKER_PLAN.md`, `SUPERSTAR_MODS.md`, `CROWD_SIGNS.md`, `MEDIA_MODS.md`.
- The M tile's EXTRA list: Stephanie McMahon, Theodore Long, Paul Bearer, Tiffany and The Hurricane (Hornswoggle removed: broken).

## New in 2.0.2

- **FULL SPEED** (GRAPHICS → DISPLAY; on by default, as before): off, the game makes one world update a frame like the Xbox 360, so a device that can't reach 60 slows down instead of catching up (30 FPS then plays at half speed). A workaround to try for the remaining freeze on some phones (31234c4).
- **Freeze reports**: the thread dump a freeze writes no longer faults (it flooded 2.0.1 Android logs), so the next freeze log shows which thread holds it (57975df).

- **ONLINE overlay on Android**: an ONLINE button in the touch MENU layout (beside EDIT) opens it (d592e58; not yet tried on a phone).

## New in 2.0.1

- **Character select texture flashes fixed**: moving the cursor could show the next superstar for a moment with the last one's textures (Jimmy Snuka in John Cena's jeans).

- **ONLINE overlay** (F1, or BACK + RB; or X INVITE FRIENDS in a lobby): friends with who's online, invites to public or private sessions, and accepting them (the session comes first in CUSTOM MATCH search) (7861d84; the live server needs a restart for invites).

- **Freeze fix**: entrances and finishers could freeze for good on slower PCs and phones (a deadlock in 2.0's 60 Hz timing when a frame needed extra world updates); fixed (c181189).
- **Keyboard controls page**: *GRAPHICS → CONTROLS* rebinds every input (add a key, clear, reset to defaults), saved and applied at once; works with a pad too (7feb9b8).
- **Better logs and problem reports**: the log starts with the version, build and settings; crashes are written into the log; Android now has crash reports; menu choices are logged by name; freezes dump every game thread; each match logs its rule, arena and wrestlers; **Report a problem** (launcher Play tab and the Android app) makes one zip of the logs, crash reports and settings, without the online password (a09766e, c181189).

- **Friends list** in the launcher's Online tab (PC and Android): add / remove friends, see who's online, in an online match or offline (195917e; server /api/friends, eb2e1e9).
- **Online logos fixed**: a Created Superstar's extra High Resolution logos now come from its owner when the server supplies the Superstar (6178e5e).
- **Community Creations uploads**: multi-part uploads (2 MB parts) were always refused; fixed. **Server dashboard** (/svr) shows its totals and relay metrics again (eb2e1e9; the live server needs a restart).
- **Lumberjack (partly)**: now 2 wrestlers and 4 lumberjacks, all starting on the floor around the ring; they still walk in and brawl (the game has no lumberjack AI; a custom version is planned in docs/MATCH_TYPES_RESEARCH.md) (8a8298e).
- **Free-roaming backstage**: the CPU now moves and fights (played as the Parking Lot rule over the whole backstage), and the camera is pulled back (70412c3).

- **Anti-aliasing levels**: OFF / 2x / 3x / 4x supersampling (4, 9 or 16 samples a pixel; GRAPHICS → QUALITY and the launcher's Settings), within the 4x render scale cap (4d363c8).
- **Android drivers** (cb15eb3): **driver variables** (e.g. `FD_DEV_FEATURES=enable_tp_ubwc_flag_hint=1`, the fix for HyperOS 3's glitches with Turnip; a one-tap "HyperOS 3 fix" button); any driver zip (with or without `meta.json`) or a bare `.so` can be added, and zips labelled oddly by file managers show up in the picker; a `gpu_driver` set by hand to a file in Download is copied into the app's storage before loading. *Experimental (not yet tried on a phone).*

- **Android black screen on APK-only installs fixed**: the app saved its settings on Play before the game had ever run, so the game's defaults (its GPU plugin among them) were never written and nothing could draw. The game now adds any default a settings file lacks, which also repairs phones that already have the broken file.

- **Saves folder** can be chosen in the launcher's Saves tab (17c9df4).
- **Online without Online Axxess**: players whose DLC lacks THQ's online pass got "Information related to your trial period couldn't be retrieved" on ONLINE; the port now supplies just that pass when online is on and no installed package has it (cdf6346). No paid unlocks are granted.
- **Match-only behaviour no longer switches on in the ONLINE menu** (30 fps, touch MATCH layout, wide view, Discord): it waits until a match is running (60182bb).

## Requests

Requested 1 October 2026:

- [x] Keyboard controls (play with the PC keyboard). *(6f64494)*
- [x] Android: a KEYBOARD button that opens the phone's keyboard for typing. *(c366c12)*
- [x] F11 toggles fullscreen. *(6f64494)*
- [x] Language selector as its own button under *Options*. *(6f64494)*
- [x] Windowed, borderless and fullscreen choices in *Options*. *(6f64494)*
- [ ] Android stuttering: 60 Hz screen and frame-time / thermal / clock logs added (c366c12); about 20-25% of frames still take 20-28 ms on the phone (2% on PC) - still open, waiting for a log from a bad session.
- [x] Android: custom songs from the `Music` folder, as on Windows. *(8d0de6b)*
- [x] Divas against male superstars: remove the restriction, matches play normally. *(7903c71)*
- [x] Managers playable and selectable in the modes: the "?" tile opens them. *(63d9358)*
- [x] Limit Breaking session: research unused match types in the game files (docs/MATCH_TYPES_RESEARCH.md, 247a26e).
- [x] Online session: uploaded superstars carry their custom movies and music (into `Custom Movies` / `Music` on download). *(44c6b30, Android movies 27a1ff7)*

Requested later on 1 October 2026:

- [x] Entrances dropping to single-digit fps since the update. *(2188b98)*
- [ ] Textures turn black at the start of a match with entrances off: not reproduced in three tests; waiting for the reporter's log, version and screenshot.
- [x] Replays can be switched off completely. *(63d9358)*
- [x] Managers: the "?" tile shows an "M" (tile and banner, from the user's art) and reads EXTRA instead of RANDOM.
- [ ] Match types: 50-man Royal Rumble - the engine holds 30 people in a match (not done).
- [x] Match types: Lumberjack, Falls Count Anywhere, Backstage for triple threat / fatal 4-way / 6-man, 15- and 25-man Rumble. *(7b7e952)*
- [x] Road to WrestleMania's whole backstage as a fighting area: FREE-ROAMING BACKSTAGE, all rooms, backstage camera, working AI. *(Limit Breaking, d773d35)*
- [x] Graphics options: depth of field, motion blur. *(c76de77)*
- [x] Blurry image in wide shots above 720p: the game's soft filter, now off by default. *(c76de77)*
- [ ] Test the Android entrance movies (Community Creations) on a phone.

Requested 2 October 2026:

- [x] Frame rate choices (Limit Breaking, 1d0fa31; SDK side f3c397d). The user's play test found 30 fps broke physics and 120+ ran too fast; redone with the game's own 60 Hz timing (9e529d3), now 30 or 60 only (224faa9).
- [ ] Test 30 fps fully. The first version (1d0fa31) passed the automated checks but the user's play test found broken physics. The redone version is in Game Files (224faa9): in the practice ring it shows 30 fps with the game stepping 60 times a second and walking at the same speed as at 60. The user's play test then found an odd running animation and laggy menus at 30: fixed in 0b15618 (characters' animation stepped per tick; menus at 60, 30 only in matches), in Game Files (ff79af7). Found in the check: with entrances off a match stayed at 60 (the "in a match" switch only happened when entrances start); fixed in 322e5fb (a match-load hook switches frame rate, touch layout, wide screen and Discord together, with or without entrances); in Game Files, checked: an entrances-off match draws 30 frames a second while the game steps 60 times. Waiting on the user's play test.
- [x] B did nothing in *My WWE → Options* (out of order menu records since ACHIEVEMENTS).
- [x] The APK released beside the PC game, all an Android player needs: `package.ps1` also writes `SvR2011-Android-v<version>.apk` (the name the app's updater looks for); README updated.
- [x] A connected controller hides the on-screen controller (it only worked when SDL saw the pad, never with the XInput backend). *(b249724)*
- [ ] Online: peer-to-peer matches, leaderboards on the VPS, P2P working even with the VPS down. Lockstep (0a0c585); more fixes in progress (Online session). LAN play works: two games find each other, share a Player Match lobby and play a synced One on One, no server needed *(Online, b93b434; from PR #3's reusable parts)*. Internet matches (61c6f10): direct first (STUN public address, and a **Friends** list of addresses in the launcher's Online tab), else through the server's relay; while relayed the games keep trying to go direct. Tested PC <-> phone through sho-ti.me (a synced match). Game ports moved +20000 for Android (e56a8e7). Still to do: leaderboards on the server; checking internet play with the server down (direct + Friends only).
- [x] Steam Deck: a won match never ended (player's log, v1.0.x). The match-end highlights waited forever for the replay recorder; now they're skipped after 8 s and the match goes on to the celebration and results, with the recorder's state logged. Waiting for a log from the player on the next build to find why the Deck's recorder stalls. *(Limit Breaking, c43d482)*
