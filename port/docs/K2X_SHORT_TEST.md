# A short test of another WWE 2K game in the Mod Maker (2K20, 2K22, 2K23, 2K25)

The Mod Maker's "Newer 2K games" page opens these four with the reader made for WWE 2K24 and says
"experimental": no copy of them has ever been read here. The user owns them; they are too large to
install beside everything else (27 Dec 2026: 32 GB free at most). This note is so that a test, one
game at a time, needs as little of a game as possible. Nobody downloads anything for it.

## What the page needs of a game

The page reads a folder: the game's unpacker dll (`oo2core_*_win64.dll`) beside whichever
`.cak` archives are there. It does not need the whole game: an archive that is missing is simply
not listed (`k24_props.open_archives` opens the ones it finds). So a test folder can hold the dll
and a few archives.

Measured on WWE 2K24 (13 archives, 78 GB), which archive holds what the page offers:

| what | where in 2K24 | size |
|---|---|---|
| prop models, their materials and pictures (`Props/...`) | bakedfile01 (524 of 597), bakedfile03 (51), bakedfile71 (22) | 2.8 GB, 1.4 GB, 18.8 GB |
| movies (`.bk2`) | bakedfile57 (1,798), bakedfile56 (812), bakedfile71 (521), bakedfile58 (152), 01 and 03 (62) | 12 GB, 12 GB, 18.8 GB, 1.8 GB |
| the unpacker | `oo2core_9_win64.dll` in the game's folder | under 1 MB |

So for 2K24 itself the dll with bakedfile01 and bakedfile03 (4.3 GB) gives nearly every prop and
62 movies; adding bakedfile58 (1.8 GB) gives 152 more movies. That is the whole of what the four
experimental games are offered (props and movies; songs, superstars, arenas, moves and entrances
are WWE 2K24's alone).

**Not known for the other four:** how their archives are named and numbered, and which of them
hold `Props/` and the movies. The numbers above are 2K24's. The reader goes by each archive's own
header, not by its name, so any set of archives can be tried.

## The shortest useful test

1. From the installed game (or from its files on another drive), put into one folder: the
   `oo2core_*_win64.dll` and the two or three smallest archives that are over 1 GB. If the game
   can't be installed at all, the same files copied out of its install folder are enough.
2. Mod Maker > Newer 2K games > Game folder... > that folder.
3. Press "Check this game" (it shows for an experimental game). It lists: the game and its archive
   version, how many files, how many props there are and how many of those it tried can be read,
   whether the movies are Bink 2, and whether the animation banks are where WWE 2K24 has them.
   "Copy the result" gives the text. Nothing of the game's content is in it.
4. If props are listed: pick one, look at the view, "Put it in my room". If movies are listed:
   pick one, "Save it as a video" (needs RAD Video Tools, as for 2K24).

The same from a command line, without the Mod Maker:

    py tools/k24_props.py detect --src <folder>
    py tools/k24_props.py try    --src <folder>
    py tools/k24_props.py list   --src <folder> --what props

What the reader was written for, by archive version (tools/k24_cak.py `GAMES`): 6.7 / 6.8 WWE
2K20, 8.2 / 8.3 WWE 2K22, 8.7 WWE 2K23, 9.2 WWE 2K24 (the only one tried), 9.3 WWE 2K25. Version
9.9 (WWE 2K26) is refused: its files are locked another way; unpacked files of it can still be
dropped on the page as raw files.

## When a game has been tried

Tell the Mod Maker chat the result text. A game whose props and movies read goes into
`k24_cak.TESTED`, which takes the "experimental" line off the page for it.
