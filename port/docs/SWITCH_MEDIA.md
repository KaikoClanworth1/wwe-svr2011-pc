# Switch: the player's own music and movies

Branch `switch-media`. Built on 17 December 2026, **never run on a console**. Players are the first to test it.

Music (`.mp3`, `.m4a`, `.aac`, `.flac`, `.wav`, `.ogg`) and H.264 `.mp4` movies are decoded on the console with FFmpeg ([SWITCH_FFMPEG.md](SWITCH_FFMPEG.md)). Movies are shown at 320 x 320. Not supported: `.wma`, and 10-bit `.mp4`s without a `.bik` beside them.

## What to check

At the console's normal clocks and 30 fps:

1. **Custom music:** an `.mp3` in `SvR2011/Music`, picked in CREATE AN ENTRANCE > MUSIC > CUSTOM MUSIC, plays in the entrance. The game's own sound is still there.
2. **Mod theme:** a superstar mod's theme plays in his entrance.
3. **Victory track:** it plays after the win.
4. **MY MUSIC:** a song plays from the JUKEBOX, and the next one follows at its end.
5. **`.bik` movie:** one in `SvR2011/Custom Movies` shows on the titantron.
6. **`.mp4` movie:** a superstar mod's shows with the right colours and in time with the music. Is the entrance choppier than without it?
7. **Pause:** pause and resume during an entrance, then play a second match.

## Reading a player's log

The newest `SvR2011/logs/svr2011_NNN.log`, or the log in a problem report. `<...>` stands for a value:

| Line | Meaning |
|---|---|
| `user music: <file>: <n> s decoded, <n> ms of processor time a second` | A song's cost. Written when the song stops |
| `hd movies: <file> (<size> at <size>): <n> frames, <n> ms of processor time each, <n> while late` | A movie's cost. Written when the movie closes. A frame at 30 fps lasts 33 ms |
| `user music: cannot play <file>: <reason>`, `user music: <file> doesn't play here: <reason>` | The song can't be read |
| `hd movies: <file>: <reason>`, `... doesn't play here (no decoder) - its .bik does` | The movie can't be read |
| `hd movies: <file> has shown 3 s with no decoded frame (black)` | The decoder is far too slow, or stuck |

Decoding runs on its own threads behind the game's, so the cost isn't simply added to a frame. Many frames "while late" mean the console can't keep up with that movie. If that is common, the fallback is the launcher making a `.bik` from each `.mp4` when it copies the game to the card.

**Keep these lines in release builds:** without them a player's log can't show the cost.
