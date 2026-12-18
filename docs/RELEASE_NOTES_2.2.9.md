💬 **Join the Discord:** https://discord.com/invite/QhGSuDKHwk

**Download:** `SvR2011-PC-v2.2.9.zip` for PC (Windows 8.1 or newer, Linux / Steam Deck through Proton) - or `SvR2011-Android-v2.2.9.apk` on its own for Android. `SvR2011-Mods-v2.2.9.zip` holds the bundled mods (the same as 2.2.8's). `SvR2011-Switch-v2.2.9.nsp` is for a modded Nintendo Switch.

⚠️ **Switch: this version hasn't been run on a console yet.** Its sound works in a new way (see below). If the sound is wrong or it doesn't start, go back to the 2.2.8 file and send a report.

⚠️ **Only download the port from this GitHub page.** It's free. If someone sends you to Telegram or asks you to pay, it isn't us.

Fixes marked "potential" couldn't be fully proven here, so please report it if the problem is still there.

## 🆕 New
- **Switch: your own music and movies from mods** - custom entrance music (CREATE AN ENTRANCE > MUSIC > CUSTOM MUSIC), mod superstars' themes, victory tracks, JUKEBOX > MY MUSIC, and .mp4 / .bik movies on the titantron now play on Switch. Before, they didn't play at all, and a mod's sound could even replace the game's own with silence. Songs: .mp3, .m4a, .aac, .flac, .wav, .ogg (not .wma). Movies are shown at 320 x 320; 10-bit .mp4 files need a .bik. Untested on a console - please report how it runs.
- **Royal Rumble: the same superstar more than once** - in Rumbles of every size, Universe too: on the VS screen use CHANGE PARTICIPANTS and pick someone who's already in. A second copy comes out in his next attire when he has one. The random fill still never repeats anyone. Option: Gameplay > same_superstar_twice (on). Offline only. Tip: on that entrant list, press X to sort it by category (RAW, SMACKDOWN, ...), LEFT/RIGHT to choose, then A.
- **Big roster mods in more places** - superstar mods on slots from 322 up can now be picked in CREATE AN ENTRANCE (DOWNLOADED SUPERSTAR) and as Story Designer competitors.
- **Problem reports always send your newest logs** - before, a player with more than 512 logs sent old ones, so we couldn't see the crash.
- **Files taken by an antivirus are named** - the Play page now says which program files are missing ("Antivirus may have taken 2 program files: ..."), and **Show files** lists them all with what to do: restore them from the quarantine, add an exclusion, or let the launcher repair them. Problem reports list them too.
- **Higher frame rates on Android and PC Vulkan (experimental, off by default)** - the in-between frames from 2.2.8 (`native_frame_interp` in svr2011.toml) now work with Vulkan too. On a 120 Hz phone the screen switches to 120 Hz in matches. Tested on one phone (Adreno); weaker phones may not have the room.
- **Move mods: a warning in the log** when a mod's move sits in a signature or finisher slot but wasn't ported as one, so it won't play there (for example some AnimIT ports). Port it again with a signature / finisher template.

## 🛠️ Fixes
- **Crash in a one-superstar select** with a controller and the keyboard both playing - for example Royal Rumble > CHANGE PARTICIPANTS, Universe, or Road to WrestleMania with a Created Superstar.
- **Created finishers that do nothing** - a Created Superstar's finisher could point to a created finisher that isn't in the save any more (for example after importing the superstar from another save), and pressing it did nothing. Such finishers are now set back to the normal default move when the save loads (potential fix). To pick your own again, use CREATE A MOVE-SET.
- **RING OUT in a battle royal** - works now when OVER THE TOP ROPE is off. It's greyed out where nobody can leave the ring (steel cage, Inferno ring).
- **Online said game files were modified when they weren't** - a file the check calls changed is now read again first. On Android, the notice no longer tells you to use Verify game files (Android has no such button); it says to delete the named file and use Install in the launcher.
- **Rare crash when the game starts**, before the menus.
- **Android: crash at start on PowerVR phones** (like the moto g54): the graphics driver is now used from one thread on those phones (potential fix). Setting: `native_single_thread`.
- **Crash after a match in a backstage room mod** - the screen after the match could load the room's weapons too, after their memory was freed (potential fix).
- **Crowd fighting: a wrestler stuck at the edge of the crowd** for minutes in arenas with an open crowd area (like SvR 2008 arenas). He now gets back to ringside, with a short jump.
- **Android Movie Maker: choppy movies** - .webm / .mkv videos changed picture only every few seconds, and videos with uneven frame times ran out of step. Make those movies again after updating.
