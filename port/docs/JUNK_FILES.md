# Remove junk files: the rules

A button in both launchers of this port (PC: Setup -> This PC; Android: its own place). It looks first, shows what it
found in groups with sizes and ticks, and cleans after one question. Nothing goes that wasn't in the list.

PC: `launcher/junk_files.c` (the rules), `launcher/junk_tab.c` (the page). Android follows the same rules in Java;
where a folder is called something else there, this page says so.

The one idea behind every rule: **only what can be named goes.** A file or folder is listed because a rule below
names its exact place and name (and, for shipped files, its bytes). What no rule names is never listed, never
counted and never touched.

## 1. When it doesn't run

It says why and does nothing while one of these is true:

- the game runs (any copy of it), or the Mod Maker runs from one of the two folders;
- a download, an upload, an install, Preinstall, the bundled mods' install, Shrink movies, Level music or an update
  is under way;
- the last update didn't finish (the game's version isn't the launcher's): finish the update first;
- there is no game folder yet.

Looking is refused too, not only cleaning: what an install has half done looks like junk.

## 2. Where it looks

Two roots: the **game folder** and the **launcher's folder** (often the same one). Paths below are under the game
folder; `Tools\.downloads` and the program files are looked at in both.

**Links.** Anything reached through a junction, a symbolic link or another reparse point below a root (OneDrive's
online-only files are such too) is left out. A folder that has one anywhere inside it is left out whole. This is
checked when looking and again right before cleaning.

## 3. Never listed, never touched

- `Saves\` and wherever `saves_folder` points, `SaveBackups\`, `UserData\Saves\`,
  `UserData\0000000000000000\` (DLC, old saves), Created Superstars, Paint Tool pictures;
- the player's own `Music\`, Custom Movies, texture packs, picture dumps, screenshots, `Mods\StockLooks`;
- match recordings (`logs\matches\`);
- settings (`svr2011.toml`, `launcher.ini`), the online account, report and suggestion receipts
  (`UserData\reports.json`, `suggestions.json`, the draft and Discord name files);
- the game's own files (what the disc has), `DLC\`, `Tools\python`, `Tools\ffmpeg`, `recompdata\`;
- the records the game and the launcher keep in `Mods\`: `slots.txt`, `limit.txt`, `order.txt`, `move_ids.txt`,
  `.bundled`, `.bundled_state`, `.install.log`, `.entrance_check`, `.cae\`;
- what the game makes from the mods at its start (`Mods\ArenaOverlay`, `ArenaCrowdless`, `ArenaAccess`, `PacOverlay`,
  `SuperstarOverlay`): only a half-written file in there counts (group 2);
- **match types** (`Mods\MatchTypes`): the game has a match type on unless its folder says `disabled`, so taking a
  switched-off one away would switch it on;
- a mod folder with a file in it that isn't a mod's (section 5): it stays whole, and a line under the list says how
  many folders were left alone for that.

## 4. The groups

Ticked from the start: 1 to 5. Listed, not ticked: 6 to 8.

### 1. Older copies of a mod (ticked)

Mods are the folders in `Mods\<Kind>\` whose name doesn't start with a dot. Two are **the same mod** when

- they are of the same kind, and
- their manifests have the same `id=` (upper and lower case alike), and
- their `author=` is the same - or one of the two has none and their `name=` is the same.

(The rule an install follows when it decides "update" or "keep both": `mods_tab.c same_mod`. The same id from two
authors is two mods. A folder without a `manifest.txt` that can be read is never compared.)

An older copy is listed only when all of this holds:

- a copy of the same mod is there with a **higher** `version=` (`1.10` is above `1.9`; both must have one; the same
  version twice is not listed);
- the newer copy can be used by this version (it isn't one of group 7);
- the older copy is **switched off** (`disabled` in its folder). One that is on is in use and stays, whatever its
  version. So with the older one on and the newer one off, both stay.

The newest copy is never listed here.

**A mod with `.mm_project.txt` in it (made or opened in the Mod Maker) is never ticked by itself, in no group**: it may be
the player's own work. An older copy that has one goes to group 6 with the note "made or opened in the Mod Maker", and a
leftover that has one stays in group 2, not ticked.

### 2. Leftovers of installs and updates (ticked)

| what | when it counts |
|---|---|
| `Mods\.incoming`, `Mods\.compare` | always (an install unpacks there first) |
| `Mods\.old\<Kind>-<id>-<n>` | only when `Mods\<Kind>\<id>` is there with a manifest. If it isn't, this is the only copy: left alone (the launcher's next start puts it back: `mods_tab.c olds_clear`) |
| `Mods\<Kind>\.<id>.new` | always (the Mod Maker's half of a save) |
| `Mods\<Kind>\.<id>.old` | only when `Mods\<Kind>\<id>` is there with a manifest |
| Android: `Mods/.new-<Kind>-<id>` | always |
| Android: `Mods/.old-<Kind>-<id>` | only when `Mods/<Kind>/<id>` is there with a manifest |
| `Mods\<Kind>\<id>\manifest.new`, `Mods\.bundled_state.part` | always |
| a folder in `Mods\<Kind>` with nothing in it, or only `disabled` / `.applied` | always, but not in `MatchTypes` (a marker without a mod) |
| `Tools\.downloads\`: `discovery_<n>.part`, its `.part.tag`, a `.part.tag` alone, `discovery.svrmod` | always |
| `Tools\.downloads\`: `svr2011-setup-<n>.zip`, `svr2011-setup-ffmpeg.zip`, the folder `svr2011-setup-ffmpeg` | always (Python's and ffmpeg's downloads) |
| `Reports\.upload\`: `match.zip`, `<64 hex digits>.zip` | always (a report's parts, sent or given up) |
| `UserData\OnlineMods\<Kind>\<id>@<crc>` | always (mods another player's game sent for one online match; the game clears them at its next start) |
| `*.tmp`, `*.part` in `UserData\cache` and in the folders the game makes from the mods (section 3) | always |

`<Kind>` is one of: Arenas, Superstars, Signs, Media, Backstage, Moves, Backgrounds, Attires, Titles, CawParts,
Staff, Shows, Cutscenes, Weapons.

`.old`, `.new` and OnlineMods folders go through section 5's check too.

A `.part` of a broken Discovery download would let the next try go on from there. It goes all the same: the list says
"half a download".

### 3. Files older versions of the port shipped (ticked)

From `launcher/shipped_files.inc`, made by `tools/junk_list.py` out of our own release zips (its second line names the
releases it has): every path a release had that the newest one doesn't, with each version's size and CRC-32 (the zips' own
index has them for every release; 2.1.3 and before have no list with SHA-256). A file is listed only when

- its path is in that list, and
- the installed `release_files.txt` is this version's and **doesn't** name the path (no such file: the group is empty,
  as it can't be known what this version has), and
- its size **and** CRC-32 are the ones of a release. One the player changed has others, and stays.

Six or more such files of one folder are one row ("native_shaders: 2,424 files"): the first releases shipped that many loose
shaders. A folder that is empty after that goes with them.

### 4. Old updates and program files (ticked)

- `Tools\.downloads\SvR2011-PC-v<version>.zip` with a version **below** this one. This version's own stays: Repair
  takes files out of it. A newer one is an update to come.
- `Tools\.downloads\SvR2011-PC-v*.zip.part`, and the folders `svr2011-update` and `svr2011-update-finish` there.
- `<program file>.old` and `<program file>.new` beside the programs, when `<program file>` is a name at the top of
  `release_files.txt`; not `SvR2011 Updater.exe.new` (it is put in place at the launcher's next start).
- **Shader and pipeline caches: none today.** Everything in `UserData\cache` (`shaders\shareable\*.xsh` and `*.xpso`,
  `native_d3d12_pipelines.bin`, `native_vulkan_pipelines.bin`, `native_pipelines.list`, `graphics_api.txt`,
  `texture_names.txt`) is still opened by this version, so none of it is junk. When a release stops reading one, its
  name comes in here.

Android: the app is one file the system replaces; there it is the downloaded app updates and package files of
versions up to this one.

### 5. Old crash reports and logs (ticked)

Older than **28 days** by their last change:

- `logs\svr2011_<n>.log` with its parts `svr2011_<n>.<k>.log` (one game: they go or stay together, by the newest);
- `logs\matchbox_*.txt`;
- `UserData\crashes\crash_<time>.dmp` and `.txt` (a pair);
- `Reports\SvR2011-report-<date>-<time>.zip`.

These stay whatever their age:

- the newest of each of the four;
- what belongs to a report that is still open. A report counts as open until the server's answer in the Reports page
  (in this run of the launcher) says fixed, done or duplicate; without an answer it is open. The launcher asks
  nobody for this. To a report sent at time T belong, of each of the four, the three newest from before T and the
  first one after it (the game may still have been running when it was sent).

`logs\updater.log` and `logs\matches\` are not in this.

### 6. Mods that are switched off (not ticked)

By name, version, size and kind: every mod with a readable manifest and `disabled` in its folder that isn't in group 1
or 7. The ones that
come with the port say so ("comes with the port"); one taken away isn't installed again by itself.

### 7. Mods this version can't use (not ticked)

By name with the reason, on or off:

- `needs=` is above this version ("needs version ...");
- a backstage mod whose areas this version can't play (`mod_rows.h mod_rows_playing`): made for an older or a newer
  version;
- the kind's main file is missing: `ch.pac` (Superstars), `arena.pac` (Arenas), `attire.pac` (Attires), `weapon.pac`
  (Weapons), `pack.txt` (Moves), `scenes.txt` (Cutscenes).

While backstage mods are off for everybody (`SVR2011_BACKSTAGE_MODS_ON` 0) they are not listed here: they wait for the
switch.

### 8. Kept copies of mods you changed, from an update of the port (not ticked)

`Mods\.backup\<Kind>-<id>-<date>-<time>`. They may hold the player's own changes, and the list says so.

## 5. What counts as a mod's file

Groups 1, 2 (`.old`, `.new`, OnlineMods), 6, 7 and 8 take whole folders, so each file in them must be one a mod has:

- by its ending: `.pac .dds .bin .ymb .ymk .mp3 .mp4 .bik .wma .m4a .aac .wav .flac .off`;
- by its name: `disabled`, `manifest.txt`, `manifest.new`, `info.txt`, `pack.txt`, `moves.txt`, `threads.txt`,
  `hctp.txt`, `scenes.txt`, `readme.txt`, `read me.txt`, `credits.txt`, `license.txt`, `licence.txt`, `.applied`,
  `.mm_project.txt`;
- any file the mod's own `manifest.txt` names as a value (`picture=face.png`);
- the port's own bundled mods: any file in `.bundled_state`'s record for it.

One other file (a photo, a project file, a note) and the folder isn't listed. The launcher's Mods page can still
remove it. `.mm_project.txt` is the Mod Maker's settings for the mod: see group 1's last paragraph.

## 6. Cleaning

1. One question: how many things, how big, and where they go. Cancel is the default.
2. Everything goes to the **Recycle Bin**, and the question says so.
3. **Deleted for good** is said in the question, before, in capitals and with the reason, for a drive where that is
   what would happen:
   - it has no Recycle Bin: a network or removable drive, the bin switched off for it or by a policy, or Wine / Proton;
   - what is ticked on it doesn't fit the bin's size for that drive.
4. Each thing is looked at again right before it goes (still there, no link, the same rule still true, the same bytes
   for group 3). What changed meanwhile stays.
5. One that can't go (in use) stays, the rest goes on, and the end says how many stayed and why.
6. A removed superstar mod gives its number back (`slots.txt`), as the Mods page's remove does.
7. A line per thing in `logs\updater.log`, so a report shows what was cleaned.
8. When a superstar mod went, the end offers the save cleaner (Saves -> Clean save of unused mods). It is a thing of
   its own, with its own backup and question; nothing of the save is touched here.

Android has no Recycle Bin: there it is always "deleted for good", and the question says so.

## 7. For tests

- `"SvR2011 Launcher.exe" --junk <game folder> [<launcher folder>]` lists only: one line a thing (group, ticked or
  not, size, path, the reason), then what was left alone. It never changes anything.
- `--junk-clean <game folder> [<launcher folder>]` cleans what is ticked, for the test only: the game
  folder has a `.svr2011_test` file, and it, the launcher folder and each thing listed lie in the test's work folder
  (`SVR2011_TEST_JUNK_WORK`, with the test's `.junk_test` file in it). Anything else is refused. `SVR2011_TEST_JUNK_BIN=0` acts as on a drive without a Recycle Bin.
- `tools/dev/test_junk_files.py <launcher.exe> <work folder>` builds a small made-up install and checks every rule
  above, both ways.

## 8. Android

`android/.../JunkFiles.java` (the rules, no Android classes: tested on the PC's JVM), `JunkPage.java` (the page: Play ->
Storage -> Remove junk files). The same rules as above, with these differences.

**Where it looks.** The game folder (`games/SvR2011`, or the app's own folder) and the app's cache (`getCacheDir()`).
Links: a symbolic link anywhere below a root is never followed, and a folder with one inside is left out whole.

**When it doesn't run.** The game runs; any job of the launcher runs (`LauncherActivity.background`: downloads, mod
installs, the bundled mods, the GPU drivers, an install of the game, Shrink movies, Level music, the shaders' unpack at
the start); an app update is downloading; there is no game installed yet. Checked again right before cleaning.

**Never touched**, on top of section 3: `drivers/` and `cache/imported_driver/` (the GPU drivers are the player's
choice), the notes in the cache (`gpu_driver_failed.txt`, `native_failed.txt`, `gpu_stuck.txt`), `native_shaders/.apk`,
any file in the cache no rule below names.

**Group 2, Android's own** (ticked):

| what | when it counts |
|---|---|
| `Mods/.new-<Kind>-<id>` | always (an install copies the new mod there first) |
| `Mods/.old-<Kind>-<id>` | only when `Mods/<Kind>/<id>` is there with a manifest. If it isn't, it is the player's only copy: never listed, and put back as `Mods/<Kind>/<id>` at the launcher's next start and before an install of the same id (`JunkFiles.oldsBack`, the PC's `olds_clear`; match types too) |
| `cache/discovery/`: `discovery_<n>.part`, its `.part.tag`, `discovery.svrmod` | always (Discovery's download) |
| `cache/report/`: `report-match.zip`, `<64 hex digits>.zip`, `SvR2011-report-<date>-<time>.zip` | always (a report's parts; the form clears them once it is sent or closed) |
| `cache/mod_stage/` | always (a mod install unpacks there first) |
| `cache/bundled_mods.zip`, `cache/bundle.svrmod`, `cache/driver.zip` | always (downloads of the bundled mods and of a GPU driver package; nothing runs: see above) |
| `native_shaders/<name>.part` for `shaders.spv.pak`, `shaders.spvc.pak`, `pipelines.list` | always (the shaders' unpack writes `.part`, then renames) |
| `pad_icons/<name>.part` | only when this APK has `assets/pad_icons/<name>` (the same unpack); any other `.part` there may be the player's |

**Group 3 on a phone: what older APKs unpacked** (ticked). The app unpacks its own `assets/native_shaders` into the game
folder at each start when `native_shaders/.apk` isn't this APK's stamp (`Shaders.install`, from the APK: no connection
needed), and an asset this APK lacks is skipped, so an older APK's file stays. Listed: `native_shaders/shaders.spv.pak`,
`shaders.spvc.pak` or `pipelines.list` when this APK has no such asset **and** `.apk` already holds this APK's stamp (the
unpack for this APK has run, so everything else there is current). Nothing in `pad_icons/` is listed: the app only adds
names there and the player may put their own pictures in; their bytes aren't compared. The PC's shipped list
(`shipped_files.inc`) isn't in the app: a phone's game folder has no `release_files.txt` of this version, so that part is
empty there (section 4.3).

**Group 4, Android** (ticked):

- `cache/update/SvR2011.apk` (the updater's download), when its version code (read from the file) is **up to** the
  installed app's, and no update is downloading. A higher one is an update to come (or waiting for Android's question)
  and stays; one that can't be read stays.
- `cache/package.zip` (the copy of a game package made for an install from it).

**Group 5.** The same folders in the game folder (`logs`, `UserData/crashes`, `Reports`). Every report sent from this phone
counts as open: the app keeps no answer of the server (My reports asks each time), so for each receipt in
`UserData/reports.json` its three newest files from before it and the first after it stay; a receipt whose time can't be
read keeps them all.

**Cleaning.** Always deleted for good: a phone has no Recycle Bin. The question says so first, in capitals, with the
count and the size ("DELETED FOR GOOD: a phone has no Recycle Bin, ..."); Cancel is the other button. Each thing is
looked at again (still named by the same rule, the same size) and what changed stays. A removed superstar mod gives its
number back (`ModsPage.freeSuperstarSlot`), and the end says Saves -> Clean save of unused mods can take its data out. A
line per thing in `logs/updater.log`.

**Test.** `JunkTest.java` (kept with the test kit, not in the app) builds a made-up game folder and cache and checks
these rules both ways on the PC's JVM; links are checked where the PC lets a test make one.
