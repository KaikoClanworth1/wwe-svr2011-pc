# Guide

How to use the port beyond the [three install steps](../README.md#install-in-3-steps). For making mods, see the [Mod Maker guide](https://kaikoclanworth1.github.io/wwe-svr2011-pc/).

- [Android](#android)
- [Steam Deck and Linux (Proton)](#steam-deck-and-linux-proton)
- [Nintendo Switch](SWITCH_INSTALL.md) (its own page)
- [Settings](#settings)
- [Entrance music from your PC](#entrance-music-from-your-pc)
- [Custom entrance movies](#custom-entrance-movies)
- [Up to 10 HD logos per superstar](#up-to-10-hd-logos-per-superstar)
- [Paint Tool import and export](#paint-tool-import-and-export)
- [Saves](#saves)
- [DLC](#dlc)
- [Texture packs](#texture-packs)
- [Mods and the Mod Maker](#mods-and-the-mod-maker)
- [Achievements](#achievements)
- [Troubleshooting](#troubleshooting)

## Android

The game runs on Android phones and tablets with a 64-bit ARM chip and Vulkan, such as a recent Snapdragon. On a Galaxy Z Fold 7 it holds 60 fps, on both its screens. You need about 7 GB free on the phone. Play with a controller or the on-screen touch controls.

**All you need is the APK.** Download `SvR2011-Android-v<version>.apk` from the [latest release](https://github.com/KaikoClanworth1/wwe-svr2011-pc/releases/latest), open it on the phone to install it (allow installs from your browser or file manager if asked), and start it. Its **Install** page installs the game from your own Xbox 360 disc image (ISO) on the phone. The app updates itself from new releases.

If the game is already installed on your PC, the launcher's **Setup → Android** step can put it on the phone instead:

- **Option 1: install over USB.**
  1. On the phone, open **Settings → About phone** (on Samsung, also **→ Software information**) and tap **Build number** 7 times, until it says developer mode is on.
  2. Open **Settings → Developer options** and turn on **USB debugging**.
  3. Connect the phone with a USB data cable and unlock it. When it asks *Allow USB debugging?*, tick *Always allow from this computer* and tap **Allow**.
  4. Click **Install to phone**. The first time, the launcher downloads adb, Google's Android tool (about 7 MB).

  The game goes into the phone's `games/WWE SmackDown vs. Raw 2011` folder and starts. Run it again after a launcher update: it copies only what changed and keeps the phone's saves.
- **Option 2: a package to copy yourself.** **Create APK Package** makes a folder with `SvR2011.apk`, `SvR2011-Game.zip` and instructions. Copy both files to the phone's **Download** folder and open the APK to install it. On first start the app installs the game from the zip; you can delete the zip afterwards.

**Touch controls:** the menus get a simple pad (D-pad, A/B/X/Y, bumpers, triggers, Start/Back). Matches get a move stick, a grapple stick, the face buttons labelled with what they do (strike, action, whip/pin, finisher), reversal, run, drag, submission and taunts, plus a **?** button with the full match controls. They switch by themselves when a match starts, or with the button at the top left. **EDIT** (top right) lets you drag, resize, hide or remap any control and set their opacity. The controls hide as soon as a controller is connected and come back for a while when you touch the screen. **MY WWE → Options → Graphics → Touch controls** turns them off.

**Graphics drivers (Adreno):** the app's **Settings → Graphics driver** takes driver packages such as Mesa Turnip or Qualcomm's (the zips other emulators use, or a driver's `.so`). **Driver variables** are set before the driver loads; on HyperOS 3 phones with graphical glitches, pick a Turnip driver and tap **Add the HyperOS 3 fix** (`FD_DEV_FEATURES=enable_tp_ubwc_flag_hint=1`). A driver that doesn't start falls back to the phone's own.

**Adreno 710 / 720 / 722** (e.g. Snapdragon 7s Gen 2 / 7 Gen 3 phones and tablets): the app comes with two Mesa Turnip drivers that players found run the game well. The launcher offers the recommended one (v4.1) the first time, or pick it in **Settings → Graphics driver**. These GPUs' own drivers are often too old for the Native renderer.

**Mali phones** start at a steady 30 fps. If yours keeps up, pick 60 in the display settings. **PowerVR phones** may not start yet. Please report how either one runs.

On the phone, the game renders at the Xbox 360's 720p with shadows and effects at their original size. **MY WWE → Options → Graphics → Quality** raises them, and anti-aliasing can be turned on there.

## Steam Deck and Linux (Proton)

The port is a Windows program. On a Steam Deck or a Linux PC it runs through **Proton**, Steam's compatibility layer, with the native renderer at **55–60 fps on a Steam Deck**. If something goes wrong, please report it from the launcher.

**Set up (Desktop Mode):**

1. Download the latest zip from [Releases](https://github.com/KaikoClanworth1/wwe-svr2011-pc/releases/latest) and unzip it, for example into `~/Games/SvR2011-PC`. Copy your `.iso` onto the Deck or its SD card.
2. In Steam: **Games → Add a Non-Steam Game to My Library → Browse**. Set the file type to **All Files** and choose `SvR2011 Launcher.exe`.
3. In that entry's **Properties → Compatibility**, tick **Force the use of a specific Steam Play compatibility tool** and pick **Proton Experimental** (or the newest Proton).
4. Start it from Steam and use **Setup → Game** as on Windows. In the file dialogs your Linux files are on drive **Z:**, for example `Z:\home\deck\Games`.

**Play in Game Mode:** add the game folder's `svr2011.exe` as another non-Steam game and force Proton on it the same way. It starts straight into the game with the Deck's controls, and is fullscreen by default on a Deck. You can also keep using the launcher entry and press **Play** (use the trackpad or touchscreen).

**Tips:**

- **Typing names:** press **Steam + X** for the Deck's keyboard. It types into the game's on-screen keyboard.
- **Entrance music:** MP3 is the safest format under Proton.
- **Custom movies:** the launcher's movie maker may not read every video format under Proton. If a video won't convert, convert it on a Windows PC, or try an H.264 `.mp4`.
- **Something draws wrong:** in the launcher's **Settings**, try another renderer, such as Vulkan.
- **DLC:** under Proton the launcher can unpack `.zip` DLC archives but not `.rar` or `.7z`. Unpack those first, or add the unpacked folder.

## Settings

Change these in the launcher's **Settings**, or in the game under **My WWE → Options → Graphics**. Both use the same file, `svr2011.toml` in the game folder. Each setting has a short explanation beside it.

| Setting | What it does |
|---|---|
| **Preset** | Sets the graphics options together for your kind of PC or phone. Start here if the game runs slowly. |
| **Render resolution** | The size the game is drawn at. **Auto** fills your screen. Lower is faster. |
| **Upscaling** | Draws the game smaller and scales it up sharp (AMD FSR 1). FSR 2 and DLSS are experimental. |
| **Anti-aliasing** | Smoother edges. It costs speed. |
| **Textures**, **Shadow quality**, **Effect detail**, **Crowd density** | Lower settings are faster. A new crowd level applies the next time the game starts. |
| **Frame rate** | 30 or 60 fps in matches. The game always runs at its normal speed. |
| **Entrance frame rate** | 60 fps, or 30 as on the Xbox 360. |
| **Display mode**, **VSync** | Window or full screen (`F11` switches), and no tearing. |
| **Wide screens** | Fill ultrawide and phone screens in matches and entrances, or keep 16:9. |
| **Graphics API** | Automatic picks Direct3D 12, then Vulkan, then Direct3D 11 for older cards. |
| **Language** | English, French, German, Spanish or Italian. The commentary is always English. |

## Entrance music from your PC

On the Xbox 360, *Create An Entrance → Finalize → Music → **USER PLAYLIST*** played songs from the console's hard drive. In the port this row is called **CUSTOM MUSIC**, at the top of the music list. On PC, it plays them from the **`Music`** folder in the game folder. The launcher's **Settings → Open Music folder** button opens it.

```
Music\
  My Theme\
    song.mp3        listed as MY THEME
  The Champ\
    entrance.m4a    listed as THE CHAMP
  Walkout.mp3       a song put straight in Music is listed by its file name
```

- Give each song **its own folder**. The folder's name is what the game lists.
- `.mp3`, `.wma`, `.m4a`, `.aac`, `.wav` and `.flac` all work.
- The entrance remembers the song by name, so **don't rename a folder that an entrance uses**.
- The song plays in the entrance and in the preview (**X**). The game's own music lowers while it plays, as on the console.

<p align="center"><img src="screenshots/user-playlist.jpg" alt="Your songs in Create An Entrance" width="70%"></p>

## Custom entrance movies

The launcher's **Movies** tab turns any video Windows can play (`.mp4`, `.mov`, `.wmv`, …) into an entrance movie for the arena's big screen.

1. Under **Video**, choose your video. A frame from it shows in the preview. You can also choose a movie you made before (a `.bik` in `Custom Movies`) to make it again, for example with **Fill the screen**.
2. Under **Bottom strip**, choose what the stage and ramp screens show: a picture or a video (**Browse…**), **Superstar…** to reuse a superstar's animated strip from the game's own movie (DLC superstars included), or **None (black)**.
3. Choose how the video fits the big screen: **Fill the screen** (the default: the video covers the whole screen, cutting off a little at the edges if its shape differs), **Whole picture** (black bars if needed) or **Stretch**. Black bars that are already in the video (letterboxed or 4:3 videos) are found and cut off first.
4. Pick a **Length**, give the movie a **Name**, and click **Make movie**. A 30-second movie takes a few seconds to make.
5. In the game: *Create An Entrance → Finalize → **Movie** → **CUSTOM MOVIES*** (at the top of the list), like *Music → CUSTOM MUSIC*. It lists your movies by name (and any saved highlight reels after them). **X** previews one, **A** picks it.

The movies are saved in the **`Custom Movies`** folder in the game folder, in the same format and layout as the game's own titantron movies. Don't rename a movie that an entrance uses (`Custom Movies\ids.txt` remembers which number each one has).

<table>
  <tr>
    <td width="50%"><img src="screenshots/user-movies-list.jpg" alt="CUSTOM MOVIES list"><br><sub><b>Movie → CUSTOM MOVIES</b> lists your movies</sub></td>
    <td width="50%"><img src="screenshots/custom-movie-entrance.jpg" alt="Custom movie in an entrance"><br><sub>…and on the big screen during the entrance</sub></td>
  </tr>
</table>

## Up to 10 HD logos per superstar

The game lets a created superstar wear only **2** different High Resolution (256×256) Paint Tool logos. The port raises that to **10**, so you can put a different logo on the head, chest, back, arms, legs and clothing.

- Logos 1 and 2 are stored in the superstar's save as usual. Logos 3 to 10 are kept in the hidden **`Saves\.logos`** folder, and the launcher's backups include it.
- If you copy or share a superstar's save file by hand, **copy `Saves\.logos` with it**, or logos 3 and up will be blank.
- The game's other rules stay: Low Resolution (128×128) logos stay at 10, and the two sizes can't be mixed on one superstar.
- **Tip:** a superstar's **Entrance Attire** and **Cinematic Attire** are separate outfits. If you don't edit them, entrances and cutscenes use the game's default gear. To see the full costume in the entrance, build it in *Other → Edit Entrance Attire* too.

<table>
  <tr>
    <td width="50%"><img src="screenshots/caw-logos-editor.jpg" alt="Created superstar with four HD logos"><br><sub><b>Create A Superstar</b>: four different HD logos</sub></td>
    <td width="50%"><img src="screenshots/caw-logos-match.jpg" alt="The same superstar in a match"><br><sub>The same superstar in a match</sub></td>
  </tr>
</table>

## Paint Tool import and export

The launcher's **Paint Tool** tab shows the game's Paint Tool logos: 10 pages of 20, instead of the original 20.

- **Import image…** puts any picture into a logo. It's fitted into 256×256 and keeps its transparency. The game then shows and edits it like any logo.
- **Export PNG…** and **Export all…** save logos as PNGs.
- **Delete logo** empties a slot.

The Paint Tool save is created the first time you open *Create A Superstar → Paint Tool* in the game.

## Saves

Every save is **one plain file** in the `Saves\` folder. Close the game before you copy them.

| File | What it holds |
|---|---|
| `SaveData.dat` | The main save: settings, unlocks and progress. It ties the others together, so keep them with it. |
| `00CreateSuperStar.cas`, `01…` | Created superstars. |
| `00PaintTool.pt` | Paint Tool logos. |
| `00RecordingDat.rec` | Replays. |
| `00SceneDat.scn` | Highlight reels. |

The launcher's **Saves** tab lists them. You can **Back up all** (to `SaveBackups\`), **Restore backup**, **Export** or **Import** single saves, **Delete** (to the Recycle Bin) and open the folder. Restoring or importing backs up your current saves first. **Saves folder → Change…** puts the saves somewhere else (for example to keep two installs' saves apart, or to share them); it offers to copy your current saves over. **Default** goes back to the game folder's `Saves`.

## DLC

Downloadable content from the Xbox 360 (superstars, moves, arenas) works. In the launcher's **Setup → DLC** step, choose the folder with your DLC packages, as downloaded on the console. `.zip`, `.rar` and `.7z` archives of them work too. Click **Install DLC**. The packages are copied into the game's `DLC\` folder and unpacked the next time the game starts. Title updates aren't needed and are skipped.

## Texture packs

Texture packs replace the game's textures with new ones, at any resolution, as in Dolphin. In the launcher's **Mods → Texture Packs** page, add a pack (a folder or a `.zip`) and tick it. Ticked packs are used the next time the game starts, and a pack higher in the list wins over the ones below it. Packs live in the game folder's `Texture Packs\`. On Android, copy pack folders into the phone's game folder (`Texture Packs`), then switch them on in the launcher's **Settings**.

**Making a pack:** tick **Dump textures** and play. The game writes every texture it shows to `Texture Dumps\`, as PNG, once each. Files are named after the game's own textures, with a code at the end, for example `menuHD_brandlogo_RAW_7239e21ccf9832e0.png` or `ch100_a0_normal_....png`. Textures the game makes while running get `tex_<size>_<format>_<code>.png`. Edit a file at any size, keep its name (the code at the end is what counts), and put it anywhere in your pack's folder. PNG and DDS (DXT1/3/5 or 32-bit, with mipmaps) both work. Packs aren't affected by **Textures** quality: a pack's texture always shows at its own size. The first dump indexes the game's files for the names (about half a minute, once).

## Mods and the Mod Maker

Mods add things to the game without changing its files: arenas, backstage rooms, superstars, moves, crowd signs, music and movies, and match types. Each one is a single `.svrmod` file.

In the launcher's **Mods** page:

- **Installed Mods** lists them. **+** adds a file, and the tick turns a mod on or off.
- **Discovery** finds mods other players have shared, and lets you share yours.
- **Texture Packs** is for new textures (see [above](#texture-packs)).
- The mods that come with the port are off at first, all but the HCTP and SYM backstage rooms. Turn on the ones you want.

If a mod keeps you out of an online match, **Start Without Mods** on the Play page starts the game without any.

**The Mod Maker** (Mods → **Open Mod Maker**) makes your own: superstars, arenas, moves, entrances, crowd signs, media packs and match types. It can also bring content over from your own discs of other WWE games. Use its **Simple** mode to be led step by step.

- [The full guide, with pictures](https://kaikoclanworth1.github.io/wwe-svr2011-pc/)
- [What can be brought over from which game](OTHER_GAMES.md)
- [The `.svrmod` format](SVRMOD_FORMAT.md)

### Custom arenas in Story Designer

A story's matches and scenes can play in a custom arena that is installed and turned on.

- **A match**: its **ARENA** row opens SELECT ARENA, with the custom arenas' pages.
- **A scene**: its place list has a row for each custom arena, after the game's own rows, on the tab of the arena it was made from. A scene that can't be played in that arena can't take its custom arenas either.
- Each match and scene keeps its own arena. The next one plays in its own arena, custom or not.
- If the custom arena is removed or turned off, the arena it was made from plays. The story keeps the choice, so the custom arena comes back when the mod does.
- Before the first custom arena goes into a story, all your stories are copied to `Saves\.universe\story_backups`. If that copy can't be made, the arena isn't set and a notice says so.
- Limits:
  - A scene's people and camera stand where they would in the arena it was made from. A custom arena with another ring or stage height can make a scene look wrong: someone in the air or under the floor, or the camera inside a wall.
  - The scene's arena row may still show the name of the arena it was made from. The scene plays in the custom one.
  - A story copied to a game older than 2.3.0 plays its scenes in the arena they were made from.

### Backstage access online

Online, backstage access works in **ONE ON ONE - NORMAL**: two players, Player Match, not Ranked. The host picks it under **PORT RULES** on CREATE SESSION; with other match types the choice isn't shown. Both players need the same file of these rooms installed.

## Achievements

The game's 39 achievements (1,000 gamerscore) unlock as they did on the Xbox 360, with a pop-up when you earn one. **MY WWE → ACHIEVEMENTS** lists them all. You can see which you've unlocked and when, your gamerscore, and how to earn each one. Use the D-pad to choose, **LB** / **RB** to page, **Y** to show all, unlocked or locked, and **B** to go back. Three of them are for online play. Unlocks are kept in the game folder's `UserData\achievements\`.

<p align="center"><img src="screenshots/achievements.jpg" alt="MY WWE → ACHIEVEMENTS" width="80%"></p>

## Troubleshooting

- **The install fails.** Check that the image is a full disc image of the **Xbox 360** version, and that the drive has enough free space.
- **The game doesn't start.** The launcher's **Setup → This PC** shows what is missing, such as Microsoft's Visual C++ runtime.
- **The game crashes or files seem damaged.** Run **Setup → Game → Verify game files**. If it still happens, report it from the launcher: the crash report goes along.
- **It runs slowly.** Pick a lower **Preset** in the graphics settings, then lower **Render resolution**. The first start after an update can take longer while mods are prepared.
- **Something is drawn wrong.** Try another **Graphics API**, and report it with a picture either way.
- **Online says your game files are modified.** On PC, use **Verify game files**.
- **My entrance song or movie is gone.** The entrance remembers it by name. Check that the folder in `Music\`, or the movie in `Custom Movies\`, still has the same name.
- **A superstar's logos 3 and up are blank.** Their images are in `Saves\.logos`. Restore it from a backup, or copy it along with the superstar's save.
- **The costume is missing in the entrance.** Edit the superstar's **Entrance Attire** (see the tip under [HD logos](#up-to-10-hd-logos-per-superstar)).
